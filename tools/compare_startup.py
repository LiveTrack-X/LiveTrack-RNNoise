# SPDX-License-Identifier: GPL-3.0-or-later
"""Check V1 startup and one-sided routing in fresh VST3 instances at 48 kHz.

Run the built-in signal or the first half-second of a mono file. Optionally
keep the recorded lead-in to an event. No playback, recording or access to
live host settings. The report contains measurements and no audio.
"""
import argparse
import json
from pathlib import Path

import numpy as np

import compare_vst3 as host
from compare_gate import DEFAULTS

RATE = host.RATE
LATENCY = 1440
PRE_ROLL = 14777
SPAN = RATE // 2
PROFILES = {
    # Startup value, displayed name, arm on signal
    "off": (0., "Off", False),
    "soft": (.5, "Soft (1 ms)", False),
    "quiet": (1., "Quiet (120 ms)", False),
    "soft_signal": (.5, "Soft (1 ms)", True),
    "quiet_signal": (1., "Quiet (120 ms)", True),
}
ROUTES = ("mono", "left", "right", "stereo")
LEVELS = ("Any", "-84 dB", "-72 dB", "-66 dB")
AUTO_LEVELS = ("-100 dB", "-84 dB", "-72 dB", "-60 dB")


def probe():
    # A constant test frequency with a short noise burst. Keep the first
    # sample nonzero and include voiced energy well beyond the longest fade.
    t = np.arange(SPAN) / RATE
    burst = np.random.default_rng(8107).uniform(-.2, .2, SPAN)
    return (.21 * np.cos(2 * np.pi * 187 * t) + .09 * np.sin(2 * np.pi * 731 * t)
            + burst * np.exp(-t * 130)).astype(np.float32)


def recording(path):
    audio, rate = host.sf.read(path, dtype="float32")
    if rate != RATE or audio.ndim != 1 or not np.isfinite(audio).all():
        raise ValueError("Use a finite mono file at 48 kHz.")
    if not np.any(audio):
        raise ValueError("The input is silent.")
    return audio


def input_clip(path, *, audio=None):
    if path is None:
        return probe(), 0
    if audio is None:
        audio = recording(path)
    start = int(np.argmax(audio != 0.))
    clip = audio[start:start + SPAN]
    if np.max(np.abs(clip)) > 1.:
        raise ValueError("Leave headroom and keep the peak at or below full scale.")
    return np.pad(clip, (0, SPAN - len(clip))), start


def layout(x, route):
    if route == "mono":
        return x
    if route == "stereo":
        return np.stack([x, x])
    blank = np.zeros_like(x)
    if route == "left":
        return np.stack([x, blank])
    if route == "right":
        return np.stack([blank, x])
    raise ValueError("Unknown input route.")


def render(path, x, route, profile, block, level=None, auto_level=None):
    plugin = host.pedalboard.load_plugin(str(host.plugin_path(path).resolve()))

    def settings():
        return {k: p.string_value for k, p in plugin.parameters.items()}

    fresh = settings()
    initial = fresh.get("startup_on_signal")
    factory = dict(DEFAULTS, channel_mode="Stereo", mono_source="Average",
                   startup="Soft (1 ms)", startup_on_signal=initial)
    triggered = dict(factory, startup_level="Any")
    if initial not in ("On", "Off") or fresh not in (factory, triggered, dict(triggered, auto_level="-100 dB")):
        raise ValueError("Expected V1 with channel selection and On signal, at MAX and 100% Mix.")

    expected = fresh.copy()

    def set_value(key, value, label):
        plugin.parameters[key].raw_value = value
        expected[key] = label

    if route in ("left", "right"):
        set_value("channel_mode", 1., "Mono")
        set_value("mono_source", 1. / 3., "Auto L/R")
    if profile != "factory":
        value, text, on_signal = PROFILES.get(profile, PROFILES["quiet_signal"])
        set_value("startup", value, text)
        set_value("startup_on_signal", float(on_signal), "On" if on_signal else "Off")
    if level is not None:
        if "startup_level" not in fresh:
            raise ValueError("This test needs a V1 build with Startup Level.")
        set_value("startup_level", level / (len(LEVELS) - 1), LEVELS[level])
    if auto_level is not None:
        if "auto_level" not in fresh:
            raise ValueError("This test needs a V1 build with Auto Level.")
        set_value("auto_level", auto_level / (len(AUTO_LEVELS) - 1), AUTO_LEVELS[auto_level])
    if profile == "bypass":
        set_value("bypass", 1., "On")
    elif profile == "delay":
        set_value("vad_gate", 0., "Off")
        set_value("mix", 0., "0")
    elif profile != "factory" and profile not in PROFILES:
        raise ValueError("Unknown startup profile.")
    if settings() != expected:
        raise ValueError("The plug-in did not accept the requested controls.")

    # A new instance and reset=False expose the first output samples without
    # host latency removal. The delay and bypass controls test this contract.
    y = plugin.process(x.copy(order="C"), RATE, buffer_size=block, reset=False)
    if (plugin.reported_latency_samples != LATENCY or settings() != expected
            or y.dtype != np.float32 or y.shape != x.shape or not np.isfinite(y).all()):
        raise ValueError("Unexpected latency, settings, sample format or output.")
    return y, initial


def envelope(reference, profile, first):
    if profile == "off":
        return reference.copy()
    mode, _, armed = PROFILES[profile]
    if armed and first is None:
        return np.zeros_like(reference)
    start = (first if armed else 0) + LATENCY + (4800 if mode == 1. else 0)
    ramp = 960 if mode == 1. else 48
    expected = reference.copy()
    expected[:start] = 0.
    window = expected[start:start + ramp]
    t = np.arange(window.size, dtype=np.float32) / np.float32(ramp)
    window *= t * t * (3. - 2. * t)
    return expected


def peak(samples):
    value = float(np.max(np.abs(samples)))
    return None if value == 0. else float(20 * np.log10(value))


def describe(y, first):
    aligned = first + LATENCY
    nz = np.flatnonzero(y)
    return {
        "first_output_sample": int(nz[0]) if nz.size else None,
        "nonzero_before_latency": int(np.count_nonzero(y[:aligned])),
        "peak_before_latency_dbfs": peak(y[:aligned]),
        "peak_first_100_ms_dbfs": peak(y[aligned:aligned + 4800]),
        "peak_after_120_ms_dbfs": peak(y[aligned + 5760:]),
    }


def check_levels(path, report):
    """Measure the optional startup trigger with a synthetic low-level lead-in."""
    results = []
    for level, dbfs in enumerate((-90, -78, -69), start=1):
        # The pre-roll is louder than the preceding choice, but quieter
        # than the selected one. Use both signs and keep the leading edge.
        pre = np.full(PRE_ROLL, 10. ** (dbfs / 20.), dtype=np.float32)
        pre[(np.arange(PRE_ROLL) // 7) % 2 == 1] *= -1
        x = np.concatenate((pre, probe(), np.zeros(LATENCY, dtype=np.float32)))
        item = {"pre_roll_peak_dbfs": dbfs, "level": LEVELS[level], "previous": LEVELS[level - 1],
                "pre_roll_samples": PRE_ROLL, "mono": {}}
        mono = {}
        for route in ROUTES:
            signal = layout(x, route)
            for profile, choice in (("off", level), ("soft_signal", level - 1), ("soft_signal", level),
                                    ("quiet_signal", level - 1), ("quiet_signal", level)):
                y, initial = render(path, signal, route, profile, 257, choice)
                if initial != report["factory_on_signal"]:
                    raise ValueError("Inconsistent factory trigger.")
                report["renders"] += 1
                if y.ndim == 2:
                    if not np.array_equal(y[0], y[1]):
                        raise ValueError(f"Startup Level produced different channels for {route}.")
                    y = y[0]
                slot = profile if choice == level else profile + "_previous"
                if route != "mono":
                    if not np.array_equal(y, mono[slot]):
                        raise ValueError(f"Startup Level did not match mono for {route}.")
                    continue
                mono[slot] = y
                if profile == "off":
                    continue
                armed_at = PRE_ROLL if choice == level else 0
                if not np.array_equal(y, envelope(mono["off"], profile, armed_at)):
                    raise ValueError(f"Incorrect timing for {profile} at {LEVELS[choice]}.")
                item["mono"][slot] = describe(y, PRE_ROLL)
        if not mono["off"][PRE_ROLL + LATENCY + 5760:].any():
            raise ValueError("No sustained output after the low-level pre-roll.")
        if np.array_equal(mono["quiet_signal"], mono["quiet_signal_previous"]):
            raise ValueError("The two trigger positions were indistinguishable.")
        results.append(item)
    return results


def check_auto(path, report):
    """Keep one microphone at full level when an unused input has a low noise floor."""
    results = []
    mic = np.pad(probe(), (0, LATENCY))
    delayed = np.roll(mic, LATENCY)

    def run(x, route, profile, choice):
        y, initial = render(path, x, route, profile, 257, auto_level=choice)
        if initial != report["factory_on_signal"]:
            raise ValueError("Inconsistent factory trigger.")
        report["renders"] += 1
        if route == "mono":
            return y
        if not np.array_equal(y[0], y[1]):
            raise ValueError("Expected identical outputs in Auto L/R.")
        return y[0]

    for choice, dbfs in enumerate((-90, -78, -65), start=1):
        spare = np.full_like(mic, 10. ** (dbfs / 20.))
        spare[(np.arange(mic.size) // 7) % 2 == 1] *= -1
        spare[-LATENCY:] = 0.
        average = np.roll(.5 * mic + .5 * spare, LATENCY)
        reference = run(mic, "mono", "soft", choice)
        if not np.any(reference):
            raise ValueError("No microphone output.")
        reflected = []
        for route in ("left", "right"):
            live = layout(mic, route)
            live[1 if route == "left" else 0] = spare
            if not np.array_equal(run(live, route, "delay", choice - 1), average):
                raise ValueError("Expected an average when both inputs are above Auto Level.")
            if not np.array_equal(run(live, route, "delay", choice), delayed):
                raise ValueError("Auto Level did not retain the single input at full level.")
            if not np.array_equal(run(live, route, "soft", choice), reference):
                raise ValueError("The unused input changed the processed microphone signal.")
            # Start with only the spare input active, then introduce the mic
            # to begin the gain ramp. Reflect the complete channel history.
            live[0 if route == "left" else 1, :2017] = 0.
            reflected.append(run(live, route, "soft", choice - 1))
        if not np.array_equal(*reflected):
            raise ValueError("Swapping inputs changed the Auto L/R transition.")
        results.append({"unused_peak_dbfs": dbfs, "level": AUTO_LEVELS[choice],
                        "previous": AUTO_LEVELS[choice - 1], "direction_match": True,
                        "matches_mono": True, "samples": len(reference)})
    return results


def first_over(samples, threshold):
    hits = np.abs(samples) > np.float32(threshold)
    return int(np.argmax(hits)) if hits.any() else None


def event_position(audio, ms):
    if audio is None:
        raise ValueError("--event-ms requires --input.")
    if not np.isfinite(ms) or ms < 0 or ms >= len(audio) * 1000 / RATE:
        raise ValueError("--event-ms must be inside the input recording.")
    pos = round(ms * RATE / 1000)
    if pos >= len(audio):
        raise ValueError("--event-ms rounds past the last sample.")
    return pos


def check_event(path, report, audio, pos):
    """Measure the marked sound with the original leading samples intact."""
    observed = min(SPAN, len(audio) - pos)
    data = audio[:pos + observed]
    if np.max(np.abs(data)) > 1.:
        raise ValueError("The recorded lead-in and event must stay at or below full scale.")
    x = np.pad(data, (0, LATENCY + SPAN - observed))
    event = {
        "input_sample": pos, "recorded_samples_after_marker": observed,
        "input_peak_before_marker_dbfs": peak(x[:pos]) if pos else None, "profiles": {},
    }
    # Check uncompensated timing again on the recording, which may have
    # a low noise floor long before the marked microphone opening.
    def run(profile, level=None):
        y, initial = render(path, x, "mono", profile, 257, level)
        if initial != report["factory_on_signal"]:
            raise ValueError("Inconsistent factory settings.")
        report["renders"] += 1
        return y

    delayed = run("delay")
    if delayed[:LATENCY].any() or not np.array_equal(delayed[LATENCY:], x[:-LATENCY]):
        raise ValueError("Unexpected delay on the recorded input.")
    if not np.array_equal(run("bypass"), x):
        raise ValueError("Explicit Bypass changed the recorded input.")
    reference = run("off")
    aligned = pos + LATENCY
    thresholds = (0., 10. ** (-84 / 20), 10. ** (-72 / 20), 10. ** (-66 / 20))
    triggers = [first_over(data, t) for t in thresholds]
    factory = "soft_signal" if report["factory_on_signal"] == "On" else "soft"

    def measure(label, y, profile, trigger):
        if not np.array_equal(y, envelope(reference, profile, trigger)):
            raise ValueError(f"Recorded startup mismatch for {label}.")
        early = y[aligned:aligned + 4800]
        power = float(np.mean(np.square(early, dtype=np.float64)))
        event["profiles"][label] = {
            "trigger_sample": trigger,
            "peak_first_delay_dbfs": peak(y[:LATENCY]),
            "peak_event_to_delay_dbfs": peak(y[pos:aligned]),
            "first_above_minus84_from_event": first_over(y[pos:], thresholds[1]),
            "peak_first_100_ms_dbfs": peak(early),
            "rms_first_100_ms_dbfs": float(10 * np.log10(power)) if power else None,
        }

    # Read the unmodified factory state separately from explicit controls.
    measure("factory", run("factory"), factory, triggers[0] if factory == "soft_signal" else 0)
    measure("off", reference, "off", None)
    for mode in ("soft", "quiet"):
        measure(mode, run(mode), mode, 0)
        profile = mode + "_signal"
        for i, level in enumerate(LEVELS):
            measure(f"{profile} / {level}", run(profile, i), profile, triggers[i])
    return event


def analyze(path, source=None, *, levels=False, auto=False, event_ms=None):
    audio = recording(source) if source is not None else None
    pos = event_position(audio, event_ms) if event_ms is not None else None
    clip, removed = input_clip(source, audio=audio)
    identity = host.file_identity(path)
    report = {
        "schema": 1, "module_sha256": identity, "sample_rate": RATE,
        "latency_samples": LATENCY, "source": "probe" if source is None else "file",
        "leading_zeros_removed": removed, "clip_samples": len(clip),
        "pedalboard": host.pedalboard.__version__, "trials": [], "renders": 0,
    }
    for first, block in ((0, 127), (PRE_ROLL, 257)):
        x = np.pad(clip, (first, LATENCY))
        trial = {"input_sample": first, "block": block, "mono": {}, "routes": []}
        mono = {}
        for route in ROUTES:
            signal = layout(x, route)
            for profile in ("delay", "bypass", *PROFILES):
                y, initial = render(path, signal, route, profile, block)
                if report.setdefault("factory_on_signal", initial) != initial:
                    raise ValueError("Inconsistent factory settings.")
                report["renders"] += 1
                if profile == "bypass":
                    if not np.array_equal(y, signal):
                        raise ValueError("Explicit Bypass changed the unprocessed input.")
                    continue
                if y.ndim == 2:
                    if not np.array_equal(y[0], y[1]):
                        raise ValueError(f"Different outputs for {route} and {profile}.")
                    y = y[0]
                if profile == "delay":
                    if not np.array_equal(y[LATENCY:], x[:-LATENCY]) or y[:LATENCY].any():
                        raise ValueError("The dry control did not retain the exact reported delay.")
                elif route == "mono":
                    if profile != "off":
                        expected = envelope(mono["off"], profile, first)
                        if not np.array_equal(y, expected):
                            raise ValueError(f"Startup mismatch for {profile} with {first} leading zeros.")
                    mono[profile] = y
                    trial["mono"][profile] = describe(y, first)
                elif not np.array_equal(y, mono[profile]):
                    raise ValueError(f"{route} did not match the mono reference for {profile}.")
            trial["routes"].append(route)
        if source is None and not mono["off"][first + LATENCY + 5760:].any():
            raise ValueError("Built-in probe produced no sustained output.")
        report["trials"].append(trial)
    if levels:
        report["level_checks"] = check_levels(path, report)
    if auto:
        report["auto_checks"] = check_auto(path, report)
    if pos is not None:
        report["event"] = check_event(path, report, audio, pos)
    if host.file_identity(path) != identity:
        raise ValueError("The plug-in changed during the test.")
    return report


def table(report):
    def fmt(v):
        return "silent" if v is None else f"{v:.2f}"

    rows = ["Start (samples)   Profile         Before latency   First 100 ms   After 120 ms   (peak dBFS)"]
    for trial in report["trials"]:
        for name, info in trial["mono"].items():
            pre = fmt(info["peak_before_latency_dbfs"])
            early = fmt(info["peak_first_100_ms_dbfs"])
            late = fmt(info["peak_after_120_ms_dbfs"])
            rows.append(f'{trial["input_sample"]:>15}   {name:<13}   {pre:>14}   {early:>12}   {late:>12}')
    for item in report.get("level_checks", ()):
        before = item["mono"]["quiet_signal_previous"]["peak_first_100_ms_dbfs"]
        after = item["mono"]["quiet_signal"]["peak_first_100_ms_dbfs"]
        rows.append(f'Lead-in {item["pre_roll_peak_dbfs"]} dBFS, Quiet first 100 ms (peak dBFS) '
                    f'{item["previous"]} {fmt(before)}, {item["level"]} {fmt(after)}')
    for item in report.get("auto_checks", ()):
        rows.append(f'Auto L/R at {item["level"]}, unused input {item["unused_peak_dbfs"]} dBFS. '
                    'Matched mono on both sides, including a separate check of mirrored transitions.')
    if "event" in report:
        event = report["event"]
        rows.append(f'Original recording, marker at sample {event["input_sample"]}. '
                    f'{event["recorded_samples_after_marker"]} recorded samples from the marker, '
                    f'padded to {SPAN} if needed.')
        lead = fmt(event["input_peak_before_marker_dbfs"]) if event["input_sample"] else "no lead-in"
        rows.append(f"Peak before marker (dBFS) {lead}")
        rows.append("Trigger in samples from file start. Levels in dBFS, windows in ms. Earlier sounds can overlap.")
        rows.append("Last column shows ms from marker to first output above -84 dBFS. A dash means no crossing.")
        rows.append("Profile                 Trigger    Start 0-30    Event 0-30    Event 30-130    RMS 30-130    >-84 ms")
        for label, entry in event["profiles"].items():
            trigger = entry["trigger_sample"]
            at = str(trigger) if trigger is not None else ("off" if label == "off" else "waiting")
            values = [fmt(entry[key]) for key in ("peak_first_delay_dbfs", "peak_event_to_delay_dbfs",
                                                  "peak_first_100_ms_dbfs", "rms_first_100_ms_dbfs")]
            first = entry["first_above_minus84_from_event"]
            ms = "-" if first is None else f"{first * 1000 / RATE:.2f}"
            rows.append(f"{label:<23} {at:>7} {values[0]:>13} {values[1]:>13} "
                        f"{values[2]:>15} {values[3]:>13} {ms:>9}")
    rows.append(f'{report["renders"]} renders. Startup, one-sided routing, delay and Bypass checked.')
    rows.append("Offline only. Direct monitoring and other host paths are outside this check.")
    return "\n".join(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--livetrack", required=True, type=Path)
    parser.add_argument("--input", type=Path, help="Optional mono WAV at 48 kHz.")
    parser.add_argument("--event-ms", type=float,
                        help="Also keep the original lead-in to this time in --input, in milliseconds.")
    parser.add_argument("--out", required=True, type=Path, help="New JSON file for measurements.")
    parser.add_argument("--check-levels", action="store_true",
                        help="Run additional synthetic checks of the Startup Level choices.")
    parser.add_argument("--check-auto", action="store_true",
                        help="Check Auto L/R sensitivity with synthetic noise on the unused input.")
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("Choose a new JSON file.")
    try:
        report = analyze(args.livetrack, args.input, levels=args.check_levels, auto=args.check_auto,
                         event_ms=args.event_ms)
        text = json.dumps(report, ensure_ascii=False, allow_nan=False, indent=2)
        args.out.parent.mkdir(exist_ok=True, parents=True)
        with args.out.open("x", encoding="utf8") as f:
            f.write(text + "\n")
    except (OSError, RuntimeError, ValueError) as exc:
        parser.error(str(exc))
    print(table(report))


if __name__ == "__main__":
    main()
