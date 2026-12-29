# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare spectral shape, level and device polarity on aligned voice and noise stems."""
import argparse
import json
from pathlib import Path

import numpy as np
from scipy import signal

import compare_voice as voice
import compare_vst3 as host


EDGES_HZ = (100, 200, 300, 450, 650, 900, 1250, 1750, 2450, 3000,
            3800, 4800, 6050, 7600, 8000, 10000, 12000, 14000, 16000)
LIMIT_DB = 48.0
HOP = host.HOP
WINDOW = np.hanning(2 * HOP)
FREQUENCY = np.fft.rfftfreq(len(WINDOW), 1.0 / host.RATE)


def edges(source_rate):
    if not isinstance(source_rate, int) or isinstance(source_rate, bool) or source_rate < 16000:
        raise ValueError("Use voice originally captured at 16 kHz or above.")
    # Avoid inferring upper-band quality from an upsampled 16 kHz recording.
    top = 7600 if source_rate == 16000 else min(16000, source_rate // 2)
    return [hz for hz in EDGES_HZ if hz <= top]


def band_energy(x, limits):
    """Power per frequency band, with 20 ms Hann windows and 10 ms steps."""
    if x.ndim != 1 or len(x) < len(WINDOW) or not np.isfinite(x).all():
        raise ValueError("Need finite mono samples and at least one complete 20 ms window.")
    frames = np.lib.stride_tricks.sliding_window_view(x, len(WINDOW))[::HOP]
    result = np.empty((len(frames), len(limits) - 1))
    intervals = [slice(*np.searchsorted(FREQUENCY, (low, high)))
                 for low, high in zip(limits, limits[1:])]
    # Bound the temporary FFT buffer for longer takes.
    for index in range(0, len(frames), 512):
        batch = frames[index:index + 512]
        energy = np.abs(np.fft.rfft(batch * WINDOW, axis=1)) ** 2
        energy *= 2.0 / (len(WINDOW) * WINDOW.dot(WINDOW))
        for column, bins in enumerate(intervals):
            result[index:index + len(batch), column] = energy[:, bins].sum(axis=1)
    return result


def device_hits(noise):
    """Locate device peaks independently of the voice activity threshold."""
    filt = signal.butter(4, [2000, 14500], btype="bandpass", fs=host.RATE, output="sos")
    level = host.level(host.frames(signal.sosfilt(filt, noise)), axis=1)
    return level > level.max() - 18.0


def reference(clean, hits, source_rate):
    limits = edges(source_rate)
    bands = band_energy(clean, limits)
    power = bands.sum(axis=1)
    high = np.quantile(power, .96)
    eligible = ((bands > power[:, None] * 1e-4) & (bands > 10.0 ** -8.6))
    active = ((power > high * 10.0 ** -2.6) & (power > 10.0 ** -6.8)
              & (eligible.sum(axis=1) >= 3))
    if hits.shape != (len(power) + 1,) or hits.dtype != np.bool_:
        raise ValueError("Expected one device flag per 10 ms input frame.")
    weights = np.where(eligible, bands ** .25, 0.0)
    weights /= np.maximum(1e-19, weights.sum(axis=1, keepdims=True))
    selections = {
        "active": active,
        "quiet": active & (power < high * .1),
        "contact": active & (hits[:-1] | hits[1:]),
    }
    return limits, bands, weights, selections


def spectrum(ref, output):
    """RMS error split into the weighted mean shift and the centered shape change."""
    limits, clean, weights, selections = ref
    out = band_energy(output, limits)
    if out.shape != clean.shape:
        raise ValueError("Input and output must have the same number of 20 ms windows.")
    shift = 10 * np.log10(np.maximum(1e-25, out) / np.maximum(1e-25, clean))
    shift = np.clip(shift, -LIMIT_DB, LIMIT_DB)
    gain = (weights * shift).sum(axis=1)
    shape_power = (weights * (shift - gain[:, None]) ** 2).sum(axis=1)
    total_power = (weights * shift ** 2).sum(axis=1)
    result = {}
    for label, use in selections.items():
        count = int(use.sum())
        row = result[label] = {"windows": count, "status": "insufficient_voice"}
        if count < voice.MIN_FRAMES:
            continue
        row.update(
            status="ok",
            error_db=float(np.sqrt(total_power[use].mean())),
            shape_db=float(np.sqrt(shape_power[use].mean())),
            gain_error_db=float(np.sqrt((gain[use] ** 2).mean())),
            mean_gain_db=float(gain[use].mean()),
            below_6db_pct=voice.percentage(gain[use] < -6.0),
        )
    return result


def partitions(voice_level, device_level, mask):
    """Use input levels only. Both sources must be measurable in this band."""
    both = mask & (voice_level > voice.BAND_FLOOR) & (device_level > voice.BAND_FLOOR)
    delta = voice_level - device_level
    return {
        "all": both,
        "voice_louder": both & (delta > 6.0),
        "similar": both & (np.abs(delta) <= 6.0),
        "device_louder": both & (delta < -6.0),
    }


def overlap_scores(clean, noise, processed, mixed, overlap, source_rate):
    """Fit independent source projections per 10 ms interval, after filtering."""
    results = {}
    for low, high in voice.BANDS:
        name = f"{low}_{high}"
        if 2 * high > source_rate:
            results[name] = {"status": "outside_source_bandwidth"}
            continue
        taps = signal.firwin(481, [low, high], fs=host.RATE,
                             pass_zero=False, window=("kaiser", 8.6))
        s, d, c, y = (signal.oaconvolve(x, taps, mode="same")
                      for x in (clean, noise, processed, mixed))
        speech = host.level(host.frames(s), axis=1)
        device = host.level(host.frames(d), axis=1)
        groups = {}
        results[name] = {"status": "measured", "groups": groups}
        for part, mask in partitions(speech, device, overlap).items():
            count = int(mask.sum())
            row = groups[part] = {"overlap_frames": count, "valid_frames": 0,
                                  "status": "insufficient_separation"}
            if count == 0:
                continue
            before, after = voice.voice_gains(s, d, y, c, mask)
            row["valid_frames"] = len(before)
            if len(before) < voice.MIN_FRAMES:
                continue
            change = host.device_change_score(s, d, y, c, mask)
            loss = voice.drops(before, after)
            if loss["valid_frames"] != change["valid_frames"]:
                raise ValueError("Input projection counts disagree.")
            if loss["audible_clean_frames"] < voice.MIN_FRAMES:
                loss["extra_voice_drop_pct"] = None
            row.update(loss, status="ok", device_rms_gain_db=change["device_rms_gain_db"],
                       median_voice_amplitude=float(np.median(after)))
    return results


def reversal_scores(clean, noise, positive, negative, overlap):
    """Measure even and odd responses to changing the sign of the device input."""
    s, d, p, n = (host.frames(x)[overlap].astype(np.float64, copy=False)
                  for x in (clean, noise, positive, negative))

    def dot(x, y):
        return np.einsum("ij,ij->i", x, y)

    def power(x):
        return dot(x, x)

    def ratio(top, bottom):
        return float(10 * np.log10(max(1e-12, top.sum() / bottom.sum())))

    selected = (power(s) > 1e-12) & (power(d) > 1e-12)
    result = {"frames": int(selected.sum()), "status": "insufficient_overlap"}
    if selected.sum() < voice.MIN_FRAMES:
        return result
    s, d, p, n = (x[selected] for x in (s, d, p, n))
    even, odd = (p + n) * .5, (p - n) * .5
    fixed_error, changing_power = power(even - s), power(odd)
    mean_error = .5 * (power(p - s) + power(n - s))
    if not np.allclose(fixed_error + changing_power, mean_error, rtol=1e-11, atol=1e-16):
        raise ValueError("The two render errors do not match the polarity decomposition.")
    voice_gain = dot(s, even) / power(s)
    device_gain = dot(d, odd) / power(d)
    result.update(
        status="ok",
        even_error_db=ratio(fixed_error, power(s)),
        odd_gain_db=ratio(changing_power, power(d)),
        device_projection_db=ratio(device_gain ** 2 * power(d), power(d)),
        both_error_db=ratio(mean_error, power(s)),
        plus_error_db=ratio(power(p - s), power(s)),
        minus_error_db=ratio(power(n - s), power(s)),
        voice_lost_pct=voice.percentage(voice_gain < voice.THRESHOLD),
        median_voice=float(np.median(voice_gain)),
        odd_relative_db=ratio(changing_power, power(s)),
        odd_share_pct=(float(np.clip(100 * changing_power.sum() / mean_error.sum(), 0, 100))
                       if mean_error.sum() > 1e-30 else None),
    )
    return result


def reversal_trial(file, trial, clean, noise, positive, overlap, ref, source_rate):
    """Keep timing and controls fixed. Werman is always tested at its own defaults."""
    match = trial if trial["product"] != "werman" else None
    negative, controls = host.render(file, clean - noise, match=match)
    required = ("settings", "raw_values", "latency_samples")
    if negative.shape != clean.shape or any(trial[key] != controls[key] for key in required):
        raise ValueError("The reversal must use the same settings, timing and length.")
    even = (positive + negative) * .5
    result = {
        "broad": reversal_scores(clean, noise, positive, negative, overlap),
        "contact": {
            "even": spectrum(ref, even)["contact"],
            "minus": spectrum(ref, negative)["contact"],
            "plus": trial["spectrum"]["mixed"]["contact"],
        },
    }
    for low, high in voice.BANDS:
        key = f"{low}_{high}"
        if high * 2 > source_rate:
            result[key] = {"status": "outside_source_bandwidth"}
            continue
        taps = signal.firwin(481, [low, high], fs=host.RATE,
                             pass_zero=False, window=("kaiser", 8.6))
        s, d, p, n = (signal.oaconvolve(x, taps, mode="same")
                      for x in (clean, noise, positive, negative))
        mask = partitions(host.level(host.frames(s), axis=1),
                          host.level(host.frames(d), axis=1), overlap)["all"]
        result[key] = reversal_scores(s, d, p, n, mask)
    return result


def analyze(files, clean, noise, source_rate, *, polarity=False):
    limits = edges(source_rate)
    active, overlap = voice.masks(clean, noise)
    if polarity and np.max(np.abs(clean - noise)) >= 1:
        raise ValueError("Reversing the noise would clip. Lower both stems together.")
    hits = device_hits(noise)
    if not np.array_equal(overlap, active & hits):
        raise ValueError("Device frames disagree with compare_voice.")
    ref = reference(clean, hits, source_rate)
    report, waves = voice.analyze(files, clean, noise, audio=True, voice_source_rate=source_rate)
    report["spectral_settings"] = {
        "edges_hz": limits, "window_ms": 20, "hop_ms": 10, "limit_db": LIMIT_DB,
        "source_margin_db": 6, "reference": "clean input only",
        "activity_db_below_p96": 26, "device_db_below_peak": 18,
        "projection_activity_db_below_p96": 19,
        "scope": ("Magnitude only. A mute can have low centered shape error. "
                  "Use total error and gain together. Mixed errors include residual noise. "
                  "Source projections are estimates. No listening score or privacy guarantee."),
    }
    if polarity:
        report["polarity_settings"] = {
            "input": "clean plus noise, clean minus noise",
            "even": "mean of the two outputs",
            "odd": "half their difference",
            "floor_db": -120,
            "scope": ("Mean square error = power(even - clean) + power(odd). "
                      "Nonlinear interactions can enter either component. "
                      "An odd response need not be audible device sound."),
        }
    for name, trial in report["trials"].items():
        processed, mixed = waves[name + "_clean"], waves[name]
        if any(x.shape != clean.shape for x in (processed, mixed)):
            raise ValueError("Rendered clips must retain the exact input length.")
        trial["spectrum"] = {"clean": spectrum(ref, processed), "mixed": spectrum(ref, mixed)}
        split = overlap_scores(clean, noise, processed, mixed, overlap, source_rate)
        for band, group in split.items():
            if group["status"] == "measured":
                total = group["groups"]["all"]
                if total["status"] == "ok":
                    control = trial["bands"][band]
                    for k in ("valid_frames", "below_6db_pct", "device_rms_gain_db"):
                        if control[k] != total[k]:
                            raise ValueError("Band check disagrees with compare_voice.")
        trial["band_overlap"] = split
        if polarity:
            trial["polarity"] = reversal_trial(
                files[trial["product"]], trial, clean, noise, mixed, overlap, ref, source_rate)
    if polarity and any(host.file_identity(p) != report["sha256"][k] for k, p in files.items()):
        raise ValueError("A plug-in file changed during the polarity check.")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("voice", "noise", "livetrack", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--voice-source-rate", type=int, required=True,
                        help="Original voice sample rate in Hz, before resampling to 48 kHz.")
    parser.add_argument("--werman", type=Path)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--polarity", action="store_true",
                        help="Also render the voice with the polarity of the noise reversed.")
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("Choose a new output folder. Existing results are kept.")
    files = {key: vars(args)[key] for key in ("livetrack", "werman", "candidate") if vars(args)[key]}
    try:
        report = analyze(files, host.read_mono(args.voice), host.read_mono(args.noise),
                         args.voice_source_rate, polarity=args.polarity)
        text = json.dumps(report, ensure_ascii=False, indent=2, allow_nan=False)
        args.out.mkdir(parents=True, exist_ok=False)
        with (args.out / "report.json").open("x", encoding="utf8") as f:
            f.write(text + "\n")
    except (OSError, ValueError, RuntimeError) as exc:
        parser.error(str(exc))
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
