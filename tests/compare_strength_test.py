# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline checks with known mixtures. No VST3, audio device or network access."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import compare_strength as study


class StrengthTests(unittest.TestCase):
    def setUp(self):
        self.rng = np.random.default_rng(1942)
        t = np.arange(48019, dtype=float) / study.RATE
        self.s = .1 * np.sin(2. * np.pi * 220 * t)
        self.n = np.zeros_like(t)
        for frame, shift in zip((16, 28, 58, 93), (0, 120, 240, 0)):
            start = frame * study.HOP + shift
            self.n[start:start+study.LENGTH] = self.rng.choice([.025, -.025], size=study.LENGTH)
        self.files = {"livetrack": Path("V1"), "candidate": Path("Alternative"), "werman": Path("W")}

    @staticmethod
    def render(path, samples, *, match=None):
        controls = match or {"settings": study.gate.DEFAULTS, "raw_values": {"mix": 1.}}
        if path.name == "W":
            controls = {"settings": {"vad_threshold": "0.85", "mix": "1.00", "bypass": "Off",
                                     "vad_grace_period_10ms_per_unit": "20",
                                     "retroactive_vad_grace_period_10ms_per_unit": "0"},
                        "raw_values": {"mix": 1., "vad_threshold": .85}}
        return samples * .8, {**controls, "latency_samples": 1440}

    def test_window_positions_and_fixed_scale(self):
        index, skipped = study.regions(self.s, self.n)
        expected = np.array([16*480, 28*480+120, 58*480+240, 93*480])
        self.assertEqual(skipped, 0)
        self.assertEqual(index.shape, (4, 240))
        np.testing.assert_array_equal(index[:, 0], expected)
        np.testing.assert_array_equal(index[:, -1], expected + 239)
        np.testing.assert_array_equal(study.regions(self.s, self.n / 4.)[0], index)

    def test_independence_and_alignment(self):
        s = self.rng.normal(size=(9, 240)) * .05
        n = self.rng.normal(size=(9, 240)) * .03 + .19*s
        # A color change that is present in the clean pass is shared.
        baseline = s + .06*np.roll(s, 3, axis=1)
        gains = np.array([-.25, .25, -.25] * 3)[:, None]
        mixed = baseline - .14*s + gains*n
        metrics = study.measure(s, n, baseline, mixed)
        self.assertAlmostEqual(metrics["aligned_device_gain_db"], float(study.db(.25)))
        self.assertAlmostEqual(metrics["aligned_device_dbfs"], float(study.level(.25*n)))
        self.assertEqual(metrics["extra_voice_drop_pct"], 0.)
        self.assertEqual(metrics["voice_below_minus6_pct"], 0.)
        delta = study.measure(s, n, baseline, baseline - .70*s)
        self.assertLess(delta["aligned_device_gain_db"], -200.)
        self.assertAlmostEqual(delta["extra_voice_drop_pct"], 100.)

    def test_one_loud_hit_and_silent_baseline(self):
        n = self.rng.choice([-.04, .04], size=(20, 240))
        s = self.rng.choice([-.05, .05], size=(20, 240))
        z = s*0.
        y = n.copy()
        y[:19] *= .125
        a = study.measure(s, n, z, y)
        self.assertIsNone(a["extra_voice_drop_pct"])
        self.assertEqual(a["usable_clean_windows"], 0)
        self.assertEqual(a["clean_below_minus6_pct"], 100.)
        self.assertEqual(a["voice_below_minus6_pct"], 100.)
        self.assertAlmostEqual(a["aligned_device_p90_dbfs"], float(study.db(.005)))
        self.assertAlmostEqual(a["aligned_device_dbfs"], float(study.level(y)))
        json.dumps(a, allow_nan=False)

    def test_reject_bad_or_degenerate_inputs(self):
        for v, n in ((self.s, self.n - np.inf), (self.s, self.n * 0.),
                     (self.s[:4800], self.n[:4800]), (self.s[:, None], self.n[:, None]),
                     (self.s, self.n[1:]), (self.s * 0., self.n), (self.n, self.n),
                     (self.s, self.n * 60.), (self.s, np.zeros_like(self.n) + np.nan)):
            with self.assertRaises(ValueError):
                study.regions(v, n)

    def test_degenerate_frame_excluded(self):
        s = self.s.copy()
        s[16*480:17*480] = self.n[16*480:17*480]
        indices, skipped = study.regions(s, self.n)
        self.assertEqual(indices.shape, (3, 240))
        self.assertEqual(skipped, 1)

    def test_matching_clean_and_levels(self):
        a, b = self.s.copy(), self.n.copy()
        with mock.patch.object(study.host, "render", side_effect=self.render) as stub:
            report = study.compare(self.files, self.s, self.n)
        self.assertEqual(stub.call_count, 20)
        for i in range(5):
            for j, strength in enumerate((0., 1., .5, .25)):
                np.testing.assert_array_equal(stub.call_args_list[4*i+j].args[1], self.s + strength*self.n)
        np.testing.assert_array_equal(self.s, a)
        np.testing.assert_array_equal(self.n, b)
        self.assertEqual(report["windows"], 4)
        saved = report["trials"]
        self.assertEqual(saved["candidate_97"]["settings"]["mix"], "97")
        self.assertEqual(saved["v1_97"]["raw_values"], saved["candidate_97"]["raw_values"])
        self.assertEqual(saved["werman"]["settings"]["vad_threshold"], "0.85")
        for trial in saved.values():
            for label, scale in study.LEVELS.items():
                metrics = trial["levels"][label]
                self.assertAlmostEqual(metrics["aligned_device_gain_db"], float(study.db(.8)))
                self.assertAlmostEqual(metrics["aligned_device_dbfs"], float(study.db(.8 * .025 * scale)))
                self.assertEqual(metrics["voice_below_minus6_pct"], 0.)
        self.assertNotIn("Alternative", json.dumps(report, allow_nan=False))

    def test_changed_controls_and_wrong_modules(self):
        def changed(file, x, *, match=None):
            output, current = self.render(file, x, match=match)
            if not np.array_equal(x, self.s):
                current["latency_samples"] += 1
            return output, current
        with mock.patch.object(study.host, "render", side_effect=changed):
            with self.assertRaisesRegex(ValueError, "latency"):
                study.compare(self.files, self.s, self.n)
        with mock.patch.object(study.host, "render", side_effect=self.render):
            for files in ({"livetrack": Path("W")},
                          {"livetrack": Path("V1"), "candidate": Path("V1")},
                          {"werman": Path("W")},
                          {"livetrack": Path("V1"), "werman": Path("Other")}):
                with self.assertRaises(ValueError):
                    study.compare(files, self.s, self.n)
        with mock.patch.object(study.host, "file_identity", side_effect=["a", "b"]):
            with mock.patch.object(study.host, "render", side_effect=self.render):
                with self.assertRaisesRegex(ValueError, "changed"):
                    study.compare({"livetrack": Path("V1")}, self.s, self.n)

    def test_reject_modified_benchmarks(self):
        def wrong_threshold(path, samples, *, match=None):
            y, current = self.render(path, samples, match=match)
            if path.name == "W":
                current["settings"]["vad_threshold"] = "0.00"
            return y, current
        with mock.patch.object(study.host, "render", side_effect=wrong_threshold):
            with self.assertRaisesRegex(ValueError, "werman"):
                study.compare(self.files, self.s, self.n)

        def wrong_latency(path, samples, *, match=None):
            y, current = self.render(path, samples, match=match)
            current["latency_samples"] = 0
            return y, current
        with mock.patch.object(study.host, "render", side_effect=wrong_latency):
            with self.assertRaisesRegex(ValueError, "latency"):
                study.compare(self.files, self.s, self.n)

    def test_drop_relative_to_own_clean_pass(self):
        s = np.full((4, 240), .1)
        n = np.full_like(s, .07)
        n[:, 1::2] *= -1.
        original = np.array([1., .90, .48, .25])[:, None]
        actual = np.array([.49, .5, .4, .08])[:, None]
        metrics = study.measure(s, n, original * s, actual * s + n)
        self.assertEqual(metrics["clean_below_minus6_pct"], 50.)
        self.assertEqual(metrics["voice_below_minus6_pct"], 100.)
        self.assertEqual(metrics["usable_clean_windows"], 2)
        self.assertEqual(metrics["extra_voice_drop_pct"], 50.)
        self.assertAlmostEqual(metrics["aligned_device_gain_db"], 0.)

    def test_command_protects_files_and_keeps_only_totals(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            out = base / "summary.json"
            voice = base / "private-voice.wav"
            keys = base / "private-keys.wav"
            for p, x in ((voice, self.s), (keys, self.n)):
                study.host.sf.write(p, x, study.RATE, subtype="FLOAT")
            argv = ["study", "--livetrack", "V1", "--voice", str(voice),
                    "--noise", str(keys), "--out", str(out)]
            with mock.patch.object(sys, "argv", argv), mock.patch.object(study.host, "render", side_effect=self.render):
                with mock.patch("builtins.print"):
                    study.main()
                content = out.read_text(encoding="utf8")
                self.assertEqual(json.loads(content)["windows"], 4)
                self.assertNotIn("private-", content)
                self.assertNotIn(str(base), content)
                self.assertNotIn("indices", content)
                with mock.patch.object(sys, "stderr"), self.assertRaises(SystemExit):
                    study.main()
                self.assertEqual(out.read_text(encoding="utf8"), content)


if __name__ == "__main__":
    unittest.main()
