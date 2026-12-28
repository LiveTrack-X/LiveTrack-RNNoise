# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline timing tests. These tests do not load a VST3 or play sound."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import compare_gate as gate


class GateTests(unittest.TestCase):
    def setUp(self):
        h = gate.HOP
        self.s = np.zeros(203 * h + 25)
        self.s[4*h:70*h] = .12
        self.s[104*h:200*h] = -.06
        self.k = np.zeros(105 * h + 2)
        self.k[50*h:51*h] = .12
        self.files = {"livetrack": Path("V1"), "werman": Path("W"), "candidate": Path("Another")}

    @staticmethod
    def host(file, x, *, match=None):
        state = {"settings": gate.DEFAULTS, "raw_values": {"mix": 1., "vad_threshold": .6}}
        if match:
            state = match
        elif file.name == "W":
            state = {"settings": {"vad_threshold": "0.85", "mix": "1.00", "bypass": "Off",
                                  "vad_grace_period_10ms_per_unit": "20"},
                     "raw_values": {"vad_threshold": .85, "mix": 1.}}
        return .5 * x, {**state, "latency_samples": 1440}

    def test_crop_preserves_original_level_and_len(self):
        s, k = self.s.copy(), self.k.copy()
        active, tail, event, info = gate.prepare(s, k)
        self.assertEqual(int(active.sum()), 162)
        self.assertEqual(info["speech_end_sample"], 200 * gate.HOP)
        self.assertEqual(tail[gate.END - 1], 0.)
        self.assertTrue((tail[gate.END:] == 0).all())
        self.assertTrue((event[2*gate.HOP:3*gate.HOP] == .12).all())
        self.assertEqual(len(event), 12 * gate.HOP)
        np.testing.assert_array_equal(s, self.s)
        np.testing.assert_array_equal(k, self.k)

    def test_first_and_last_device_frames_are_not_truncated(self):
        h = gate.HOP
        for frame in (0, 104):
            self.k[:] = 0
            self.k[frame*h:(frame+1)*h] = .01
            _, _, event, info = gate.prepare(self.s, self.k, -27)
            self.assertAlmostEqual(info["event_peak_10ms_dbfs"], -27.)
            np.testing.assert_allclose(event[2*h:3*h], 10 ** (-27/20))
            self.assertEqual(np.count_nonzero(event), h)

    def test_first_60ms_uses_200ms_pause_and_aligned_projection(self):
        h = gate.HOP
        x = self.s.copy()
        x[89*h:91*h] = .1  # 19 silent frames do not start a new onset.
        active, _, _, _ = gate.prepare(x, self.k)
        changed = x.copy()
        changed[4*h:7*h] *= -1.
        result = gate.onsets(x, changed, active)
        self.assertEqual(result["onsets"], 1)
        self.assertEqual(result["active_frames_10ms"], 6)
        self.assertAlmostEqual(result["below_6db_pct"], 50.)
        x[89*h:90*h] = 0  # 20 silent frames start a new onset.
        active, _, _, _ = gate.prepare(x, self.k)
        self.assertEqual(gate.onsets(x, x, active)["onsets"], 2)

    def test_reject_invalid_audio_and_calibration(self):
        for x, y, level in [
            (self.s[:gate.RATE], self.k, None), (self.s * 0, self.k, None),
            (self.s, self.k * 0, None), (self.s, self.k, float("nan")),
            (self.s * np.nan, self.k, None), (self.s, self.k * 9., None),
            (self.s, self.k, -81), (self.s[:, None], self.k, None),
        ]:
            with self.assertRaises(ValueError):
                gate.prepare(x, y, level)
        spike = np.zeros_like(self.k)
        spike[0] = .01
        with self.assertRaisesRegex(ValueError, "clipping"):
            gate.prepare(self.s, spike, -10)

    def test_delta_cancels_a_shared_tail(self):
        _, _, event, _ = gate.prepare(self.s, self.k)
        before = np.random.default_rng(11).normal(0, .01, gate.WINDOW)
        for g in (.1, -.5, 1.):
            after = before.copy()
            after[:gate.EVENT] += g * event
            metrics = gate.effect(event, after, before)
            for k in ("delta_gain_db", "delta_peak_gain_db"):
                self.assertAlmostEqual(metrics[k], 20*np.log10(abs(g)))
        self.assertTrue(all(v is None for v in gate.effect(event, before, before).values()))
        almost = before + 1.e-9
        self.assertTrue(all(v is None for v in gate.effect(event, almost, before).values()))

    def test_aligned_delays_and_independent_controls(self):
        with mock.patch.object(gate.host, "render", side_effect=self.host):
            report = gate.analyze(self.files, self.s, self.k)
        trials = report["trials"]
        self.assertEqual(len(trials), 7)
        self.assertEqual(trials["werman"]["settings"]["vad_threshold"], "0.85")
        for prefix in ("candidate", "v1"):
            for tag, changes in (("100", {}), ("97", {"mix": "97"}),
                                 ("threshold_82", {"vad_threshold": "82"})):
                row = trials[f"{prefix}_{tag}"]
                self.assertEqual(row["settings"], {**gate.DEFAULTS, **changes})
                for scene in ("silence", "room"):
                    self.assertEqual(set(row[scene]), {"0", "80", "180", "300", "600", "1000"})
                    for effect in row[scene].values():
                        self.assertAlmostEqual(effect["delta_gain_db"], 20 * np.log10(.5))
        self.assertIn("candidate_97", gate.table(report))
        trials["werman"]["room"]["80"]["delta_gain_db"] = None
        self.assertIn("   floor", gate.table(report).splitlines()[-2])
        self.assertNotIn("Another", json.dumps(report, allow_nan=False))

    def test_duplicate_binaries_rejected(self):
        with mock.patch.object(gate.host, "file_identity", return_value="same"):
            with self.assertRaisesRegex(ValueError, "distinct"):
                gate.analyze(self.files, self.s, self.k)

    def test_channel_defaults_and_matched_gate_trials(self):
        routing = dict(channel_mode="Stereo", mono_source="Average", startup="Soft (1 ms)")
        current = dict(gate.DEFAULTS, **routing)
        self.assertTrue(gate.is_factory_default(gate.DEFAULTS))
        self.assertTrue(gate.is_factory_default(current))
        self.assertFalse(gate.is_factory_default(dict(gate.DEFAULTS, startup_on_signal="Off")))
        routing["startup_on_signal"] = "Off"
        current = dict(current, startup_on_signal="Off")
        self.assertTrue(gate.is_factory_default(current))
        self.assertFalse(gate.is_factory_default(dict(current, startup_on_signal="On")))
        self.assertTrue(gate.is_factory_default(dict(current, startup_level="Any")))
        self.assertTrue(gate.is_factory_default(dict(current, startup_level="Any", auto_level="-100 dB")))
        self.assertFalse(gate.is_factory_default(dict(current, startup_level="Any", auto_level="-84 dB")))
        self.assertFalse(gate.is_factory_default(dict(current, auto_level="-100 dB")))
        self.assertFalse(gate.is_factory_default(dict(current, startup_level="-84 dB")))
        self.assertFalse(gate.is_factory_default(dict(current, startup_level="Any", startup_on_signal="On")))
        incomplete = dict(current, startup_level="Any")
        del incomplete["startup_on_signal"]
        self.assertFalse(gate.is_factory_default(incomplete))
        for change in (dict(channel_mode="Mono"), dict(mono_source="Auto L/R"), dict(startup="Off"),
                       dict(startup="Quiet (120 ms)"), dict(mix="97"), dict(unknown="1")):
            self.assertFalse(gate.is_factory_default(dict(current, **change)))
        for key in routing:
            omitted = {k: v for k, v in current.items() if k != key}
            self.assertEqual(gate.is_factory_default(omitted), key == "startup_on_signal")

        def render(file, x, *, match=None):
            y, state = self.host(file, x, match=match)
            if file.name == "V1" and match is None:
                state["settings"] = current
                state["raw_values"] = dict(state["raw_values"], channel_mode=0., mono_source=0.,
                                           startup=.5, startup_on_signal=0.)
            return y, state

        with mock.patch.object(gate.host, "render", render):
            result = gate.analyze(self.files, self.s, self.k)
        for key, row in result["trials"].items():
            if key != "werman":
                self.assertEqual({k: row["settings"][k] for k in routing}, routing)
                self.assertEqual(row["raw_values"]["startup"], .5)
                self.assertEqual(row["raw_values"]["startup_on_signal"], 0.)
                self.assertEqual(row["settings"]["startup_on_signal"], "Off")

    def test_reject_wrong_defaults_or_settings_change(self):
        calls = 0

        def changed(*a, **kw):
            nonlocal calls
            calls += 1
            y, state = self.host(*a, **kw)
            if calls == 2:
                state["settings"] = dict(state["settings"], mix="96")
            return y, state

        with mock.patch.object(gate.host, "render", side_effect=changed):
            with self.assertRaisesRegex(ValueError, "settings"):
                gate.analyze(self.files, self.s, self.k)
        with mock.patch.object(gate.host, "render", side_effect=self.host):
            with self.assertRaisesRegex(ValueError, "factory defaults"):
                gate.analyze({"livetrack": self.files["werman"]}, self.s, self.k)

    def test_history_changes_before_event_are_rejected(self):
        active, tail, event, _ = gate.prepare(self.s, self.k)
        rnd = np.random.default_rng(3)
        with self.assertRaisesRegex(ValueError, "before the event"):
            gate.measure(lambda x: x + rnd.normal(0, .1, len(x)), self.s, active, tail, event, 1)

    def test_existing_file_is_untouched(self):
        with tempfile.TemporaryDirectory() as folder:
            dst = Path(folder) / "results.json"
            dst.write_text("previous", encoding="utf8")
            argv = ["gate", "--out", str(dst), "--voice", "voice", "--noise", "keys", "--livetrack", "v1"]
            with mock.patch.object(sys, "argv", argv), mock.patch.object(sys, "stderr"), self.assertRaises(SystemExit):
                gate.main()
            self.assertEqual(dst.read_text(encoding="utf8"), "previous")


if __name__ == "__main__":
    unittest.main()
