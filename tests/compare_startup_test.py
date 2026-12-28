# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests of the cold-start checker without opening an audio device."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import compare_startup as start


class Parameter:
    def __init__(self, text, options=None):
        self.initial = text
        self.options = options
        self.raw_value = None

    @property
    def string_value(self):
        if self.raw_value is None:
            return self.initial
        return self.options[round(self.raw_value * (len(self.options) - 1))]


class Component:
    reported_latency_samples = 1440

    def __init__(self, *, signal="Off", fault="", level=None, auto=None):
        self.fault = fault
        defaults = dict(start.DEFAULTS, channel_mode="Stereo", mono_source="Average",
                        startup="Soft (1 ms)", startup_on_signal=signal)
        options = {
            "channel_mode": ["Stereo", "Mono"],
            "mono_source": ["Average", "Auto L/R", "Left only", "Right only"],
            "startup": ["Off", "Soft (1 ms)", "Quiet (120 ms)"],
            "startup_on_signal": ["Off", "On"], "vad_gate": ["Off", "On"],
            "mix": ["0", "100"], "bypass": ["Off", "On"],
        }
        self.parameters = {k: Parameter(v, options.get(k)) for k, v in defaults.items()}
        if level is not None:
            self.parameters["startup_level"] = Parameter(level, ("Any", "-84 dB", "-72 dB", "-66 dB"))
        if auto is not None:
            self.parameters["auto_level"] = Parameter(auto, start.AUTO_LEVELS)
        if fault == "missing":
            self.parameters.pop("startup_on_signal")

    def process(self, x, rate, *, buffer_size, reset):
        if reset or buffer_size not in (127, 257) or rate != 48000:
            raise AssertionError("The checker needs a fresh, uncompensated stream.")
        p = {k: v.string_value for k, v in self.parameters.items()}
        if self.fault == "latency":
            self.reported_latency_samples = 0
        if self.fault == "invalid":
            return np.full_like(x, np.nan)
        if self.fault == "format":
            return x.astype("float64")
        if self.fault == "automated":
            self.parameters["mix"].raw_value = 0.
        if p["bypass"] == "On":
            return x * .25 if self.fault == "bypass" else x
        if p["channel_mode"] == "Mono":
            if x.ndim != 2 or p["mono_source"] != "Auto L/R":
                raise AssertionError("Missing Auto L/R state.")
            # Every auto test has continuous activity on at least one side.
            # Two active inputs fold to average in these synthetic controls.
            if "auto_level" in p and np.all(np.max(abs(x), axis=1) > 0):
                db = -100 if self.fault == "stuck" else float(p["auto_level"].split()[0])
                active = np.max(abs(x), axis=1) > 10. ** (db / 20.)
                if self.fault == "average":
                    active[:] = True
                if self.fault == "swapped" and x[0, 0] and not x[1, 0]:
                    x[0, 2000] = .5
                x = np.stack([x[active].mean(axis=0)] * 2)
            else:
                x = np.stack([x.sum(axis=0)] * 2)
        if p["mix"] == "0":
            if p["vad_gate"] != "Off":
                raise AssertionError("Gate must be disabled in the dry control.")
            return x if self.fault == "compensated" else np.roll(x, 1440, axis=-1)
        # Let a little fully processed sound lead the stated delay, as can
        # happen at the output of a windowed analysis/synthesis stage.
        y = np.roll(x, 960, axis=-1) * np.float32(.12)
        if self.fault == "silent":
            return np.zeros_like(y)
        if p["startup"] != "Off":
            quiet = p["startup"] == "Quiet (120 ms)"
            n = 6240 if quiet else 1440
            length = 960 if quiet else 48
            if p["startup_on_signal"] == "On" and self.fault != "early":
                choice = "Any" if self.fault == "ignore_level" else p.get("startup_level", "Any")
                peak = {"Any": 0., "-84 dB": .00006309573445,
                        "-72 dB": .00025118864315, "-66 dB": .00050118723363}[choice]
                hit = np.flatnonzero(np.abs(x.reshape(-1, x.shape[-1])[0]) > np.float32(peak))
                n += int(hit[0]) if len(hit) else x.shape[-1]
            y[..., :n] = 0
            ramp = np.arange(y[..., n:n+length].shape[-1], dtype="f4") / np.float32(length)
            y[..., n:n+length] *= (ramp*ramp) * (3 - 2*ramp)
            if self.fault == "default_only" and self.parameters["startup"].raw_value is None:
                y[..., 0] = .25
            if self.fault == "leak":
                y[..., n-1] = 1.e-8
            if self.fault == "after":
                y[..., n+length] = 1.
        if x.ndim == 2 and self.fault == "half":
            y *= .5
        if x.ndim == 2 and self.fault == "right":
            y[1] = 0
        return y


class StartupTests(unittest.TestCase):
    module = Path("private-source/never-recorded.vst3")

    def analyze(self, check_levels=False, check_auto=False, **kwargs):
        with mock.patch.object(start.host.pedalboard, "load_plugin", side_effect=lambda _: Component(**kwargs)) as load:
            result = start.analyze(self.module, levels=check_levels, auto=check_auto)
            self.assertEqual(load.call_count, result["renders"])
            return result

    def test_optional_levels_and_previous_threshold(self):
        report = self.analyze(check_levels=True, level="Any")
        self.assertEqual(report["renders"], 116)
        self.assertEqual([r["level"] for r in report["level_checks"]], ["-84 dB", "-72 dB", "-66 dB"])
        for row in report["level_checks"]:
            mono = row["mono"]
            self.assertIsNone(mono["quiet_signal"]["peak_first_100_ms_dbfs"])
            self.assertIsNotNone(mono["quiet_signal_previous"]["peak_first_100_ms_dbfs"])
            self.assertEqual(mono["soft_signal"]["nonzero_before_latency"], 0)
        self.assertIn("Lead-in -90 dBFS", start.table(report))
        self.assertNotIn("level_checks", self.analyze(level="Any"))

    def test_unused_input_sensitivity(self):
        report = self.analyze(check_levels=True, check_auto=True, level="Any", auto="-100 dB")
        self.assertEqual(report["renders"], 143)
        self.assertEqual([x["unused_peak_dbfs"] for x in report["auto_checks"]], [-90, -78, -65])
        self.assertIn("Auto L/R at -84 dB", start.table(report))
        self.assertNotIn("auto_checks", self.analyze(level="Any", auto="-100 dB"))

    def test_incompatible_auto_configuration(self):
        with self.assertRaisesRegex(ValueError, "Auto Level"):
            self.analyze(check_auto=True, level="Any")
        for options in (dict(auto="-100 dB"), dict(level="Any", auto="-84 dB")):
            with self.assertRaisesRegex(ValueError, "Expected V1"):
                self.analyze(**options)

    def test_unused_input_and_reflection_errors(self):
        for fault, message in (("stuck", "full level"), ("average", "full level"), ("swapped", "Swapping")):
            with self.subTest(fault=fault), self.assertRaisesRegex(ValueError, message):
                self.analyze(check_auto=True, level="Any", auto="-100 dB", fault=fault)

    def test_old_build_cannot_silently_skip_levels(self):
        with self.assertRaisesRegex(ValueError, "with Startup Level"):
            self.analyze(check_levels=True)

    def test_detect_wrong_level_selection_and_early_output(self):
        with self.assertRaisesRegex(ValueError, "Incorrect timing"):
            self.analyze(check_levels=True, level="Any", fault="ignore_level")
        with self.assertRaisesRegex(ValueError, "Expected V1"):
            self.analyze(check_levels=True, level="-84 dB")

    def test_both_factory_states_and_exact_silence(self):
        for signal in ("On", "Off"):
            result = self.analyze(signal=signal)
            self.assertEqual(result["factory_on_signal"], signal)
            self.assertEqual(result["renders"], 56)
            immediate, after = result["trials"]
            self.assertEqual(immediate["input_sample"], 0)
            self.assertEqual(after["input_sample"], 14777)
            for trial in result["trials"]:
                self.assertEqual(trial["routes"], ["mono", "left", "right", "stereo"])
                m = trial["mono"]
                self.assertGreater(m["off"]["nonzero_before_latency"], 0)
                self.assertIsNone(m["quiet_signal"]["peak_first_100_ms_dbfs"])
                self.assertEqual(m["soft_signal"]["nonzero_before_latency"], 0)
                self.assertIsNotNone(m["soft_signal"]["peak_after_120_ms_dbfs"])
            self.assertEqual(immediate["mono"]["quiet"]["nonzero_before_latency"], 0)
            self.assertEqual(after["mono"]["quiet"], after["mono"]["off"])
            self.assertIn("silent", start.table(result))
            self.assertNotIn("private-source", json.dumps(result, allow_nan=False))

    def test_faults_are_not_reported_as_success(self):
        for kind in ("leak", "early", "after", "right", "half", "compensated", "bypass", "invalid",
                     "latency", "format", "missing", "automated", "silent"):
            with self.subTest(kind=kind), self.assertRaises(ValueError):
                self.analyze(fault=kind)

    def test_zeros_removed_only_for_constructing_the_two_cases(self):
        x = np.zeros(50001, "f")
        x[8001:8005] = [1.e-7, .2, .3, -.1]
        with mock.patch.object(start.host.sf, "read", return_value=(x, 48000)):
            chunk, n = start.input_clip(Path("private-microphone.wav"))
        np.testing.assert_array_equal(chunk, x[8001:32001])
        self.assertEqual(n, 8001)
        with mock.patch.object(start.host.sf, "read", return_value=(x[:8005], 48000)):
            chunk, n = start.input_clip(self.module)
        self.assertEqual(len(chunk), 24000)
        self.assertFalse(chunk[4:].any())

    def test_input_checks(self):
        for clip, rate in ((np.zeros(0), 48000), (np.zeros(30), 48000), (np.ones((40, 2)), 48000),
                           (np.ones(20), 44100), (np.array([np.nan]), 48000), (np.array([2.]), 48000)):
            with mock.patch.object(start.host.sf, "read", return_value=(clip, rate)), self.assertRaises(ValueError):
                start.input_clip(self.module)

    def marked(self, x, event_ms, **kwargs):
        audio = Path("private/mic.wav")
        with mock.patch.object(start.host.sf, "read", return_value=(x, 48000)) as read, \
                mock.patch.object(start.host.pedalboard, "load_plugin",
                                  side_effect=lambda _: Component(level="Any", **kwargs)) as load:
            result = start.analyze(self.module, audio, event_ms=event_ms)
        read.assert_called_once()
        self.assertEqual(load.call_count, result["renders"])
        self.assertEqual(result["renders"], 70)
        self.assertNotIn("mic.wav", json.dumps(result, allow_nan=False))
        return result

    def test_event_keeps_the_recorded_prefix_and_the_real_factory(self):
        mark = 16800
        x = np.zeros(mark + 24000, dtype="f4")
        x[480:mark] = -10. ** (-90. / 20.)
        x[mark:] = .25
        report = self.marked(x, 350.)
        self.assertEqual(report["leading_zeros_removed"], 480)
        event = report["event"]
        self.assertEqual(event["input_sample"], mark)
        self.assertEqual(event["recorded_samples_after_marker"], 24000)
        self.assertAlmostEqual(event["input_peak_before_marker_dbfs"], -90., places=4)
        rows = event["profiles"]
        self.assertEqual(len(rows), 12)
        self.assertEqual(rows["factory"], rows["soft"])
        self.assertEqual(rows["quiet_signal / Any"]["trigger_sample"], 480)
        self.assertIsNotNone(rows["quiet_signal / Any"]["peak_first_100_ms_dbfs"])
        guarded = rows["quiet_signal / -84 dB"]
        self.assertEqual(guarded["trigger_sample"], mark)
        self.assertIsNone(guarded["peak_event_to_delay_dbfs"])
        self.assertIsNone(guarded["peak_first_100_ms_dbfs"])
        self.assertIsNone(guarded["rms_first_100_ms_dbfs"])
        self.assertEqual(rows["factory"]["first_above_minus84_from_event"], 960)
        self.assertIsNotNone(rows["factory"]["peak_event_to_delay_dbfs"])
        self.assertIsNone(rows["factory"]["peak_first_delay_dbfs"])
        self.assertIn("factory", start.table(report))
        self.assertIn("quiet_signal / -84 dB", start.table(report))
        self.assertIn("Peak before marker (dBFS) -90.00", start.table(report))
        self.assertIn("20.00", next(line for line in start.table(report).splitlines() if line.startswith("factory")))
        self.assertNotIn("event", self.analyze())

    def test_event_strict_threshold_and_no_hit(self):
        limit = np.float32(.00006309573445)
        x = np.zeros(24000, dtype="f4")
        x[4] = -limit
        x[12] = np.nextafter(limit, np.float32(1.))
        rows = self.marked(x, 0., signal="On")["event"]["profiles"]
        self.assertEqual(rows["factory"], rows["soft_signal / Any"])
        self.assertEqual(rows["factory"]["trigger_sample"], 4)
        self.assertEqual(rows["soft_signal / -84 dB"]["trigger_sample"], 12)
        self.assertIsNone(rows["soft_signal / -72 dB"]["trigger_sample"])
        self.assertIsNone(rows["soft_signal / -72 dB"]["peak_first_100_ms_dbfs"])
        self.assertIsNone(rows["soft_signal / -72 dB"]["first_above_minus84_from_event"])
        self.assertIsNone(self.marked(x, 0.)["event"]["input_peak_before_marker_dbfs"])

    def test_event_at_end_and_incomplete_fade(self):
        x = np.full(24108, 1.e-7, dtype="f4")
        x[-1] = .5
        event = self.marked(x, 500.)["event"]
        self.assertEqual(event["recorded_samples_after_marker"], 108)
        self.assertEqual(event["profiles"]["quiet_signal / -84 dB"]["trigger_sample"], 24107)
        x = np.full(24000, 1.e-7, dtype="f4")
        x[-14:] = .75
        self.marked(x, 0.)

    def test_event_invalid_marker_and_factory_fault(self):
        x = np.full(24000, .5, dtype="f4")
        for marker in (-1., 500., float("nan"), float("inf"), 1.e300):
            with self.subTest(marker=marker), self.assertRaisesRegex(ValueError, "event-ms"):
                self.marked(x, marker)
        with self.assertRaisesRegex(ValueError, "input"):
            start.analyze(self.module, event_ms=0.)
        with self.assertRaisesRegex(ValueError, "factory"):
            self.marked(x, 0., fault="default_only")

    def test_exact_mute_first_sample_and_unmodified_return(self):
        ref = np.ones(30000, dtype=np.float32)
        for kind, end, count in (("soft_signal", 16217, 48), ("quiet_signal", 21017, 960)):
            y = start.envelope(ref, kind, 14777)
            self.assertFalse(y[:end+1].any())
            self.assertGreater(y[end+1], 0.)
            self.assertLess(y[end+count-1], 1.)
            self.assertEqual(y[end+count//2], .5)
            np.testing.assert_array_equal(y[end+count:], ref[end+count:])
        np.testing.assert_array_equal(ref, np.ones_like(ref))

    def test_inconsistent_default_and_changed_binary(self):
        counter = iter(["Off", "On"])
        with mock.patch.object(start.host.pedalboard, "load_plugin", side_effect=lambda _: Component(signal=next(counter))):
            with self.assertRaisesRegex(ValueError, "Inconsistent"):
                start.analyze(self.module)
        with mock.patch.object(start.host, "file_identity", side_effect=["a", "b"]):
            with self.assertRaisesRegex(ValueError, "changed during"):
                self.analyze()

    def test_existing_output_kept(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder) / "prior.json"
            out.write_bytes(b"keep")
            with mock.patch.object(sys, "argv", ["compare_startup.py", "--livetrack", "vst", "--out", str(out)]), \
                    mock.patch("sys.stderr"), mock.patch.object(start, "analyze") as run:
                with self.assertRaises(SystemExit):
                    start.main()
                run.assert_not_called()
            self.assertEqual(out.read_bytes(), b"keep")


if __name__ == "__main__":
    unittest.main()
