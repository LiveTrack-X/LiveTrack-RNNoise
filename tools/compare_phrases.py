# SPDX-License-Identifier: GPL-3.0-or-later
"""Inspect the beginnings, endings and quieter parts of a clean voice recording.

Run offline with a fresh V1 VST3. No device recording, playback or network access.
The default output is an aggregate report. --audio also saves a local review page
with the original speech, processed copies and time positions.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np

import compare_gate as gate
from compare_gate import HOP, RATE, frames, host, level, voice

GROUPS = ("first", "last", "quiet", "active")
CONDITIONS = ("v1_100", "v1_97", "v1_open", "candidate_100", "candidate_97", "candidate_open", "werman")


def sections(speech):
    """Choose every window once, before loading any plug-in."""
    if (speech.ndim != 1 or len(speech) < RATE or not np.isfinite(speech).all()
            or np.max(abs(speech)) >= 1. or level(speech) < -90.):
        raise ValueError("Provide at least one second of audible mono speech with peak headroom.")
    return select_windows(speech)


def centered(signal):
    """Remove the mean per 10 ms for a sensitivity check only. Never sent to the VST3 or WAV."""
    x = frames(np.asarray(signal, dtype=np.float64))
    return (x - x.mean(axis=1, keepdims=True)).ravel()


def select_windows(speech):
    x = frames(speech)
    rms = level(x, axis=1)
    floor = max(float(np.percentile(rms, 96)) - 19., -100.)
    active = rms > floor
    ids = np.flatnonzero(active)
    if not len(ids):
        raise ValueError("No active complete frames above the speech floor.")
    # A new phrase follows at least 20 silent 10 ms frames. Restrict both
    # windows to active frames so a gap cannot count as missing speech.
    gaps = np.diff(ids) > 20
    starts = ids[np.r_[True, gaps]]
    ends = ids[np.r_[gaps, True]]
    first, last = np.zeros_like(active), np.zeros_like(active)
    for a, b in zip(starts, ends):
        first[a:a + 6] = True
        last[max(0, b - 5):b + 1] = True
    quiet_limit = float(np.percentile(rms[active], 25))
    masks = dict(first=active & first, last=active & last, quiet=active & (rms <= quiet_limit), active=active)
    info = dict(phrases=len(starts), frame_ms=10, gap_ms=200, edge_ms=60, active_floor_dbfs=floor,
                quiet_limit_dbfs=quiet_limit, frames={k: int(v.sum()) for k, v in masks.items()},
                trailing_samples_omitted=int(len(speech) % HOP))
    return masks, info


def sensitivity(speech, masks):
    # A large constant offset can count as "active" and be rejected by the
    # denoiser. Flag those windows instead of silently excluding them.
    x = frames(np.asarray(speech, dtype=np.float64))
    offset = x.mean(axis=1) ** 2 >= .8 * np.mean(x ** 2, axis=1)
    counts = {key: int((offset & mask).sum()) for key, mask in masks.items()}
    ref = centered(speech)
    if level(ref) < -90.:
        return counts, None, None
    windows, info = select_windows(ref)
    info["trailing_samples_omitted"] = int(len(speech) % HOP)
    return counts, (ref, windows), info


def measure(speech, output, masks):
    if speech.shape != output.shape or not np.isfinite(output).all():
        raise ValueError("Expected finite, aligned mono output.")
    x, y = (frames(np.asarray(v, dtype=np.float64)) for v in (speech, output))
    power = (x * x).sum(axis=1)
    # Signed gain also counts polarity reversals and major phase shifts.
    gain = (x * y).sum(axis=1) / np.maximum(power, 1.e-16)
    lost = (gain < voice.THRESHOLD) & masks["active"]
    error = np.square(y - x).sum(axis=1)
    scores = {}
    for k, mask in masks.items():
        total = float(error[mask].sum())
        snr = None if not total else 10. * math.log10(float(power[mask].sum()) / total)
        scores[k] = {"below_6db_pct": 100. * float(lost[mask].mean()), "snr_db": snr}
    return scores, lost


def compare(files, speech, *, audio=False):
    masks, info = sections(speech)
    if "livetrack" not in files or set(files) - {"livetrack", "candidate", "werman"}:
        raise ValueError("Specify LiveTrack and optional candidate and werman plug-ins.")
    offset_counts, check, extra = sensitivity(speech, masks)
    hashes = {k: host.file_identity(p) for k, p in files.items()}
    known = [h for h in hashes.values() if h is not None]
    if len({host.plugin_path(p).resolve() for p in files.values()}) < len(files) or len(set(known)) != len(known):
        raise ValueError("Choose distinct plug-in files.")
    report = {
        "schema": 1, "sample_rate": RATE, "block": host.BLOCK, "sha256": hashes, "windows": info,
        "versions": {"numpy": np.__version__, "pedalboard": host.pedalboard.__version__,
                     "soundfile": host.sf.__version__, "scipy": host.scipy.__version__},
        "offset_dominated_frames": offset_counts, "centered_windows": extra,
        "trials": {}, "gate_effect": {},
    }
    clips = {"input": speech} if audio else {}
    drops = {}

    def trial(key, product, match=None):
        y, state = host.render(files[product], speech, match=match)
        settings = state["settings"]
        if product == "werman":
            needed = {"vad_threshold", "mix", "vad_grace_period_10ms_per_unit"}
            if "model" in settings or settings.get("bypass") != "Off" or not needed <= settings.keys():
                raise ValueError("Expected the werman VST3 at its own defaults.")
        elif match is None:
            if not gate.is_factory_default(settings):
                raise ValueError("Expected a fresh LiveTrack V1 at MAX and Mix 100%.")
        elif any(state[k] != v for k, v in match.items()):
            raise ValueError("Could not reproduce the matched controls.")
        scores, drops[key] = measure(speech, y, masks)
        alt = measure(check[0], centered(y), check[1])[0] if check else None
        report["trials"][key] = {"product": product, **state, "scores": scores, "centered_scores": alt}
        if audio:
            clips[key] = y
        return {k: state[k] for k in ("settings", "raw_values")}

    base = trial("v1_100", "livetrack")
    off = {"settings": dict(base["settings"], vad_gate="Off"),
           "raw_values": dict(base["raw_values"], vad_gate=0.)}
    for product, prefix in (("livetrack", "v1"), ("candidate", "candidate")):
        if product not in files:
            continue
        if product == "candidate":
            trial("candidate_100", product, base)
        trial(prefix + "_97", product, voice.mix_97(base))
        trial(prefix + "_open", product, off)
        on, without = drops[prefix + "_100"], drops[prefix + "_open"]
        report["gate_effect"][prefix] = {
            k: {"only_with_gate": int((mask & on & ~without).sum()),
                "only_without_gate": int((mask & ~on & without).sum()),
                "both": int((mask & on & without).sum())}
            for k, mask in masks.items()
        }
    if "werman" in files:
        trial("werman", "werman")
    if hashes != {k: host.file_identity(p) for k, p in files.items()}:
        raise ValueError("A plug-in changed during processing.")
    if audio:
        peak = max(float(abs(x).max()) for x in clips.values())
        report["listening_gain"] = min(1., .98 / peak)
    return report, clips


def table(report):
    rows = ["Percent of active frames with a voice projection below -6 dB",
            f"{'setting':18s}{'first':>10s}{'last':>10s}{'quiet':>10s}{'active':>10s}"]
    for name, trial in report["trials"].items():
        row = "".join(f"{trial['scores'][k]['below_6db_pct']:10.2f}" for k in GROUPS)
        rows.append(f"{name:18s}" + row)
    rows.append("Frames can overlap across columns. Lower percentages mean fewer large reductions.")
    counts = report["offset_dominated_frames"]
    rows.append(f"Frames dominated by the 10 ms mean (>=80% of power): {counts['active']}.")
    if report["centered_windows"]:
        rows.append("See centered_scores for a second measurement after removing each 10 ms mean.")
    return "\n".join(rows)


def render_page(report, clips):
    """The page receives only numbers and known identifiers, never arbitrary paths or host text."""
    x = clips["input"]
    masks, meta = sections(x)
    if meta != report["windows"] or set(clips) != set(report["trials"]) | {"input"}:
        raise ValueError("The listening files do not match the report.")
    gain = min(1., .98 / max(float(abs(y).max()) for y in clips.values()))
    if gain != report["listening_gain"]:
        raise ValueError("Inconsistent playback gain.")
    counts, check, extra = sensitivity(x, masks)
    if counts != report["offset_dominated_frames"] or extra != report["centered_windows"]:
        raise ValueError("Inconsistent reference windows.")

    def pack(ref, groups, windows, name_of_score):
        selected = {k: np.flatnonzero(m).tolist() for k, m in groups.items()}
        payload = {"count": windows["phrases"], "groups": selected,
                   "level": np.round(level(frames(ref), axis=1), 1).tolist(), "trials": []}
        for name, trial in report["trials"].items():
            if name not in CONDITIONS:
                raise ValueError("Unknown setting.")
            output = clips[name] if name_of_score == "scores" else centered(clips[name])
            scores, dropped = measure(ref, output, groups)
            if scores != trial[name_of_score]:
                raise ValueError("An audio file has changed since measurement.")
            payload["trials"].append([name, [round(scores[k]["below_6db_pct"], 2) for k in GROUPS],
                                      np.flatnonzero(dropped).tolist()])
        return payload

    data = {
        "gain": gain, "seconds": len(x) / RATE, "offset": [counts[k] for k in GROUPS],
        "main": pack(x, masks, meta, "scores"),
        "check": pack(check[0], check[1], extra, "centered_scores") if check else None,
    }
    src = Path(__file__).with_name("phrase_player.html").read_text(encoding="utf8")
    if src.count("__PHRASE_DATA__") != 1:
        raise ValueError("Invalid listening page template.")
    return src.replace("__PHRASE_DATA__", json.dumps(data, allow_nan=False, separators=(",", ":")))


def save(folder, report, clips):
    text = json.dumps(report, ensure_ascii=False, allow_nan=False, indent=2)
    page = render_page(report, clips) if clips else None
    folder.mkdir(parents=True, exist_ok=False)
    for name, x in clips.items():
        with (folder / (name + ".wav")).open("x+b") as stream:
            host.sf.write(stream, x * report["listening_gain"], RATE, format="WAV", subtype="PCM_24")
    if page:
        with (folder / "index.html").open("x", encoding="utf8") as stream:
            stream.write(page)
    with (folder / "report.json").open("x", encoding="utf8") as stream:
        stream.write(text + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("voice", "livetrack", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--candidate", type=Path, help="Match a second LiveTrack VST3 to the same controls.")
    parser.add_argument("--werman", type=Path, help="Also measure werman at its own defaults.")
    parser.add_argument("--audio", action="store_true", help="Save private WAV files and a local listening page.")
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("Choose a new output directory.")
    files = {k: vars(args)[k] for k in ("livetrack", "candidate", "werman") if vars(args)[k]}
    try:
        report, clips = compare(files, host.read_mono(args.voice), audio=args.audio)
        save(args.out, report, clips)
    except (OSError, ValueError, RuntimeError) as exc:
        parser.error(str(exc))
    print(table(report))


if __name__ == "__main__":
    main()
