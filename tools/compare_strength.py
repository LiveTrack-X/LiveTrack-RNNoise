# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the same voice and device hits at full, half and quarter device amplitude.

Supply two aligned 48 kHz mono stems. The output contains aggregate numbers
and VST3 settings, without waveform, event timing, text or input paths.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from scipy import signal

import compare_gate as gate
from compare_vst3 import HOP, RATE, db, frames, level

host = gate.host
LEVELS = {"full": 1., "half": .5, "quarter": .25}
LENGTH = HOP // 2
LIMIT = 10. ** (-6. / 20.)
WERMAN_DEFAULTS = {
    "vad_threshold": "0.85", "vad_grace_period_10ms_per_unit": "20",
    "retroactive_vad_grace_period_10ms_per_unit": "0", "mix": "1.00", "bypass": "Off",
}


def dot(a, b):
    return np.einsum("ij,ij->i", a, b, dtype=np.float64)


def regions(voice, device):
    """Pick one 5 ms window per 10 ms overlap, using the unscaled input alone."""
    if (voice.ndim != 1 or voice.shape != device.shape or len(voice) < RATE
            or not np.isfinite(voice).all() or not np.isfinite(device).all()):
        raise ValueError("Use two finite, equal-length mono tracks of at least one second each.")
    if max(abs(voice).max(), abs(device).max(), abs(voice + device).max()) >= 1.:
        raise ValueError("Lower both stems equally to leave peak headroom.")
    speech = level(frames(voice), axis=1)
    band = signal.butter(4, [2000, 14500], fs=RATE, btype="bandpass", output="sos")
    contacts = level(frames(signal.sosfilt(band, device)), axis=1)
    active = speech > np.percentile(speech, 96) - 19.
    overlap = np.flatnonzero(active & (contacts > contacts.max() - 18.))
    if len(overlap) < 3 or contacts.max() < -120.:
        raise ValueError("Need at least three 10 ms overlaps with clear device sound.")
    # Choose the strongest broadband portion of the device reference.
    # A sustained stroke may occupy more than one window.
    n = frames(device)[overlap]
    scores = []
    for offset in (0, LENGTH // 2, LENGTH):
        z = n[:, offset:offset + LENGTH]
        scores.append(dot(z, z))
    start = overlap * HOP + np.argmax(scores, axis=0) * (LENGTH // 2)
    indices = start[:, None] + np.arange(LENGTH)
    v, n = voice[indices], device[indices]
    ss, nn, sn = dot(v, v), dot(n, n), dot(v, n)
    # Reject degenerate or nearly collinear stems and windows in which
    # the selected half contains little of the frame's voice energy.
    full = frames(voice)[overlap]
    good = ((ss > 1e-13) & (nn > 1e-13) & (sn * sn < .99 * ss * nn)
            & (ss >= .025 * dot(full, full)))
    if good.sum() < 3:
        raise ValueError("Need at least three independent, voiced 5 ms device windows.")
    return indices[good], int((~good).sum())


def measure(s, n, baseline, mixed):
    """Separate the change relative to this plug-in's own clean pass.

    The fit estimates the component aligned with the known device track.
    Nonlinear changes to speech can also project onto the device.
    """
    delta = mixed - baseline
    ss, nn, sn = dot(s, s), dot(n, n), dot(s, n)
    ds, dn = dot(delta, s), dot(delta, n)
    beta = (ss * dn - sn * ds) / (ss * nn - sn * sn)
    original = dot(baseline, s) / ss
    voice = original + (ds - beta * sn) / ss
    audible = original >= LIMIT
    leaked = beta[:, None] * n
    peak = np.sqrt(dot(leaked, leaked) / LENGTH)
    extra = voice[audible] < LIMIT * original[audible]
    return {
        "input_device_dbfs": float(level(n)),
        "aligned_device_dbfs": float(level(leaked)),
        "aligned_device_p90_dbfs": float(db(np.percentile(peak, 90))),
        "aligned_device_gain_db": float(db(np.sqrt(np.average(beta ** 2, weights=nn)))),
        "voice_below_minus6_pct": float(100. * np.mean(voice < LIMIT)),
        "clean_below_minus6_pct": float(100. * np.mean(~audible)),
        "usable_clean_windows": int(audible.sum()),
        "extra_voice_drop_pct": float(100. * np.mean(extra)) if extra.size else None,
        "change_to_voice_db": float(level(delta) - level(s)),
        "mixture_snr_db": float(level(s) - level(mixed - s)),
    }


def compare(files, voice, device):
    indices, skipped = regions(voice, device)
    if "livetrack" not in files or set(files) - {"livetrack", "candidate", "werman"}:
        raise ValueError("Specify LiveTrack and optionally candidate and werman plug-ins.")
    hashes = {key: host.file_identity(file) for key, file in files.items()}
    known = [h for h in hashes.values() if h is not None]
    if len({host.plugin_path(p).resolve() for p in files.values()}) != len(files) or len(set(known)) != len(known):
        raise ValueError("Use distinct VST3 files.")
    report = {
        "schema": 1, "sample_rate": RATE, "block": host.BLOCK, "sha256": hashes,
        "versions": {"pedalboard": host.pedalboard.__version__, "numpy": np.__version__,
                     "scipy": host.scipy.__version__, "soundfile": host.sf.__version__},
        "window_ms": 5, "windows": len(indices), "skipped": skipped,
        "device_amplitudes": dict(LEVELS), "trials": {},
    }

    def trial(key, product, match=None):
        baseline, state = host.render(files[product], voice, match=match)
        settings = state["settings"]
        if state["latency_samples"] != 1440:
            raise ValueError("Expected 1,440 samples of latency.")
        if product == "werman":
            if settings != WERMAN_DEFAULTS:
                raise ValueError("Expected the default controls from werman v1.22.")
        elif match is None:
            if not gate.is_factory_default(settings):
                raise ValueError("Expected a fresh LiveTrack V1 at MAX and Mix 100%.")
        elif any(state[k] != v for k, v in match.items()):
            raise ValueError("Could not reproduce the matched controls.")
        values = {}
        for label, scale in LEVELS.items():
            # Fresh instance per render. Hold voice, timing, peak scale and
            # window selection fixed across all arms, without normalization.
            y, current = host.render(files[product], voice + scale * device, match=match)
            if state != current:
                raise ValueError("The plug-in settings or latency changed.")
            values[label] = measure(voice[indices], scale * device[indices], baseline[indices], y[indices])
        report["trials"][key] = {"product": product, **state, "levels": values}
        return {k: state[k] for k in ("settings", "raw_values")}

    base = trial("v1_100", "livetrack")
    trial("v1_97", "livetrack", gate.voice.mix_97(base))
    if "candidate" in files:
        trial("candidate_100", "candidate", base)
        trial("candidate_97", "candidate", gate.voice.mix_97(base))
    if "werman" in files:
        trial("werman", "werman")
    if hashes != {key: host.file_identity(file) for key, file in files.items()}:
        raise ValueError("A plug-in changed during processing.")
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("livetrack", "voice", "noise", "out"):
        p.add_argument("--" + name, type=Path, required=True)
    for name in ("candidate", "werman"):
        p.add_argument("--" + name, type=Path)
    args = p.parse_args()
    if args.out.exists() or args.out.is_symlink():
        p.error("Choose an unused report path.")
    files = {k: getattr(args, k) for k in ("livetrack", "candidate", "werman") if getattr(args, k)}
    result = compare(files, host.read_mono(args.voice), host.read_mono(args.noise))
    text = json.dumps(result, indent=2, allow_nan=False)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open("x", encoding="utf-8") as f:
        f.write(text + "\n")
    print("5 ms windows", result["windows"], "skipped", result["skipped"])
    print("trial level   device RMS dBFS   device p90 dBFS   voice below -6 dB (%)   SNR (dB)")
    for key, trial in result["trials"].items():
        for label, v in trial["levels"].items():
            print(key, label, *(round(v[name], 2) for name in (
                "aligned_device_dbfs", "aligned_device_p90_dbfs", "voice_below_minus6_pct", "mixture_snr_db")))


if __name__ == "__main__":
    main()
