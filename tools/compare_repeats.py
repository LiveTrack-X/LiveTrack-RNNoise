# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare a final keystroke or click with and without earlier copies of the same hit.

Use separate, mono 48 kHz voice and device recordings. They need not be aligned.
Save measurements and VST3 controls only. No playback or input filenames.
"""
import argparse
import json
from pathlib import Path

import numpy as np

import compare_gate as gate
from compare_strength import WERMAN_DEFAULTS
from compare_vst3 import HOP, RATE, frames, level

host = gate.host
# Counts include the final hit. Intervals are in 10 ms frames.
PATTERNS = {"keys": (5, (10, 18)), "mouse": (2, (12, 24))}
LEVELS = (-27, -39)
CENTER, POST = 120, 32
REGIONS = {"impact": (-2, 5), "next_100ms": (5, 15), "later_100ms": (15, 25)}
FAINT = 10. ** (-6. / 20.)


def _center(active):
    """Prefer a voiced impact and voiced recovery, using just the input speech."""
    c = np.r_[0, active.cumsum()]
    j = np.flatnonzero(active)
    j = j[(j >= CENTER) & (j < len(active) - POST)]
    if not len(j):
        raise ValueError("Include sustained voice after 1.2 s and at least 330 ms before the end.")
    core = c[j + 5] - c[j - 2]
    early = c[j + 15] - c[j + 5]
    late = c[j + 25] - c[j + 15]
    previous = c[j] - c[j - 40]
    good = (core >= 4) & (early >= 3) & (late >= 3)
    if not good.any():
        raise ValueError("Need speech during the hit and both 100 ms recovery windows.")
    scores = 8 * core + early + late + previous
    return int(j[np.argmax(np.where(good, scores, -1))])


def prepare(voice, device):
    """Choose one 1.52 s voice excerpt and a tapered 70 ms device excerpt."""
    for x, size in ((voice, (CENTER + POST + 1) * HOP), (device, RATE)):
        if x.ndim != 1 or len(x) < size or not np.isfinite(x).all():
            raise ValueError("Supply finite mono audio, voice >= 1.53 s and device >= 1 s.")
        if np.max(np.abs(x)) >= 1. or np.max(np.abs(x)) < 1.e-7:
            raise ValueError("A stem is silent or has no peak headroom.")
    levels = level(frames(voice), axis=1)
    active = levels > max(-120., float(np.percentile(levels, 96)) - 19.)
    i = _center(active)
    sl = slice(i - CENTER, i + POST)
    speech = frames(voice)[sl].astype(np.float64, copy=True)
    ramp = .5 - .5 * np.cos(np.linspace(0., np.pi, HOP))
    speech[0] *= ramp
    speech[-1] *= ramp[::-1]
    # Include a possible final partial frame when finding the strongest hit.
    d = frames(np.pad(device.astype(np.float64), (0, (-len(device)) % HOP)))
    j = int(np.argmax(level(d, axis=1)))
    hit = np.pad(d, ((2, 4), (0, 0)))[j:j + 7].copy()
    hit[0] *= ramp
    hit[-1] *= ramp[::-1]
    rms = np.sqrt(np.mean(hit[2] ** 2))
    if rms < 1.e-7:
        raise ValueError("The device excerpt has insufficient energy.")
    return speech, active[sl], hit / rms


def sequences(speech, hit, kind):
    """Keep the last burst identical. The earlier hits never overlap it."""
    if kind not in PATTERNS:
        raise ValueError("Choose keys or mouse.")
    strikes, gaps = PATTERNS[kind]
    groups = {}
    for dbfs in LEVELS:
        z = hit * (10. ** (dbfs / 20.))
        probe = np.zeros_like(speech)
        probe[CENTER - 2:CENTER + 5] = z
        histories = {}
        for gap in (0, *gaps):
            previous = np.zeros_like(speech)
            if gap:
                for k in range(1, strikes):
                    j = CENTER - k * gap
                    previous[j - 2:j + 5] = z
            if (np.abs(speech + previous) + np.abs(probe)).max() >= 1.:
                raise ValueError("Insufficient headroom for the two polarities. Try a quieter voice or another hit.")
            histories[gap] = previous
        groups[dbfs] = (probe, histories)
    return groups


def _power(x):
    return float(np.sum(x * x))


def _peak(x):
    # Independent moving maxima over 2.5 ms, never aligned to an output peak.
    width = RATE // 400
    c = np.r_[0., np.cumsum(x.ravel() ** 2)]
    return float(np.max(c[width:] - c[:-width]) / width)


def _db(a, b):
    if b <= 0. or not np.isfinite([a, b]).all():
        raise ValueError("Undefined power ratio.")
    return float(10. * np.log10(max(1.e-12, a / b)))


def measure(speech, active, probe, clean, history, positive, negative):
    """Separate final-hit sensitivity from distortion relative to clean speech."""
    even = (positive + negative) * .5
    odd = (positive - negative) * .5
    idx = slice(CENTER - 2, CENTER + 5)
    delta = positive[idx] - history[idx]
    d = probe[idx]
    report = {
        "change_peak_db": _db(_peak(delta), _peak(d)),
        "odd_peak_db": _db(_peak(odd[idx]), _peak(d)),
        "odd_rms_db": _db(_power(odd[idx]), _power(d)),
    }
    for name, (start, end) in REGIONS.items():
        region = slice(CENTER + start, CENTER + end)
        valid = active[region]
        x, c, h, y, e = [q[region][valid] for q in (speech, clean, history, positive, even)]
        energy = np.sum(x * x, axis=1)
        if not valid.any() or np.any(energy <= 0.):
            raise ValueError("Empty speech region.")

        def faint(a):
            return np.sum(x * a, axis=1) / energy < FAINT

        report[name] = {
            "active_frames": int(valid.sum()),
            "mixed_snr_db": -_db(_power(y - x), _power(x)),
            "clean_snr_db": -_db(_power(c - x), _power(x)),
            "history_snr_db": -_db(_power(h - x), _power(x)),
            "change_vs_voice_db": _db(_power(y - h), _power(x)),
            "below_6db_pct": float(100. * np.mean(faint(y))),
            "even_below_6db_pct": float(100. * np.mean(faint(e))),
            "extra_vs_clean_pct": float(100. * np.mean(~faint(c) & faint(y))),
        }
    return report


def analyze(files, voice, device, kind):
    speech, active, hit = prepare(voice, device)
    inputs = sequences(speech, hit, kind)
    if "livetrack" not in files or set(files) - {"livetrack", "candidate", "werman"}:
        raise ValueError("Supply LiveTrack and optionally a candidate and werman.")
    hashes = {k: host.file_identity(p) for k, p in files.items()}
    known = [v for v in hashes.values() if v is not None]
    if len(known) != len(set(known)) or len({host.plugin_path(p).resolve() for p in files.values()}) != len(files):
        raise ValueError("Use distinct VST3 files.")
    report = {
        "schema": 1, "kind": kind, "sample_rate": RATE, "block": host.BLOCK, "sha256": hashes,
        "versions": {"pedalboard": host.pedalboard.__version__, "numpy": np.__version__,
                     "scipy": host.scipy.__version__, "soundfile": host.sf.__version__},
        "hit_ms": 70, "peak_ms": 2.5, "frame_ms": 10, "power_floor_db": -120, "trials": {},
    }

    def trial(name, product, match=None):
        path = files[product]
        baseline, state = host.render(path, speech.ravel(), match=match)
        if state["latency_samples"] != 1440:
            raise ValueError("Expected 1,440 samples of latency.")
        if product == "werman":
            if state["settings"] != WERMAN_DEFAULTS:
                raise ValueError("Expected the defaults of werman v1.22.")
        elif match is None:
            if not gate.is_factory_default(state["settings"]):
                raise ValueError("Expected factory LiveTrack V1 settings with MAX and 100% Mix.")
        elif any(state[k] != v for k, v in match.items()):
            raise ValueError("Could not reproduce the matched controls.")
        clean = baseline.reshape(speech.shape)

        def run(x):
            y, current = host.render(path, x.ravel(), match=match)
            if current != state:
                raise ValueError("Plug-in settings or latency changed.")
            return y.reshape(speech.shape)

        cases = []
        for dbfs, (probe, histories) in inputs.items():
            for gap, previous in histories.items():
                before = speech + previous
                h = run(before) if gap else clean
                p = run(before + probe)
                n = run(before - probe)
                # Keep 100 ms before the burst clear of buffering effects.
                stop = CENTER - 12
                if not np.array_equal(h[:stop], p[:stop]) or not np.array_equal(h[:stop], n[:stop]):
                    raise ValueError("Repeated inputs diverged before the final hit.")
                cases.append({
                    "peak_frame_dbfs": dbfs, "interval_ms": 10 * gap if gap else None,
                    "hits": PATTERNS[kind][0] if gap else 1,
                    **measure(speech, active, probe, clean, h, p, n),
                })
        report["trials"][name] = {"product": product, **state, "cases": cases}
        return {k: state[k] for k in ("settings", "raw_values")}

    base = trial("v1_100", "livetrack")
    trial("v1_97", "livetrack", gate.voice.mix_97(base))
    if "candidate" in files:
        trial("candidate_100", "candidate", base)
        trial("candidate_97", "candidate", gate.voice.mix_97(base))
    if "werman" in files:
        trial("werman", "werman")
    if any(host.file_identity(p) != hashes[k] for k, p in files.items()):
        raise ValueError("A plug-in file changed during the comparison.")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("voice", "noise", "livetrack", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--kind", choices=tuple(PATTERNS), required=True)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--werman", type=Path)
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("Choose a new output folder. Existing results are kept.")
    files = {k: vars(args)[k] for k in ("livetrack", "candidate", "werman") if vars(args)[k]}
    try:
        report = analyze(files, host.read_mono(args.voice), host.read_mono(args.noise), args.kind)
        text = json.dumps(report, indent=2, ensure_ascii=False, allow_nan=False)
        args.out.mkdir(parents=True, exist_ok=False)
        with (args.out / "report.json").open("x", encoding="utf8") as f:
            f.write(text + "\n")
    except (ValueError, OSError, RuntimeError) as exc:
        parser.error(str(exc))
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
