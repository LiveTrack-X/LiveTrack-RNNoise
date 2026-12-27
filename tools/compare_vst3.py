# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare startup settings and optional matched LiveTrack controls on aligned mono stems."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

import numpy as np
import pedalboard
import scipy
from scipy import signal
import soundfile as sf

RATE = 48000
HOP = 480
BLOCK = 512
TAIL = 4800


def read_mono(file):
    x, rate = sf.read(file, dtype="float64")
    if rate != RATE or x.ndim != 1 or len(x) < RATE or not np.isfinite(x).all():
        raise ValueError("Use finite mono audio at 48 kHz, at least one second long.")
    if np.max(np.abs(x)) < 1e-7:
        raise ValueError("A stem is silent.")
    return x


def frames(x):
    return x[:len(x) // HOP * HOP].reshape(-1, HOP)


def db(value):
    return 20 * np.log10(np.maximum(np.abs(value), 1e-12))


def level(x, axis=None):
    return db(np.sqrt(np.mean(np.square(x, dtype=np.float64), axis=axis)))


def masks(voice, noise):
    if len(voice) != len(noise):
        raise ValueError("Supply time-aligned stems of exactly the same length.")
    if max(abs(voice).max(), abs(noise).max(), abs(voice + noise).max()) >= 1.0:
        raise ValueError("Lower both stems by the same amount to leave peak headroom.")
    speech = level(frames(voice), axis=1)
    active = speech > np.percentile(speech, 96) - 19
    band = signal.butter(4, [2000, 14500], btype="bandpass", fs=RATE, output="sos")
    contacts = level(frames(signal.sosfilt(band, noise)), axis=1)
    overlap = active & (contacts > contacts.max() - 12)
    if overlap.sum() < 3 or contacts.max() < -120:
        raise ValueError("Need at least three 10 ms speech frames with device noise.")
    return active, overlap


def score(voice, noise, output, active, overlap):
    v, n, y = (frames(x) for x in (voice, noise, output))
    a, b, c = (x[overlap].ravel() for x in (v, n, y))
    ss, nn, sn = a @ a, b @ b, a @ b
    if min(ss, nn) <= 1e-13 or sn * sn >= 0.99 * ss * nn:
        raise ValueError("Voice and noise need separate, non-silent reference signals.")
    gv, gn = np.linalg.solve([[ss, sn], [sn, nn]], [a @ c, b @ c])
    return {
        "active_snr_db": float(level(v[active]) - level(y[active] - v[active])),
        "overlap_snr_db": float(level(a) - level(c - a)),
        "voice_gain_db": float(db(gv)),
        "device_gain_db": float(db(gn)),
        "unexplained_to_voice_db": float(level(c - a * gv - b * gn) - level(a)),
        "peak": float(np.max(abs(output))),
    }


def device_change_score(voice, noise, mixed_output, clean_output, overlap):
    """Project the change caused by adding a device onto both inputs, one hit frame at a time.

    The clean pass carries the processor's own coloration. Subtracting it avoids counting
    that coloration as a click. Nonlinear speech changes can still project onto either stem.
    """
    v, n, y, clean = (frames(x)[overlap].astype(np.float64, copy=False)
                      for x in (voice, noise, mixed_output, clean_output))
    if not len(v):
        raise ValueError("Need overlapping speech and device frames.")

    def dot(a, b):
        return np.einsum("ij,ij->i", a, b)

    change = y - clean
    ss, nn, sn = dot(v, v), dot(n, n), dot(v, n)
    valid = (ss > 1e-13) & (nn > 1e-13) & (sn * sn < 0.99 * ss * nn)
    result = {
        "valid_frames": int(valid.sum()),
        "skipped_frames": int((~valid).sum()),
        "change_to_voice_db": float(level(change) - level(v)),
        "device_rms_gain_db": None,
        "device_p90_gain_db": None,
        "audible_clean_frames": 0,
        "extra_voice_drop_pct": None,
    }
    if not valid.any():
        return result

    # Keep amplitudes signed until calculating energy. A polarity change between
    # adjacent hits must not cancel out two large leaks in the aggregate.
    v, n, c, delta = (x[valid] for x in (v, n, clean, change))
    ss, nn, sn = (x[valid] for x in (ss, nn, sn))
    dv, dn = dot(delta, v), dot(delta, n)
    beta = (ss * dn - sn * dv) / (ss * nn - sn * sn)
    alpha = (dv - beta * sn) / ss
    result["device_rms_gain_db"] = float(db(np.sqrt(np.average(beta ** 2, weights=nn))))
    result["device_p90_gain_db"] = float(db(np.percentile(np.abs(beta), 90)))

    # A gate that already shut on the clean utterance cannot be credited for
    # preserving those frames. Report how much of the clean pass was usable.
    before = dot(c, v) / ss
    threshold = 10.0 ** (-6.0 / 20.0)
    audible = before >= threshold
    result["audible_clean_frames"] = int(audible.sum())
    if audible.any():
        drop = before + alpha < threshold * before
        result["extra_voice_drop_pct"] = float(100.0 * np.mean(drop[audible]))
    return result


def clean_score(reference, output, active):
    """Use only reference timing and level to choose frames, even if the output is muted."""
    v, y = frames(reference), frames(output)
    selected = np.flatnonzero(active)
    if not len(selected):
        raise ValueError("Need active frames in the reference voice.")
    first = selected[selected < selected[0] + 12]
    last = selected[selected > selected[-1] - 12]
    delta = level(y[active], axis=1) - level(v[active], axis=1)
    result = {
        "active_snr_db": float(level(v[active]) - level(y[active] - v[active])),
        "onset_gain_db": float(level(y[first]) - level(v[first])),
        "tail_gain_db": float(level(y[last]) - level(v[last])),
        "loss_over_12_db_pct": float(100 * np.mean(delta < -12.0)),
    }
    for low, high in ((2000, 7600), (8000, 12000), (12000, 16000)):
        band = signal.butter(5, (low, high), btype="bandpass", fs=RATE, output="sos")
        a, b = (frames(signal.sosfilt(band, data)) for data in (reference, output))
        mask = active & (level(a, axis=1) > -78)
        count = int(mask.sum())
        result[f"band_{low}_{high}_hz"] = {
            "frames_10ms": count,
            "snr_db": float(level(a[mask]) - level(b[mask] - a[mask])) if count >= 10 else None,
            "gain_db": float(level(b[mask]) - level(a[mask])) if count >= 10 else None,
        }
    return result


def plugin_path(file):
    # Pedalboard on Windows can reject a .vst3 directory even when it
    # accepts the executable inside it. Load and hash the same file.
    if sys.platform == "win32" and file.is_dir():
        binary = file / "Contents" / "x86_64-win" / file.name
        if binary.is_file():
            return binary
    return file


def file_identity(file):
    binary = plugin_path(file)
    if binary.is_file():
        return hashlib.sha256(binary.read_bytes()).hexdigest()
    return None


def render(file, mix, *, original=False, unlimited=False, wet=None, match=None):
    plugin = pedalboard.load_plugin(str(plugin_path(file).resolve()))

    def settings():
        return {k: p.string_value for k, p in plugin.parameters.items()}

    def raw_values():
        return {k: float(p.raw_value) for k, p in plugin.parameters.items()}

    defaults = settings()
    before = dict(defaults)
    if match is not None:
        if (original or unlimited or wet or defaults.get("model") != "LiveTrack RNNoise"
                or match["settings"].get("model") != "LiveTrack RNNoise"
                or defaults.keys() != match["settings"].keys()
                or defaults.keys() != match["raw_values"].keys()):
            raise ValueError("Expected the same LiveTrack controls for a matched candidate.")
        for key, value in match["raw_values"].items():
            plugin.parameters[key].raw_value = value
        before = dict(match["settings"])
        if raw_values() != match["raw_values"]:
            raise ValueError("The candidate did not accept the LiveTrack parameter values.")
    if wet not in (None, "livetrack", "werman"):
        raise ValueError("Unknown wet comparison.")
    if wet == "werman":
        if original or unlimited or not {"vad_threshold", "mix"} <= defaults.keys() or "model" in defaults:
            raise ValueError("Expected the werman threshold and Mix controls.")
        plugin.parameters["vad_threshold"].raw_value = 0.0
        plugin.parameters["mix"].raw_value = 1.0
        before.update(vad_threshold="0.00", mix="1.00")
    if original or unlimited or wet == "livetrack":
        if defaults.get("model") != "LiveTrack RNNoise" or "attenuation_limit" not in defaults:
            raise ValueError("Matched controls require the LiveTrack plug-in with its trained model selected.")
        if original:
            plugin.parameters["model"].raw_value = 0.0
            before["model"] = "Original"
        if unlimited or wet == "livetrack":
            plugin.parameters["attenuation_limit"].raw_value = 1.0
            before["attenuation_limit"] = "MAX"
        if wet == "livetrack":
            if not {"vad_gate", "mix"} <= defaults.keys():
                raise ValueError("Expected the LiveTrack gate and Mix controls.")
            plugin.parameters["vad_gate"].raw_value = 0.0
            plugin.parameters["mix"].raw_value = 1.0
            before.update(vad_gate="Off", mix="100")
    if settings() != before:
        raise ValueError("Could not set the requested controls independently.")
    raw = raw_values()
    # Pedalboard compensates reported latency. Keep a silent tail, and never
    # shift an output to improve the score. Fail on a changed host contract.
    padded = np.pad(mix.astype(np.float32), (0, TAIL))
    result = plugin.process(padded, RATE, buffer_size=BLOCK, reset=True)
    latency = plugin.reported_latency_samples
    if latency != 1440 or result.size != padded.size or settings() != before or raw_values() != raw:
        raise ValueError("Expected unchanged settings and 1,440 samples of VST3 latency.")
    if not np.isfinite(result).all():
        raise ValueError("The rendered audio contains non-finite samples.")
    y = result.reshape(-1)[:len(mix)].astype(np.float64)
    return y, {"settings": before, "raw_values": raw, "latency_samples": int(latency)}


def difference(report, left, right):
    return {k: report[left][k] - report[right][k] for k in report["input"] if k.endswith("_db")}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("werman", "livetrack", "voice", "noise", "out"):
        p.add_argument("--" + name, type=Path, required=True)
    p.add_argument("--audio", action="store_true", help="Also write local float WAV comparisons.")
    p.add_argument("--controls", action="store_true",
                   help="Also compare Original and the trained model with the factory limit and MAX.")
    p.add_argument("--wet", action="store_true",
                   help="Add fully processed paths with LiveTrack gate off or werman threshold at zero.")
    p.add_argument("--clean", action="store_true",
                   help="Measure clean voice and the effect of adding device noise with fresh instances.")
    p.add_argument("--candidate", type=Path, help="Add a LiveTrack VST3 at startup, with V1 values (--controls) or fully wet (--wet).")
    args = p.parse_args()
    if args.out.exists() or args.out.is_symlink():
        p.error("Choose an unused output path. Existing results are kept.")
    files = {"werman": args.werman, "livetrack": args.livetrack}
    if args.candidate:
        files["candidate"] = args.candidate
    hashes = {key: file_identity(file) for key, file in files.items()}
    known = [h for h in hashes.values() if h is not None]
    if len({file.resolve() for file in files.values()}) < len(files) or len(set(known)) != len(known):
        p.error("Provide different VST3 binaries.")
    voice, noise = map(read_mono, (args.voice, args.noise))
    active, overlap = masks(voice, noise)
    mix = voice + noise
    report = {
        "sample_rate": RATE, "block": BLOCK, "frames": len(mix),
        "versions": {"pedalboard": pedalboard.__version__, "numpy": np.__version__,
                     "scipy": scipy.__version__, "soundfile": sf.__version__},
        "active_frames_10ms": int(active.sum()), "overlap_frames_10ms": int(overlap.sum()),
        "input": score(voice, noise, mix, active, overlap),
    }
    audio = {"reference": voice, "mixture": mix}
    trials = {name: {} for name in files}
    if args.clean:
        report["clean"] = {}
        report["device_change"] = {}
    if args.controls:
        trials.update(original={"original": True}, livetrack_max={"unlimited": True},
                      original_max={"original": True, "unlimited": True})
    if args.controls and args.candidate:
        trials["candidate_matched"] = {}
    if args.wet:
        trials.update(werman_wet={"wet": "werman"}, livetrack_wet={"wet": "livetrack"},
                      original_wet={"wet": "livetrack", "original": True})
        if args.candidate:
            trials["candidate_wet"] = {"wet": "livetrack"}
    for name, overrides in trials.items():
        product = name.split("_", 1)[0]
        if product == "original":
            product = "livetrack"
        if name == "candidate_matched":
            overrides = {"match": report["livetrack"]}
        y, meta = render(files[product], mix, **overrides)
        if args.clean:
            clean, controls = render(files[product], voice, **overrides)
            if controls != meta:
                raise ValueError("The clean and mixed passes used different settings or latency.")
            report["clean"][name] = clean_score(voice, clean, active)
            report["device_change"][name] = device_change_score(voice, noise, y, clean, overlap)
            if args.audio:
                audio[name + "_clean"] = clean
        if hashes[product]:
            meta["binary_sha256"] = hashes[product]
        report[name] = {**meta, **score(voice, noise, y, active, overlap)}
        audio[name] = y
    report["livetrack_minus_werman_db"] = difference(report, "livetrack", "werman")
    if args.controls:
        for left, right in (("livetrack", "original"), ("livetrack_max", "original_max"),
                            ("livetrack_max", "livetrack"), ("original_max", "original")):
            report[f"{left}_minus_{right}_db"] = difference(report, left, right)
    if args.wet:
        for right in ("original_wet", "werman_wet", "livetrack"):
            report[f"livetrack_wet_minus_{right}_db"] = difference(report, "livetrack_wet", right)
    if args.candidate:
        for right in ("livetrack", "werman"):
            report[f"candidate_minus_{right}_db"] = difference(report, "candidate", right)
        if args.controls:
            report["candidate_matched_minus_livetrack_db"] = difference(report, "candidate_matched", "livetrack")
            report["candidate_minus_candidate_matched_db"] = difference(report, "candidate", "candidate_matched")
        if args.wet:
            for right in ("livetrack_wet", "werman_wet"):
                report[f"candidate_wet_minus_{right}_db"] = difference(report, "candidate_wet", right)
    if any(hashes[key] != file_identity(file) for key, file in files.items()):
        raise ValueError("A plug-in file changed during the comparison.")
    text = json.dumps(report, indent=2, ensure_ascii=False, allow_nan=False)
    args.out.mkdir(parents=True, exist_ok=False)
    (args.out / "report.json").write_text(text + "\n", encoding="utf8")
    if args.audio:
        for name, x in audio.items():
            sf.write(args.out / (name + ".wav"), x, RATE, subtype="FLOAT")
    print(text)


if __name__ == "__main__":
    main()
