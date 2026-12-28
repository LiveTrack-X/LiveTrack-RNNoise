# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare VST3 settings across paired recordings, with one vote per independent unit."""
import argparse
import csv
import hashlib
import itertools
import json
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np

import compare_voice as voice


DRAWS = 20_000
SEED = 210731
COLUMNS = ("unit", "voice", "noise", "source_rate")
COMMON = "extra_voice_drop_pct"
MEASURES = {
    "clean": ("active_snr_db", "onset_gain_db", "tail_gain_db", "loss_over_12_db_pct"),
    "mixed": ("overlap_snr_db", "voice_gain_db", "device_gain_db"),
    "overlap": ("device_rms_gain_db", "device_p90_gain_db", "below_6db_pct"),
}
REGIONS = ("clean_snr_db", "mixed_snr_db", "below_6db_pct", "device_rms_gain_db")


def cases(path):
    """Paths are relative to the manifest. Plug-in paths come only from the CLI."""
    with path.open(encoding="utf-8-sig", newline="") as f:
        reader = csv.DictReader(f, strict=True)
        if tuple(reader.fieldnames or ()) != COLUMNS:
            raise ValueError("Expected this CSV header: " + ",".join(COLUMNS))
        for row in reader:
            if None in row or not all((v or "").strip() for v in row.values()):
                raise ValueError(f"Incomplete or extra fields at line {reader.line_num}.")
            unit, speech, noise, rate = (row[k].strip() for k in COLUMNS)
            if not rate.isdecimal() or int(rate) <= 0:
                raise ValueError(f"Use a positive original voice rate at line {reader.line_num}.")
            yield unit, path.parent / speech, path.parent / noise, int(rate)


def metadata(report):
    """Reject changed host controls, plug-in hashes, and incompatible processing versions."""
    return {
        **{k: report[k] for k in ("sample_rate", "block", "contact_window_db", "versions", "sha256")},
        "band_analysis": {k: v for k, v in report["bands"].items() if k != "voice_source_rate"},
        "trials": {key: {k: info[k] for k in ("product", "latency_samples", "settings", "raw_values")}
                   for key, info in report["trials"].items()},
    }


def metrics(trial):
    scores = {f"{group}.{k}": trial[group][k]
              for group, names in MEASURES.items() for k in names}
    for low, high in voice.BANDS:
        band = f"{low}_{high}"
        for key in REGIONS:
            scores[band + "." + key] = trial["bands"][band][key]
    return scores


def reduce_report(report):
    """Only extra attenuation uses the frame intersection of both clean passes."""
    scores = {key: metrics(v) for key, v in report["trials"].items()}
    common = {(p["left"], p["right"]): (p["left_extra_pct"], p["right_extra_pct"])
              for p in report["pairs"]}
    results = {}
    for a, b in itertools.combinations(scores, 2):
        pair = {metric: (value, scores[b][metric]) for metric, value in scores[a].items()}
        pair[COMMON] = common[a, b]
        results[a, b] = pair
    return results


def bootstrap(delta):
    """Rows are independent units. Columns share draws, including the left/right pairing."""
    n, m = delta.shape
    rng = np.random.default_rng(SEED)
    draws = np.empty((DRAWS, m))
    step = max(1, min(1024, 500_000 // (n * m)))
    for start in range(0, DRAWS, step):
        count = min(step, DRAWS - start)
        indices = rng.integers(n, size=(count, n))
        draws[start:start + count] = delta[indices].mean(axis=1)
    return np.quantile(draws, [.025, .975], axis=0)


def summarize(rows):
    """Average takes first. Use complete pairs only, with explicit coverage for each metric."""
    groups = defaultdict(list)
    for unit, row in rows:
        groups[unit].append(row)
    names = list(rows[0][1])
    # Only explicit missing values can exclude a take. Reject non-finite measurements.
    per_unit = []
    for unit in sorted(groups):
        raw = [[r[k] for k in names] for r in groups[unit]]
        if any(v is not None and not np.isfinite(v) for row in raw for pair in row for v in pair):
            raise ValueError("Non-finite measurement.")
        values = np.array(raw, dtype=float)
        per_unit.append(values.mean(axis=0))
    means = np.stack(per_unit)
    valid = np.isfinite(means).all(axis=2)
    masks = defaultdict(list)
    for i, include in enumerate(valid.T):
        masks[tuple(include)].append(i)
    result = {}
    for mask, columns in masks.items():
        data = means[list(mask)][:, columns]
        n = len(data)
        delta = data[:, :, 1] - data[:, :, 0]
        limits = bootstrap(delta) if n > 1 else None
        for j, column in enumerate(columns):
            left, right = data[:, j].mean(axis=0).tolist() if n else (None, None)
            result[names[column]] = {
                "units": n, "left": left, "right": right,
                "delta": float(delta[:, j].mean()) if n else None,
                "interval95": limits[:, j].tolist() if n > 1 else None,
            }
    return {k: result[k] for k in names}


def read_pair(speech_file, noise_file):
    speech, noise = map(voice.host.read_mono, (speech_file, noise_file))
    signature = tuple(hashlib.sha256(x.tobytes()).digest() for x in (speech, noise))
    return speech, noise, signature


def preflight(manifest):
    """Validate all input pairs before rendering without caching a corpus in memory."""
    voices, seen, planned = {}, set(), []
    for i, (unit, speech_file, noise_file, rate) in enumerate(cases(manifest), 1):
        try:
            speech, noise, signature = read_pair(speech_file, noise_file)
            voice.masks(speech, noise)
            if signature in seen:
                raise ValueError("Duplicate recording pair.")
            seen.add(signature)
            if voices.setdefault(signature[0], (unit, rate)) != (unit, rate):
                raise ValueError("Keep repeated speech in one unit at the same source rate.")
            planned.append((unit, speech_file, noise_file, rate, signature))
        except (ValueError, RuntimeError, OSError) as error:
            raise ValueError(f"Recording pair {i}: {error}") from error
    if not planned:
        raise ValueError("No recording pairs in the manifest.")
    return planned


def compare(files, manifest):
    planned = preflight(manifest)
    grouped = defaultdict(list)
    rates = Counter()
    meta = None
    for i, (unit, speech_file, noise_file, rate, expected) in enumerate(planned, 1):
        try:
            speech, noise, signature = read_pair(speech_file, noise_file)
            if signature != expected:
                raise ValueError("Input audio changed after validation.")
            report, _ = voice.analyze(files, speech, noise, voice_source_rate=rate)
            current = metadata(report)
            if meta is None:
                meta = current
            elif meta != current:
                raise ValueError("A plug-in, setting, latency, or processing version changed.")
            for pair, row in reduce_report(report).items():
                grouped[pair].append((unit, row))
            rates[rate] += 1
        except (ValueError, RuntimeError, OSError) as error:
            raise ValueError(f"Recording pair {i}: {error}") from error
    return {
        "schema": 1, "units": len({row[0] for row in planned}),
        "recordings": len(planned), "source_rates": {str(k): rates[k] for k in sorted(rates)},
        "resampling": {"group_by": "unit", "draws": DRAWS, "seed": SEED, "method": "paired percentile"},
        "host": meta,
        "pairs": [{"left": a, "right": b, "metrics": summarize(rows)}
                  for (a, b), rows in grouped.items()],
    }


def write(report, out):
    # The interactive report gets only fixed condition IDs and numeric summaries.
    payload = {k: report[k] for k in ("recordings", "units", "pairs")}
    body = json.dumps(payload, allow_nan=False).replace("<", "\\u003c").replace("&", "\\u0026")
    page = Path(__file__).with_name("batch_report.html").read_text(encoding="utf-8")
    if page.count("__RESULTS__") != 1:
        raise ValueError("Invalid report template.")
    summary = json.dumps(report, ensure_ascii=False, allow_nan=False, indent=2)
    out.mkdir(parents=True, exist_ok=False)
    for name, text in (("summary.json", summary), ("index.html", page.replace("__RESULTS__", body))):
        with (out / name).open("x", encoding="utf-8") as f:
            f.write(text + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, required=True, help="CSV with " + ",".join(COLUMNS))
    parser.add_argument("--livetrack", type=Path, required=True)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--werman", type=Path)
    parser.add_argument("--out", type=Path, required=True, help="New folder for aggregate results only.")
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("Use a new output folder.")
    files = {k: vars(args)[k] for k in ("livetrack", "werman", "candidate") if vars(args)[k]}
    try:
        report = compare(files, args.manifest)
        write(report, args.out)
    except (ValueError, RuntimeError, OSError, csv.Error) as error:
        parser.error(str(error))
    print(f"{report['recordings']} pairs, {report['units']} units. Open {args.out / 'index.html'}")


if __name__ == "__main__":
    main()
