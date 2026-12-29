# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare a final keystroke or click with and without earlier copies of the same hit.

Use separate, mono 48 kHz voice and device recordings. They need not be aligned.
Use --after-speech to compare repeated devices and isolated hits after a phrase.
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
END = 90
DELAYS = (5, 15, 25, 45, 65)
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


def _inputs(voice, device, min_voice):
    for x, size in ((voice, min_voice), (device, RATE)):
        if x.ndim != 1 or len(x) < size or not np.isfinite(x).all():
            raise ValueError(f"Supply finite mono audio, voice >= {min_voice / RATE:g} s and device >= 1 s.")
        if np.max(np.abs(x)) >= 1. or np.max(np.abs(x)) < 1.e-7:
            raise ValueError("A stem is silent or has no peak headroom.")
    levels = level(frames(voice), axis=1)
    active = levels > max(-120., float(np.percentile(levels, 96)) - 19.)
    ramp = .5 - .5 * np.cos(np.linspace(0., np.pi, HOP))
    # Include a possible final partial frame when finding the strongest hit.
    d = frames(np.pad(device.astype(np.float64), (0, (-len(device)) % HOP)))
    j = int(np.argmax(level(d, axis=1)))
    hit = np.pad(d, ((2, 4), (0, 0)))[j:j + 7].copy()
    hit[0] *= ramp
    hit[-1] *= ramp[::-1]
    rms = np.sqrt(np.mean(hit[2] ** 2))
    if rms < 1.e-7:
        raise ValueError("The device excerpt has insufficient energy.")
    return active, hit / rms, ramp


def prepare(voice, device):
    """Choose one 1.52 s voice excerpt and a tapered 70 ms device excerpt."""
    active, hit, ramp = _inputs(voice, device, (CENTER + POST + 1) * HOP)
    i = _center(active)
    sl = slice(i - CENTER, i + POST)
    speech = frames(voice)[sl].astype(np.float64, copy=True)
    speech[0] *= ramp
    speech[-1] *= ramp[::-1]
    return speech, active[sl], hit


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


def speech_cases(run, speech, active, clean, inputs, kind):
    """Compare identical last strikes in single and repeated contexts."""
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
    return cases


def prepare_pause(voice, device, background_dbfs=None, seed=784242):
    """Use the same 900 ms speech prefix, fade and background in each render."""
    if background_dbfs is not None and background_dbfs not in (-78, -60, -48):
        raise ValueError("Choose a background level of -78, -60 or -48 dBFS.")
    if type(seed) is not int or seed < 0 or seed >= 2**64:
        raise ValueError("Use a nonnegative integer seed smaller than 2^64.")
    active, hit, _ = _inputs(voice, device, RATE)
    stops = np.flatnonzero(active) + 1
    stops = stops[stops >= END]
    if not len(stops):
        raise ValueError("Need an active voice frame at or after 900 ms.")
    counts = np.r_[0, active.cumsum()]

    def rank(end):
        a, b, c = (int(counts[end] - counts[end - length]) for length in (5, 20, 80))
        return min(4, a), min(15, b), c, b, a, -int(end)

    stop = max(stops, key=rank)
    voice_cut = np.zeros((END + 84, HOP), dtype=np.float64)
    voice_cut[:END] = frames(voice)[stop - END:stop]
    ramp = (.5 - .5 * np.cos(np.linspace(0., np.pi, 2 * HOP))).reshape(2, HOP)
    voice_cut[:2] *= ramp
    voice_cut[END - 2:END] *= ramp[::-1, ::-1]
    if background_dbfs is not None:
        # Tilt towards lower frequencies. Reuse one realization for all controls.
        rng = np.random.default_rng(seed)
        hz = np.fft.rfftfreq(voice_cut.size, 1. / RATE)
        spectrum = np.fft.rfft(rng.normal(0., 1., voice_cut.size))
        spectrum /= np.sqrt(np.maximum(hz, 120.))
        spectrum[(hz < 65.) | (hz >= 14500.)] = 0.
        bed = np.fft.irfft(spectrum, voice_cut.size)
        bed /= np.sqrt(np.mean(bed * bed))
        voice_cut += bed.reshape(voice_cut.shape) * 10. ** (background_dbfs / 20.)
    if np.max(np.abs(voice_cut)) >= 1.:
        raise ValueError("Leave headroom for the background.")
    return voice_cut, hit


def pause_inputs(baseline, hit):
    """Generate identical strikes at fixed delays, individually and together."""
    groups = {}
    for dbfs in LEVELS:
        event = hit * 10. ** (dbfs / 20.)
        singles = []
        for t in DELAYS:
            d = np.zeros_like(baseline)
            d[END + t - 2:END + t + 5] = event
            singles.append(d)
        repeated = np.sum(singles, axis=0)
        if np.max(np.abs(baseline + repeated)) >= 1.:
            raise ValueError("Insufficient headroom for the device event.")
        groups[dbfs] = (singles, repeated)
    return groups


def _absolute(power):
    return float(10. * np.log10(max(1.e-14, float(power))))


def pause_cases(run, baseline, control, inputs):
    """Measure total output and its change against the no-device reference."""
    def render(events, start):
        output = run(baseline + events)
        before = END + start - 12
        if not np.array_equal(output[:before], control[:before]):
            raise ValueError("Outputs diverged well before the first device sound.")
        return output

    def scores(signal, output, t):
        w = slice(END + t - 2, END + t + 5)
        ref, y = control[w], output[w]
        delta = y - ref
        return {
            "input_peak_dbfs": _absolute(_peak(signal[w])),
            "output_peak_dbfs": _absolute(_peak(y)),
            "change_peak_dbfs": _absolute(_peak(delta)),
            "output_rms_dbfs": _absolute(np.mean(y ** 2)),
            "change_rms_dbfs": _absolute(np.mean(delta ** 2)),
            "control_rms_dbfs": _absolute(np.mean(ref ** 2)),
            "output_silent": not np.any(y),
        }

    rows = []
    for dbfs, (singles, repeated) in inputs.items():
        train = render(repeated, DELAYS[0])
        for i, (t, one) in enumerate(zip(DELAYS, singles)):
            single = render(one, t)
            if i == 0 and not np.array_equal(single[:END + t + 5], train[:END + t + 5]):
                raise ValueError("The first strike must match the isolated control.")
            rows.append({
                "peak_frame_dbfs": dbfs, "delay_ms": t * 10, "hits_so_far": i + 1,
                "single": scores(one, single, t), "repeated": scores(repeated, train, t),
            })
    return rows


def analyze(files, voice, device, kind, *, after_speech=False, background_dbfs=None, seed=None):
    if kind not in PATTERNS:
        raise ValueError("Choose keys or mouse.")
    if seed is not None and background_dbfs is None:
        raise ValueError("Use --seed with --background-dbfs.")
    if after_speech:
        if background_dbfs is not None and seed is None:
            seed = 784242
        speech, hit = prepare_pause(voice, device, background_dbfs, seed if seed is not None else 0)
        inputs = pause_inputs(speech, hit)
    else:
        if background_dbfs is not None:
            raise ValueError("Use --background-dbfs with --after-speech.")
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
        "hit_ms": 70, "peak_ms": 2.5, "frame_ms": 10, "trials": {},
    }
    if after_speech:
        report.update(schema=2, scene="after_speech", floor_dbfs=-140, prefix_ms=10 * END,
                      delays_ms=[10 * t for t in DELAYS], background_dbfs=background_dbfs, seed=seed)
    else:
        report["power_floor_db"] = -120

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

        if after_speech:
            cases = pause_cases(run, speech, clean, inputs)
        else:
            cases = speech_cases(run, speech, active, clean, inputs, kind)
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
    parser.add_argument("--after-speech", action="store_true",
                        help="Compare single hits and a five-hit sequence in a pause after speech.")
    parser.add_argument("--background-dbfs", type=int, choices=(-78, -60, -48),
                        help="Add fixed synthetic noise to the pause test, including its speech prefix.")
    parser.add_argument("--seed", type=int, help="Background noise seed (default 784242).")
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--werman", type=Path)
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("Choose a new output folder. Existing results are kept.")
    files = {k: vars(args)[k] for k in ("livetrack", "candidate", "werman") if vars(args)[k]}
    try:
        report = analyze(files, host.read_mono(args.voice), host.read_mono(args.noise), args.kind,
                         after_speech=args.after_speech, background_dbfs=args.background_dbfs, seed=args.seed)
        text = json.dumps(report, indent=2, ensure_ascii=False, allow_nan=False)
        args.out.mkdir(parents=True, exist_ok=False)
        with (args.out / "report.json").open("x", encoding="utf8") as f:
            f.write(text + "\n")
    except (ValueError, OSError, RuntimeError) as exc:
        parser.error(str(exc))
    print(args.out / "report.json")


if __name__ == "__main__":
    main()
