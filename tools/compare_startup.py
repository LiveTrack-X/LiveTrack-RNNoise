# SPDX-License-Identifier: GPL-3.0-or-later
"""Check V1 startup and one-sided routing in fresh VST3 instances at 48 kHz.

Run the built-in signal or the first half-second of a mono file. Log numeric
results only. No playback, recording or access to live host settings.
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


def probe():
    # A constant test frequency with a short noise burst. Keep the first
    # sample nonzero and include voiced energy well beyond the longest fade.
    t = np.arange(SPAN) / RATE
    burst = np.random.default_rng(8107).uniform(-.2, .2, SPAN)
    return (.21 * np.cos(2 * np.pi * 187 * t) + .09 * np.sin(2 * np.pi * 731 * t)
            + burst * np.exp(-t * 130)).astype(np.float32)


def input_clip(path):
    if path is None:
        return probe(), 0
    audio, rate = host.sf.read(path, dtype="float32")
    if rate != RATE or audio.ndim != 1 or not np.isfinite(audio).all():
        raise ValueError("Use a finite mono file at 48 kHz.")
    if not np.any(audio):
        raise ValueError("The input is silent.")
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


def render(path, x, route, profile, block):
    plugin = host.pedalboard.load_plugin(str(host.plugin_path(path).resolve()))

    def settings():
        return {k: p.string_value for k, p in plugin.parameters.items()}

    fresh = settings()
    initial = fresh.get("startup_on_signal")
    if initial not in ("On", "Off") or fresh != dict(
            DEFAULTS, channel_mode="Stereo", mono_source="Average",
            startup="Soft (1 ms)", startup_on_signal=initial):
        raise ValueError("Expected V1 with channel selection and On signal, at MAX and 100% Mix.")

    expected = fresh.copy()

    def set_value(key, value, label):
        plugin.parameters[key].raw_value = value
        expected[key] = label

    if route in ("left", "right"):
        set_value("channel_mode", 1., "Mono")
        set_value("mono_source", 1. / 3., "Auto L/R")
    value, text, on_signal = PROFILES.get(profile, PROFILES["quiet_signal"])
    set_value("startup", value, text)
    set_value("startup_on_signal", float(on_signal), "On" if on_signal else "Off")
    if profile == "bypass":
        set_value("bypass", 1., "On")
    elif profile == "delay":
        set_value("vad_gate", 0., "Off")
        set_value("mix", 0., "0")
    elif profile not in PROFILES:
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
    start = (first if armed else 0) + LATENCY + (4800 if mode == 1. else 0)
    ramp = 960 if mode == 1. else 48
    t = np.arange(ramp, dtype=np.float32) / np.float32(ramp)
    expected = reference.copy()
    expected[:start] = 0.
    expected[start:start + ramp] *= t * t * (3. - 2. * t)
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


def analyze(path, source=None):
    clip, removed = input_clip(source)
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
    rows.append(f'{report["renders"]} renders. Startup, one-sided routing, delay and Bypass checked.')
    rows.append("Offline only. Direct monitoring and other host paths are outside this check.")
    return "\n".join(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--livetrack", required=True, type=Path)
    parser.add_argument("--input", type=Path, help="Optional mono WAV at 48 kHz.")
    parser.add_argument("--out", required=True, type=Path, help="New JSON file for measurements.")
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("Choose a new JSON file.")
    try:
        report = analyze(args.livetrack, args.input)
        text = json.dumps(report, ensure_ascii=False, allow_nan=False, indent=2)
        args.out.parent.mkdir(exist_ok=True, parents=True)
        with args.out.open("x", encoding="utf8") as f:
            f.write(text + "\n")
    except (OSError, RuntimeError, ValueError) as exc:
        parser.error(str(exc))
    print(table(report))


if __name__ == "__main__":
    main()
