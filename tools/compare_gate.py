# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare voice onsets and the effect of a device sound at several delays after speech.

Supply separate mono 48 kHz speech and keyboard or mouse recordings. No playback.
The output contains measurements and plug-in settings, with no input paths or audio.
"""
import argparse
import json
from pathlib import Path

import numpy as np

import compare_voice as voice
from compare_vst3 import HOP, RATE, frames, level

host = voice.host
END = 130 * HOP
EVENT = 12 * HOP
WINDOW = EVENT + 4 * HOP
DELAYS = (0, 80, 180, 300, 600, 1000)
EFFECT_FLOOR = -160.
DEFAULTS = {
    "vad_gate": "On", "vad_threshold": "60", "vad_grace_period_ms": "200",
    "retroactive_vad_grace_period_ms": "0", "gate_floor_db": "-20.0",
    "gate_attack_ms": "3.0", "gate_release_ms": "20", "mix": "100",
    "attenuation_limit": "MAX", "model": "LiveTrack RNNoise", "bypass": "Off",
}


def is_factory_default(settings):
    """Match the complete factory state for each supported V1 control set."""
    routed = dict(DEFAULTS, channel_mode="Stereo", mono_source="Average", startup="Soft (1 ms)")
    armed = dict(routed, startup_on_signal="Off")
    triggered = dict(armed, startup_level="Any")
    return settings in (DEFAULTS, routed, armed, triggered, dict(triggered, auto_level="-100 dB"))


def prepare(speech, noise, peak_dbfs=None):
    """Crop once, using only inputs. Keep the native device level unless specified."""
    for x in (speech, noise):
        if x.ndim != 1 or len(x) < RATE or not np.isfinite(x).all() or np.max(abs(x)) >= 1:
            raise ValueError("Leave peak headroom on both finite mono inputs of at least one second.")
    rms_db = level(frames(speech), axis=1)
    active = (rms_db > np.percentile(rms_db, 96) - 19) & (rms_db > -100)
    if not active.any() or level(speech) < -90:
        raise ValueError("No speech above the measurement floor.")
    cut = (int(np.flatnonzero(active)[-1]) + 1) * HOP
    if cut < END:
        raise ValueError("Provide at least 1.3 seconds before the final active speech frame.")
    tail = np.zeros(END + 120 * HOP)
    tail[:END] = speech[cut - END:cut]
    fade = .5 - .5 * np.cos(np.linspace(0., np.pi, HOP))
    tail[:HOP] *= fade
    tail[END - HOP:END] *= fade[::-1]
    # Keep 20 ms before the loudest 10 ms frame. The delay refers to clip start.
    peak = int(np.argmax(level(frames(noise), axis=1))) * HOP
    event = np.pad(noise, (2 * HOP, EVENT))[peak:peak + EVENT].copy()
    event[:HOP] *= fade
    event[-HOP:] *= fade[::-1]
    initial = float(level(frames(event), axis=1).max())
    if initial < -100:
        raise ValueError("No usable event in full 10 ms frames of the device recording.")
    if peak_dbfs is not None:
        if not -80 <= peak_dbfs <= 0:
            raise ValueError("Use a finite device peak between -80 and 0 dBFS.")
        event *= 10. ** ((peak_dbfs - initial) / 20.)
        if np.max(abs(event)) >= 1:
            raise ValueError("Lower the device level to avoid clipping after calibration.")
    return active, tail, event, {
        "speech_end_sample": cut, "device_peak_frame_sample": peak,
        "original_peak_10ms_dbfs": initial,
        "event_peak_10ms_dbfs": float(level(frames(event), axis=1).max()),
    }


def onsets(speech, output, active):
    """Test unmodified speech independently from the constructed ending."""
    ids = np.flatnonzero(active)
    starts = ids[np.r_[True, np.diff(ids) > 20]]
    chosen = np.zeros_like(active)
    for begin in starts:
        chosen[begin:begin + 6] = True
    x, y = [frames(s)[chosen & active] for s in (speech, output)]
    gain = (x * y).sum(axis=1) / np.maximum((x * x).sum(axis=1), 1e-16)
    return {
        "onsets": len(starts), "active_frames_10ms": len(x),
        "below_6db_pct": 100. * float((gain < voice.THRESHOLD).mean()),
        "snr_db": float(level(x) - level(y - x)),
    }


def effect(event, mixed, baseline):
    """An output change includes any nonlinear response to adding the event."""
    raw = np.pad(event, (0, WINDOW - EVENT))
    delta = mixed - baseline

    def peak5(x):
        return level(x.reshape(-1, HOP // 2), axis=1).max()

    # A hard gate can give identical arrays. Avoid claiming hundreds of dB of
    # attenuation from a numerical log floor. Each level is censored separately.
    rms = float(level(delta))
    peak = float(peak5(delta))
    return {
        "delta_rms_dbfs": rms if rms > EFFECT_FLOOR else None,
        "delta_gain_db": float(rms - level(raw)) if rms > EFFECT_FLOOR else None,
        "delta_peak_5ms_dbfs": peak if peak > EFFECT_FLOOR else None,
        "delta_peak_gain_db": float(peak - peak5(raw)) if peak > EFFECT_FLOOR else None,
    }


def backgrounds(tail, seed):
    yield "silence", tail
    rng = np.random.default_rng(seed)
    sos = host.signal.butter(2, 5800, fs=RATE, output="sos")
    bed = host.signal.sosfilt(sos, rng.standard_normal(len(tail)))
    yield "room", tail + bed * 10. ** ((-62. - level(bed)) / 20.)


def measure(run, speech, active, tail, event, seed):
    result = {"voice": onsets(speech, run(speech), active)}
    for scene, bed in backgrounds(tail, seed):
        baseline = run(bed)
        values = {}
        for delay in DELAYS:
            start = END + delay * RATE // 1000
            x = bed.copy()
            x[start:start + EVENT] += event
            out = run(x)
            before = start - 5 * HOP
            if np.max(abs(out[:before] - baseline[:before])) > 1e-6:
                raise ValueError("Rendering changed well before the event. Check reset and lookahead.")
            section = slice(start, start + WINDOW)
            values[str(delay)] = effect(event, out[section], baseline[section])
        result[scene] = values
    return result


def analyze(files, speech, noise, *, peak_dbfs=None, seed=784242):
    active, tail, event, info = prepare(speech, noise, peak_dbfs)
    hashes = {k: host.file_identity(p) for k, p in files.items()}
    known = [x for x in hashes.values() if x is not None]
    if len({p.resolve() for p in files.values()}) < len(files) or len(known) != len(set(known)):
        raise ValueError("Choose distinct plug-in files.")
    report = {
        "schema": 1, "sample_rate": RATE, "block": host.BLOCK, "sha256": hashes,
        "inputs": info, "window_ms": 160, "event_ms": 120, "delays_ms": DELAYS,
        "ambient_dbfs": -62, "seed": seed, "delta_floor_dbfs": EFFECT_FLOOR,
        "versions": {"pedalboard": host.pedalboard.__version__, "numpy": np.__version__,
                     "soundfile": host.sf.__version__, "scipy": host.scipy.__version__},
        "trials": {},
    }

    def trial(key, product, match=None):
        saved = {}

        def run(x):
            if np.max(abs(x)) >= 1.:
                raise ValueError("Reduce the input levels to leave peak headroom.")
            y, state = host.render(files[product], x, match=match)
            if not saved:
                saved.update(state)
                if product == "werman":
                    controls = state["settings"]
                    if ("model" in controls or "vad_threshold" not in controls
                            or "mix" not in controls or "vad_grace_period_10ms_per_unit" not in controls
                            or controls.get("bypass") != "Off"):
                        raise ValueError("Expected the werman VST3 at startup.")
                elif match is None and not is_factory_default(state["settings"]):
                    raise ValueError("Use the LiveTrack V1 factory defaults at MAX and 100%.")
                if match and any(state[k] != v for k, v in match.items()):
                    raise ValueError("Could not reproduce the matched controls.")
            if saved != state:
                raise ValueError("The plug-in settings or latency changed.")
            return y

        values = measure(run, speech, active, tail, event, seed)
        report["trials"][key] = {"product": product, **saved, **values}
        return {k: saved[k] for k in ("settings", "raw_values")}

    base = trial("v1_100", "livetrack")
    higher = {
        "settings": dict(base["settings"], vad_threshold="82"),
        "raw_values": dict(base["raw_values"], vad_threshold=float(np.float32(.82))),
    }
    for product, prefix in (("livetrack", "v1"), ("candidate", "candidate")):
        if product in files:
            if product != "livetrack":
                trial(prefix + "_100", product, base)
            trial(prefix + "_97", product, voice.mix_97(base))
            trial(prefix + "_threshold_82", product, higher)
    if "werman" in files:
        trial("werman", "werman")
    if hashes != {k: host.file_identity(p) for k, p in files.items()}:
        raise ValueError("A plug-in changed during processing.")
    return report


def table(report):
    rows = ["trial                   onset loss %    quiet room (dB by delay in ms)",
            " " * 36 + "".join(f"{ms:8d}" for ms in DELAYS)]
    for key, data in report["trials"].items():
        row = f"{key:24s}{data['voice']['below_6db_pct']:10.2f}  "
        gains = [data["room"][str(ms)]["delta_gain_db"] for ms in DELAYS]
        rows.append(row + "".join(f"{v:8.2f}" if v is not None else "   floor" for v in gains))
    rows.append("floor = output change at or below -160 dBFS in this window")
    return "\n".join(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("voice", "noise", "livetrack", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--candidate", type=Path, help="Match another LiveTrack VST3 to V1.")
    parser.add_argument("--werman", type=Path, help="Test the werman VST3 at its own defaults.")
    parser.add_argument("--peak-dbfs", type=float, help="Set the device's loudest 10 ms level (default: unchanged).")
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("Choose a new JSON file. Existing results are kept.")
    files = {k: vars(args)[k] for k in ("livetrack", "werman", "candidate") if vars(args)[k]}
    try:
        report = analyze(files, host.read_mono(args.voice), host.read_mono(args.noise), peak_dbfs=args.peak_dbfs)
        text = json.dumps(report, ensure_ascii=False, indent=2, allow_nan=False)
        args.out.parent.mkdir(parents=True, exist_ok=True)
        with args.out.open("x", encoding="utf8") as stream:
            stream.write(text + "\n")
    except (OSError, ValueError, RuntimeError) as exc:
        parser.error(str(exc))
    print(table(report))


if __name__ == "__main__":
    main()
