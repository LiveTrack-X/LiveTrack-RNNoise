# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare V1 MAX 100% and 97% on the same speech and device recordings."""
import argparse
import itertools
import json
import random
from pathlib import Path

import numpy as np

import compare_vst3 as host


THRESHOLD = 10.0 ** (-6.0 / 20.0)


def percentage(mask):
    return float(100 * np.mean(mask)) if mask.size else None


def masks(voice, noise):
    """Use the wider 18 dB window from the wireless-keyboard and mouse test."""
    if len(voice) != len(noise):
        raise ValueError("Supply time-aligned stems of exactly the same length.")
    if max(float(np.max(np.abs(x))) for x in (voice, noise, voice + noise)) >= 1:
        raise ValueError("Lower both stems by the same amount to leave peak headroom.")
    speech = host.level(host.frames(voice), axis=1)
    active = speech > np.percentile(speech, 96) - 19
    band = host.signal.butter(4, [2000, 14500], btype="bandpass", fs=host.RATE, output="sos")
    contacts = host.level(host.frames(host.signal.sosfilt(band, noise)), axis=1)
    overlap = active & (contacts > contacts.max() - 18)
    if overlap.sum() < 3 or contacts.max() < -120:
        raise ValueError("Need at least three 10 ms speech frames with device noise.")
    return active, overlap


def voice_gains(voice, noise, mixed, clean, overlap):
    """Estimate voice present before and after a device hit on a shared input mask.

    Attribute only the *change* from the clean render to the two stems.
    Exclude near-collinear frames, as in compare_vst3.device_change_score.
    """
    s, d, y, c = (host.frames(x)[overlap].astype(np.float64, copy=False)
                  for x in (voice, noise, mixed, clean))

    def dot(a, b):
        return np.einsum("ij,ij->i", a, b)

    ss, dd, sd = dot(s, s), dot(d, d), dot(s, d)
    good = (ss > 1e-13) & (dd > 1e-13) & (sd * sd < .99 * ss * dd)
    s, d, y, c, ss, dd, sd = (a[good] for a in (s, d, y, c, ss, dd, sd))
    # Remove the direction shared with the noise before measuring the change.
    axis = s - (sd / dd)[:, None] * d
    before = dot(s, c) / ss
    change = dot(axis, y - c) / dot(axis, s)
    return before, before + change


def drops(before, after):
    audible = before >= THRESHOLD
    return {
        "valid_frames": int(len(before)),
        "audible_clean_frames": int(audible.sum()),
        "below_6db_pct": percentage(after < THRESHOLD),
        "below_12db_pct": percentage(after < THRESHOLD ** 2),
        "extra_voice_drop_pct": percentage(after[audible] < THRESHOLD * before[audible]),
    }


def paired(left, right):
    """Compare additional loss only where both processors retained the clean voice."""
    a, b = left
    c, d = right
    keep = (a >= THRESHOLD) & (c >= THRESHOLD)
    first = percentage(b[keep] < THRESHOLD * a[keep])
    second = percentage(d[keep] < THRESHOLD * c[keep])
    return {
        "common_frames": int(keep.sum()),
        "left_extra_pct": first,
        "right_extra_pct": second,
        "right_minus_left_pp": None if first is None else second - first,
    }


# Center an odd, linear-phase FIR so all four signals retain the same timestamps.
# Filtering uses 5 ms of context on either side. Frame selection is input-only.
BANDS = ((300, 3000), (3000, 7600), (8000, 12000), (12000, 16000))
BAND_FLOOR = -78
MIN_FRAMES = 3


def band_scores(voice, noise, mixed, clean, overlap, source_rate):
    """Compare the same contact frames in the clean and mixed renders.

    Pass the native rate of the clean voice, before conversion to 48 kHz.
    A supported rate alone does not establish usable bandwidth. Report no
    estimates where the corresponding reference is too quiet or ambiguous.
    """
    if source_rate <= 0:
        raise ValueError("The original voice recording rate must be positive.")
    results = {}
    for low, high in BANDS:
        row = results[f"{low}_{high}"] = {
            "status": "outside_source_bandwidth", "voice_frames": 0,
            "both_frames": 0, "valid_frames": 0, "reference_dbfs": None,
            "clean_snr_db": None, "mixed_snr_db": None, "device_rms_gain_db": None,
            "below_6db_pct": None, "audible_clean_frames": None, "extra_voice_drop_pct": None,
        }
        if 2 * high > source_rate:
            continue
        taps = host.signal.firwin(481, [low, high], fs=host.RATE, pass_zero=False,
                                  window=("kaiser", 8.6))

        def filtered(x):
            return host.signal.oaconvolve(x, taps, mode="same")

        s = filtered(voice)
        has_voice = overlap & (host.level(host.frames(s), axis=1) > BAND_FLOOR)
        row["voice_frames"] = int(has_voice.sum())
        if row["voice_frames"] < MIN_FRAMES:
            row["status"] = "insufficient_voice"
            continue
        y, c = filtered(mixed), filtered(clean)
        ref = host.frames(s)[has_voice]
        level = float(host.level(ref))
        row.update(reference_dbfs=level,
                   clean_snr_db=level - float(host.level(host.frames(c)[has_voice] - ref)),
                   mixed_snr_db=level - float(host.level(host.frames(y)[has_voice] - ref)))
        d = filtered(noise)
        both = has_voice & (host.level(host.frames(d), axis=1) > BAND_FLOOR)
        row["both_frames"] = int(both.sum())
        # SNR is meaningful even when there is no in-band device energy.
        # Source projections additionally require independent in-band stems.
        before, after = voice_gains(s, d, y, c, both)
        row["valid_frames"] = len(before)
        if len(before) < MIN_FRAMES:
            row["status"] = "insufficient_separation"
            continue
        change = host.device_change_score(s, d, y, c, both)
        row.update(status="ok", device_rms_gain_db=change["device_rms_gain_db"],
                   below_6db_pct=percentage(after < THRESHOLD),
                   audible_clean_frames=change["audible_clean_frames"])
        if change["audible_clean_frames"] >= MIN_FRAMES:
            row["extra_voice_drop_pct"] = change["extra_voice_drop_pct"]
    return results


def mix_97(start):
    expected = {"model": "LiveTrack RNNoise", "attenuation_limit": "MAX",
                "mix": "100", "bypass": "Off"}
    if any(start["settings"].get(k) != v for k, v in expected.items()):
        raise ValueError("Expected a fresh LiveTrack V1 instance at MAX and Mix 100%.")
    return {
        "settings": dict(start["settings"], mix="97"),
        "raw_values": dict(start["raw_values"], mix=float(np.float32(.97))),
    }


def analyze(files, voice, noise, *, audio=False, voice_source_rate=None):
    active, overlap = masks(voice, noise)
    mixed = voice + noise
    hashes = {k: host.file_identity(p) for k, p in files.items()}
    known = [h for h in hashes.values() if h is not None]
    if len({p.resolve() for p in files.values()}) < len(files) or len(set(known)) != len(known):
        raise ValueError("Choose distinct plug-in files.")
    report = {
        "sample_rate": host.RATE, "block": host.BLOCK, "frames": len(voice),
        "active_frames_10ms": int(active.sum()), "overlap_frames_10ms": int(overlap.sum()),
        "contact_window_db": 18, "sha256": hashes,
        "versions": {"pedalboard": host.pedalboard.__version__, "numpy": np.__version__,
                     "soundfile": host.sf.__version__, "scipy": host.scipy.__version__},
        "trials": {}, "pairs": [],
    }
    if voice_source_rate is not None:
        if voice_source_rate <= 0:
            raise ValueError("The original voice recording rate must be positive.")
        report["bands"] = {"voice_source_rate": voice_source_rate, "minimum_dbfs": BAND_FLOOR,
                           "minimum_frames": MIN_FRAMES, "fir_taps": 481}
    estimates = {}
    renders = {"reference": voice, "mixture": mixed} if audio else {}

    def trial(key, product, match=None):
        path = files[product]
        y, meta = host.render(path, mixed, match=match)
        clean, controls = host.render(path, voice, match=match)
        if meta != controls:
            raise ValueError("Settings or latency changed between the two passes.")
        if product == "werman":
            values = meta["settings"]
            if "model" in values or not {"vad_threshold", "mix"} <= values.keys():
                raise ValueError("Expected werman's threshold and Mix controls.")
        elif match is not None:
            if meta["settings"] != match["settings"] or meta["raw_values"] != match["raw_values"]:
                raise ValueError("The plug-in did not preserve the requested settings.")
        est = estimates[key] = voice_gains(voice, noise, y, clean, overlap)
        loss = drops(*est)
        change = host.device_change_score(voice, noise, y, clean, overlap)
        if any(loss[k] != change[k] for k in ("valid_frames", "audible_clean_frames",
                                               "extra_voice_drop_pct")):
            raise ValueError("The two speech projection methods disagree.")
        report["trials"][key] = {
            "product": product, **meta,
            "mixed": host.score(voice, noise, y, active, overlap),
            "clean": host.clean_score(voice, clean, active),
            "overlap": {**change, **loss},
        }
        if voice_source_rate is not None:
            report["trials"][key]["bands"] = band_scores(
                voice, noise, y, clean, overlap, voice_source_rate)
        if audio:
            renders[key], renders[key + "_clean"] = y, clean
        return meta

    start = trial("v1_100", "livetrack")
    soft = mix_97(start)
    trial("v1_97", "livetrack", soft)
    if "werman" in files:
        trial("werman", "werman")
    if "candidate" in files:
        trial("candidate_100", "candidate", start)
        trial("candidate_97", "candidate", soft)
    for left, right in itertools.combinations(estimates, 2):
        comparison = paired(estimates[left], estimates[right])
        report["pairs"].append({"left": left, "right": right, **comparison})
    if any(host.file_identity(p) != hashes[k] for k, p in files.items()):
        raise ValueError("A plug-in file changed during the comparison.")
    return report, renders


def player(report):
    """Export only identifiers from a fixed set and finite measurements to the page."""
    items = []
    for key, data in report["trials"].items():
        if key not in {"v1_100", "v1_97", "werman", "candidate_100", "candidate_97"}:
            raise ValueError("Unknown condition.")
        metrics = (data["overlap"]["below_6db_pct"], data["overlap"]["device_rms_gain_db"],
                   data["mixed"]["overlap_snr_db"], data["clean"]["active_snr_db"],
                   data["clean"]["onset_gain_db"], data["clean"]["tail_gain_db"])
        items.append([key, *[None if x is None else round(float(x), 2) for x in metrics]])
    random.SystemRandom().shuffle(items)
    template = Path(__file__).with_name("voice_player.html").read_text(encoding="utf8")
    return template.replace("__TRIAL_DATA__", json.dumps(items, allow_nan=False))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for key in ("voice", "noise", "livetrack", "out"):
        p.add_argument("--" + key, type=Path, required=True)
    p.add_argument("--werman", type=Path, help="Include the werman VST3 at startup.")
    p.add_argument("--candidate", type=Path, help="Also apply both V1 settings to another LiveTrack build.")
    p.add_argument("--audio", action="store_true", help="Write local listening files and the blind player.")
    p.add_argument("--voice-source-rate", type=int, metavar="HZ",
                   help="Include per-band results. Give the original voice rate before resampling.")
    args = p.parse_args()
    if args.out.exists() or args.out.is_symlink():
        p.error("Choose a new output folder. Existing results are kept.")
    files = {k: vars(args)[k] for k in ("livetrack", "werman", "candidate") if vars(args)[k]}
    try:
        report, audio = analyze(files, host.read_mono(args.voice), host.read_mono(args.noise),
                                audio=args.audio, voice_source_rate=args.voice_source_rate)
        if audio:
            page = player(report)
        text = json.dumps(report, ensure_ascii=False, indent=2, allow_nan=False)
        args.out.mkdir(parents=True, exist_ok=False)
        for key, samples in audio.items():
            host.sf.write(args.out / (key + ".wav"), samples, host.RATE, subtype="FLOAT")
        (args.out / "report.json").write_text(text + "\n", encoding="utf8")
        if audio:
            (args.out / "listen.html").write_text(page, encoding="utf8")
    except (OSError, ValueError, RuntimeError) as exc:
        p.error(str(exc))
    print(text)


if __name__ == "__main__":
    main()
