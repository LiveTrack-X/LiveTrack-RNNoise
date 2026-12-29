# SPDX-License-Identifier: GPL-3.0-or-later
"""Run with python -B tests/compare_repeats_test.py and the offline QA dependencies."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import compare_repeats as test


def inputs():
    rng = np.random.default_rng(512246)
    x = rng.normal(0., .022, 2 * test.RATE)
    d = np.zeros(test.RATE)
    d[5400:5650] = rng.normal(0., .06, 250)
    return x, d


def state(product, match):
    settings = test.WERMAN_DEFAULTS if product.stem == "werman" else test.gate.DEFAULTS
    controls = {
        "settings": dict(settings),
        "raw_values": {k: 1. for k in settings},
    }
    return dict(match or controls, latency_samples=1440)


def render(path, x, *, match=None):
    return .8 * x, state(path, match)


class SignalTests(unittest.TestCase):
    def setUp(self):
        self.x, self.d = inputs()
        self.v, self.active, self.hit = test.prepare(self.x, self.d)

    def test_cadence_and_polarity(self):
        for kind, times in (("keys", (10, 18)), ("mouse", (12, 24))):
            for dbfs, (probe, histories) in test.sequences(self.v, self.hit, kind).items():
                self.assertEqual(set(histories), {0, *times})
                self.assertAlmostEqual(test.level(probe[120]), dbfs)
                present = test.level(probe, axis=1) > -140.
                self.assertEqual(np.flatnonzero(present).tolist(), [120])
                self.assertFalse(histories[0].any())
                for spacing in times:
                    h = histories[spacing]
                    positions = [120 - k * spacing for k in range(4 if kind == "keys" else 1, 0, -1)]
                    self.assertEqual(np.flatnonzero(test.level(h, axis=1) > -140.).tolist(), positions)
                    for pos in positions:
                        np.testing.assert_array_equal(h[pos], probe[120])
                    np.testing.assert_allclose((self.v + h + probe) - (self.v + h - probe), 2. * probe)

    def test_hits_at_both_file_edges(self):
        for pos in (0, -1):
            d = np.zeros(test.RATE + 9)
            d[pos] = .08
            _, _, z = test.prepare(self.x, d)
            self.assertAlmostEqual(test.level(z[2]), 0.)
            self.assertEqual(np.count_nonzero(z), 1)
            with self.assertRaisesRegex(ValueError, "headroom"):
                test.sequences(np.full_like(self.v, .1), z, "keys")

    def test_fixed_masks_and_signed_loss(self):
        probe, _ = test.sequences(self.v, self.hit, "mouse")[-27]
        v = self.v
        for gain in (1., .3, -.75, 0.):
            y, z = gain * v + probe * .25, gain * v - probe * .25
            res = test.measure(v, self.active, probe, v, v, y, z)
            for key in ("odd_peak_db", "odd_rms_db"):
                self.assertAlmostEqual(res[key], 20. * np.log10(.25))
            self.assertEqual(res["impact"]["even_below_6db_pct"], 0. if gain == 1. else 100.)
            self.assertEqual(res["next_100ms"]["extra_vs_clean_pct"], 0. if gain == 1. else 100.)
            self.assertEqual(res["later_100ms"]["active_frames"], 10)
        res = test.measure(v, self.active, probe, v, v, v, v)
        self.assertEqual(res["odd_peak_db"], -120.)
        self.assertEqual(res["impact"]["mixed_snr_db"], 120.)

    def test_history_and_odd_responses_are_different(self):
        v = self.v
        probe, previous = test.sequences(v, self.hit, "keys")[-39]
        h = v + previous[10]
        y = h.copy()
        y[118:125] *= .4
        y[125:135] *= .3
        res = test.measure(v, self.active, probe, v, h, y, y)
        self.assertGreater(res["change_peak_db"], -100.)
        self.assertEqual(res["odd_rms_db"], -120.)
        self.assertEqual(res["next_100ms"]["below_6db_pct"], 100.)
        self.assertEqual(res["later_100ms"]["below_6db_pct"], 0.)

    def test_moving_maximum_can_straddle_frame_edges(self):
        z = np.zeros((7, 480))
        for i in (0, 438, 613, 3240):
            x = z.copy()
            x.ravel()[i:i + 120] = .5
            self.assertAlmostEqual(test._peak(x), .25)

    def test_bad_input_and_headroom(self):
        for x in (self.x[:72000], self.x.reshape(2, -1), self.x * np.inf,
                  self.x * np.nan, np.zeros_like(self.x), np.ones_like(self.x)):
            with self.assertRaises(ValueError):
                test.prepare(x, self.d)
        for d in (self.d[1:], self.d * 0., self.d * np.nan):
            with self.assertRaises(ValueError):
                test.prepare(self.x, d)
        for start in (10, 127):
            x = np.zeros_like(self.x)
            x[480 * start:480 * (start + 1)] = .015
            with self.assertRaisesRegex(ValueError, "speech|voice"):
                test.prepare(x, self.d)
        with self.assertRaises(ValueError):
            test.sequences(self.v, self.hit, "other")
        loud = self.v.copy()
        loud[120] = .99999
        with self.assertRaisesRegex(ValueError, "headroom"):
            test.sequences(loud, self.hit, "keys")


class HostTests(unittest.TestCase):
    def setUp(self):
        self.x, self.d = inputs()
        self.files = {k: Path(k + ".vst3") for k in ("livetrack", "candidate", "werman")}

    def test_matched_controls_and_six_inputs(self):
        with mock.patch.object(test.host, "render", side_effect=render) as run:
            report = test.analyze(self.files, self.x, self.d, "keys")
        self.assertEqual(run.call_count, 17 * 5)
        rows = report["trials"]
        self.assertEqual(set(rows), {"v1_100", "v1_97", "candidate_100", "candidate_97", "werman"})
        for i, (k, trial) in enumerate(rows.items()):
            self.assertEqual(len(trial["cases"]), 6)
            if k != "werman":
                self.assertEqual(trial["settings"]["mix"], k.rsplit("_", 1)[-1])
            # Identical PCM, no gain alignment per plug-in or setting.
            for j in range(17):
                np.testing.assert_array_equal(run.call_args_list[j].args[1],
                                              run.call_args_list[17 * i + j].args[1])
            self.assertEqual([r["interval_ms"] for r in trial["cases"]], [None, 100, 180] * 2)
            for r in trial["cases"]:
                self.assertAlmostEqual(r["odd_peak_db"], 20 * np.log10(.8))
                self.assertAlmostEqual(r["change_peak_db"], 20 * np.log10(.8))
        self.assertNotIn(".vst3", json.dumps(report, allow_nan=False))

    def test_reject_changes_to_controls_latency_or_baseline(self):
        for part in ("threshold", "latency", "settings", "match", "werman", "prefix"):
            calls = 0

            def broken(path, q, *, match=None):
                nonlocal calls
                calls += 1
                y, info = render(path, q, match=match)
                if part == "threshold" and calls == 1:
                    info["settings"]["vad_threshold"] = "59"
                if part == "latency":
                    info["latency_samples"] = 0
                if part == "settings" and calls == 3:
                    info["raw_values"]["mix"] = .5
                if part == "match" and match:
                    info = state(path, None)
                if part == "werman" and path.stem == "werman":
                    info["settings"]["mix"] = "0.99"
                if part == "prefix" and calls == 2:
                    y[0] += .3
                return y, info

            with self.subTest(part=part), mock.patch.object(test.host, "render", side_effect=broken):
                with self.assertRaises(ValueError):
                    test.analyze(self.files, self.x, self.d, "mouse")

    def test_reject_missing_or_duplicate_or_changed_modules(self):
        p = self.files["livetrack"]
        for f in ({}, {"other": p}, {"livetrack": p, "candidate": p}):
            with self.assertRaises(ValueError):
                test.analyze(f, self.x, self.d, "mouse")
        with mock.patch.object(test.host, "file_identity", return_value="same"), \
                mock.patch.object(test.host, "render", side_effect=render):
            with self.assertRaisesRegex(ValueError, "distinct"):
                test.analyze(self.files, self.x, self.d, "mouse")
        with mock.patch.object(test.host, "file_identity", side_effect=["a", "b"]), \
                mock.patch.object(test.host, "render", side_effect=render):
            with self.assertRaisesRegex(ValueError, "changed"):
                test.analyze({"livetrack": p}, self.x, self.d, "mouse")

    def test_cli_keeps_existing_reports_and_writes_numbers_only(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            speech, sound = root / "private1.wav", root / "private2.wav"
            out = root / "result"
            for path, x in ((speech, self.x), (sound, self.d)):
                test.host.sf.write(path, x, 48000, subtype="FLOAT")
            args = ["compare_repeats", "--livetrack", str(root / "test.vst3"),
                    "--voice", str(speech), "--noise", str(sound), "--kind", "mouse", "--out", str(out)]
            with mock.patch.object(sys, "argv", args), mock.patch.object(test.host, "render", side_effect=render), \
                    contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                test.main()
                self.assertEqual(list(out.iterdir()), [out / "report.json"])
                content = (out / "report.json").read_text("utf8")
                self.assertNotIn("private", content)
                self.assertNotIn(str(root), content)
                cases = json.loads(content)["trials"]["v1_100"]["cases"]
                self.assertEqual([row["hits"] for row in cases], [1, 2, 2] * 2)
                self.assertEqual([row["interval_ms"] for row in cases], [None, 120, 240] * 2)
                with self.assertRaises(SystemExit):
                    test.main()
                self.assertEqual((out / "report.json").read_text("utf8"), content)


if __name__ == "__main__":
    unittest.main()
