# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare two VST3s at their startup settings using aligned 48 kHz mono stems."""
import argparse
import hashlib
import json
from pathlib import Path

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


def render(file, mix):
    plugin = pedalboard.load_plugin(str(file.resolve()))

    def settings():
        return {k: p.string_value for k, p in plugin.parameters.items()}

    before = settings()
    # Pedalboard compensates reported latency. Keep a silent tail, and never
    # shift an output to improve the score. Fail on a changed host contract.
    padded = np.pad(mix.astype(np.float32), (0, TAIL))
    result = plugin.process(padded, RATE, buffer_size=BLOCK, reset=True)
    latency = plugin.reported_latency_samples
    if latency != 1440 or result.size != padded.size or settings() != before:
        raise ValueError("Expected unchanged defaults and 1,440 samples of VST3 latency.")
    y = result.reshape(-1)[:len(mix)].astype(np.float64)
    if not np.isfinite(y).all():
        raise ValueError("The rendered audio contains non-finite samples.")
    return y, {"settings": before, "latency_samples": int(latency)}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("werman", "livetrack", "voice", "noise", "out"):
        p.add_argument("--" + name, type=Path, required=True)
    p.add_argument("--audio", action="store_true", help="Also write local float WAV comparisons.")
    args = p.parse_args()
    if args.out.exists() or args.out.is_symlink():
        p.error("Choose an unused output path. Existing results are kept.")
    if args.werman.resolve() == args.livetrack.resolve():
        p.error("Provide two distinct VST3 paths.")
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
    for name in ("werman", "livetrack"):
        file = getattr(args, name)
        y, meta = render(file, mix)
        if file.is_file():
            meta["binary_sha256"] = hashlib.sha256(file.read_bytes()).hexdigest()
        report[name] = {**meta, **score(voice, noise, y, active, overlap)}
        audio[name] = y
    report["livetrack_minus_werman_db"] = {
        k: report["livetrack"][k] - report["werman"][k] for k in report["input"] if k.endswith("_db")
    }
    text = json.dumps(report, indent=2, ensure_ascii=False, allow_nan=False)
    args.out.mkdir(parents=True, exist_ok=False)
    (args.out / "report.json").write_text(text + "\n", encoding="utf8")
    if args.audio:
        for name, x in audio.items():
            sf.write(args.out / (name + ".wav"), x, RATE, subtype="FLOAT")
    print(text)


if __name__ == "__main__":
    main()
