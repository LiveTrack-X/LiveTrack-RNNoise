# SPDX-License-Identifier: GPL-3.0-or-later
"""Explain overlap errors in a local compare_vst3.py --audio result without loading a plug-in."""
import argparse
import json
import math
from pathlib import Path

import numpy as np
import soundfile as sf

import compare_vst3 as compare


# Only the built-in trial names are allowed to select files from the report directory.
TRIALS = (
    "werman", "livetrack", "candidate", "original", "livetrack_max", "original_max",
    "candidate_matched", "werman_wet", "livetrack_wet", "original_wet", "candidate_wet",
)


def decompose(voice, noise, output, overlap):
    """Partition squared error relative to the clean signal on the supplied 10 ms mask.

    Project onto the voice first. Shared signal energy goes to that axis. Fit the
    independent device direction per frame only if the two stems can be separated.
    Keep every selected sample in the total, including ambiguous and quiet frames.
    """
    arrays = [np.asarray(x, dtype=np.float64) for x in (voice, noise, output)]
    mask = np.asarray(overlap)
    if any(x.ndim != 1 or x.shape != arrays[0].shape or not np.isfinite(x).all()
           for x in arrays):
        raise ValueError("Use finite mono signals of identical length.")
    if mask.dtype != np.bool_ or mask.shape != (len(arrays[0]) // compare.HOP,) or not mask.any():
        raise ValueError("Need a nonempty Boolean mask over complete frames.")
    v, n, y = (compare.frames(x)[mask] for x in arrays)

    def dot(a, b):
        return np.einsum("ij,ij->i", a, b)

    ss, nn, sn = dot(v, v), dot(n, n), dot(v, n)
    ref = ss.sum()
    if ref <= 1e-13:
        raise ValueError("No reference voice in this interval.")

    def ratio(a, b):
        return np.divide(a, b, out=np.zeros_like(a), where=b > 0)

    # Fit error, not output. Identity has zero error even at floating point precision.
    error = y - v
    voice_error = ratio(dot(error, v), ss)
    mean = float(voice_error @ ss / ref)
    remaining = error - voice_error[:, None] * v
    independent = n - ratio(sn, ss)[:, None] * v
    reliable = (ss > 1e-13) & (nn > 1e-13) & (sn * sn < .99 * ss * nn)
    gain = np.divide(dot(remaining, independent), dot(independent, independent),
                     out=np.zeros_like(ss), where=reliable)
    device = gain[:, None] * independent
    other = remaining - device
    components = {
        "mean_voice_gain_error": mean ** 2,
        "voice_gain_variation": float((voice_error - mean) ** 2 @ ss / ref),
        "device_orthogonal_to_voice": float(dot(device, device).sum() / ref),
        "remaining_error": float(dot(other, other).sum() / ref),
    }
    total = float(dot(error, error).sum() / ref)
    if not math.isclose(math.fsum(components.values()), total, rel_tol=1e-9, abs_tol=1e-15):
        raise ArithmeticError("Error components did not sum to the measured error.")
    return {
        "frames_10ms": len(v),
        "frames_with_device_fit": int(reliable.sum()),
        "mean_voice_projection": 1. + mean,
        "error_energy_pct_of_voice": 100. * total,
        "parts_pct_of_voice": {k: 100. * value for k, value in components.items()},
    }


def analyze(folder, voice_file, noise_file):
    voice, noise = map(compare.read_mono, (voice_file, noise_file))
    active, overlap = compare.masks(voice, noise)
    report = json.loads((folder / "report.json").read_text(encoding="utf8"))
    if (report.get("sample_rate") != compare.RATE or report.get("frames") != len(voice)
            or report.get("active_frames_10ms") != int(active.sum())
            or report.get("overlap_frames_10ms") != int(overlap.sum())):
        raise ValueError("Comparison and input stems differ in length, sample rate or frame selection.")

    def wav(name):
        path = folder / (name + ".wav")
        if not path.is_file() or path.is_symlink():
            raise ValueError(f"Missing local {name}.wav. Use compare_vst3.py with --audio.")
        # A muted output is a valid observation, unlike a silent reference stem.
        x, rate = sf.read(path, dtype="float64")
        if rate != compare.RATE or x.shape != voice.shape or not np.isfinite(x).all():
            raise ValueError(f"Invalid render for {name}.")
        return x

    for name, expected in (("reference", voice), ("mixture", voice + noise)):
        if not np.array_equal(wav(name), expected.astype(np.float32)):
            raise ValueError(f"The {name} render does not match these stems.")
    trials = {}
    for key in TRIALS:
        if key not in report:
            continue
        render = wav(key)
        scores = compare.score(voice, noise, render, active, overlap)
        if not all(math.isclose(v, report[key][k], abs_tol=1.e-6, rel_tol=1.e-8)
                   for k, v in scores.items()):
            raise ValueError(f"The {key} render disagrees with report.json.")
        trials[key] = {"overlap_snr_db": scores["overlap_snr_db"],
                       **decompose(voice, noise, render, overlap)}
    if not {"livetrack", "werman"}.issubset(trials):
        raise ValueError("The comparison lacks the two startup trials.")
    return {"sample_rate": compare.RATE, "frame_samples": compare.HOP, "trials": trials}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("comparison", "voice", "noise"):
        parser.add_argument("--" + field, type=Path, required=True)
    args = parser.parse_args()
    try:
        result = analyze(args.comparison, args.voice, args.noise)
    except (OSError, ValueError, KeyError, TypeError, RuntimeError) as exc:
        parser.error(str(exc))
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
