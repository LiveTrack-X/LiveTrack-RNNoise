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


class PauseTests(unittest.TestCase):
    def setUp(self):
        self.x, self.d = inputs()
        self.files = {k: Path(k + ".vst3") for k in ("livetrack", "candidate", "werman")}

    def test_known_silence_and_exact_delays(self):
        x, hit = test.prepare_pause(self.x, self.d)
        self.assertEqual(x.shape, (174, test.HOP))
        self.assertFalse(x[test.END:].any())
        self.assertEqual(x[0, 0], 0.)
        self.assertEqual(x[test.END - 1, -1], 0.)
        self.assertEqual(test.DELAYS, (5, 15, 25, 45, 65))
        for level, (singles, train) in test.pause_inputs(x, hit).items():
            np.testing.assert_array_equal(train, np.sum(singles, axis=0))
            for i, t in enumerate(test.DELAYS):
                j = test.END + t
                self.assertAlmostEqual(test.level(train[j]), level)
                np.testing.assert_array_equal(train[j - 2:j + 5], singles[i][j - 2:j + 5])
                self.assertFalse(singles[i][:j - 2].any())
                self.assertFalse(singles[i][j + 5:].any())
        np.testing.assert_array_equal(hit, test.prepare(self.x, self.d)[2])

    def test_fixed_background_with_known_rms(self):
        base, _ = test.prepare_pause(self.x, self.d)
        for dbfs in (-78, -60, -48):
            noisy, _ = test.prepare_pause(self.x, self.d, dbfs, 210)
            rerun, _ = test.prepare_pause(self.x, self.d, dbfs, 210)
            different, _ = test.prepare_pause(self.x, self.d, dbfs, 211)
            np.testing.assert_array_equal(noisy, rerun)
            self.assertFalse(np.array_equal(noisy, different))
            self.assertAlmostEqual(test.level(noisy - base), dbfs, places=5)
            self.assertTrue((noisy - base)[:test.END].any())
            self.assertTrue(noisy[test.END:].any())

    def test_change_is_measured_before_db_conversion(self):
        baseline, hit = test.prepare_pause(self.x, self.d, -48)
        inputs = test.pause_inputs(baseline, hit)
        echo = np.linspace(.01, .05, len(baseline))[:, None]

        def path(x):
            return .3 * x + echo

        rows = test.pause_cases(path, baseline, path(baseline), inputs)
        self.assertEqual(len(rows), 10)
        self.assertEqual([row["delay_ms"] for row in rows], [50, 150, 250, 450, 650] * 2)
        for row in rows:
            a = row["single"]
            self.assertEqual(a, row["repeated"])
            self.assertAlmostEqual(a["change_peak_dbfs"] - a["input_peak_dbfs"], 20. * np.log10(.3))
            self.assertGreater(a["output_peak_dbfs"], a["change_peak_dbfs"])
            self.assertFalse(a["output_silent"])

    def test_floor_and_true_zero_are_distinct(self):
        baseline, hit = test.prepare_pause(self.x, self.d)
        for gain in (0., 1.e-11):
            def path(x):
                return gain * x

            rows = test.pause_cases(path, baseline, path(baseline), test.pause_inputs(baseline, hit))
            for row in rows:
                for case in ("single", "repeated"):
                    self.assertEqual(row[case]["change_peak_dbfs"], -140.)
                    self.assertIs(row[case]["output_silent"], gain == 0.)

    def test_earlier_strikes_can_change_the_response(self):
        base, hit = test.prepare_pause(self.x, self.d)

        def history(x):
            y = x.copy()
            y[10:] += x[:-10]
            return y

        rows = test.pause_cases(history, base, history(base), test.pause_inputs(base, hit))
        self.assertEqual(rows[0]["single"], rows[0]["repeated"])
        after = rows[1]
        change = after["repeated"]["change_peak_dbfs"] - after["single"]["change_peak_dbfs"]
        self.assertAlmostEqual(change, 20. * np.log10(2.))

    def test_bad_inputs_before_host_access(self):
        with mock.patch.object(test.host, "render") as run:
            for options in ({"seed": 11}, {"background_dbfs": -60}, {"after_speech": True, "seed": 11},
                            {"after_speech": True, "background_dbfs": -55},
                            {"after_speech": True, "background_dbfs": -60, "seed": -1},
                            {"after_speech": True, "background_dbfs": -60, "seed": 2**64}):
                with self.subTest(options=options), self.assertRaises(ValueError):
                    test.analyze(self.files, self.x, self.d, "keys", **options)
            for voice in (self.x[:30000], np.zeros_like(self.x), self.x * np.nan, np.ones_like(self.x)):
                with self.assertRaises(ValueError):
                    test.analyze(self.files, voice, self.d, "keys", after_speech=True)
            quiet = self.x.copy()
            quiet[30000:] = 0.
            with self.assertRaisesRegex(ValueError, "active"):
                test.prepare_pause(quiet, self.d)
            run.assert_not_called()

    def test_matched_background_and_five_controls(self):
        with mock.patch.object(test.host, "render", side_effect=render) as run:
            report = test.analyze(self.files, self.x, self.d, "mouse", after_speech=True, background_dbfs=-60)
        self.assertEqual(run.call_count, 13 * 5)
        self.assertEqual(report["schema"], 2)
        self.assertEqual(report["seed"], 784242)
        self.assertEqual(report["delays_ms"], [50, 150, 250, 450, 650])
        self.assertFalse(".vst3" in json.dumps(report, allow_nan=False))
        for i, result in enumerate(report["trials"].values()):
            self.assertEqual(len(result["cases"]), 10)
            for j in range(13):
                np.testing.assert_array_equal(run.call_args_list[j].args[1],
                                              run.call_args_list[i * 13 + j].args[1])

    def test_guard_against_reset_and_lookahead_differences(self):
        for frame in (0, test.END + 5):
            calls = 0

            def path(p, x, *, match=None):
                nonlocal calls
                calls += 1
                y, info = render(p, x, match=match)
                if calls == 2:
                    y[test.HOP * frame] += .03
                return y, info

            with self.subTest(frame=frame), mock.patch.object(test.host, "render", side_effect=path):
                with self.assertRaisesRegex(ValueError, "before|first strike"):
                    test.analyze(self.files, self.x, self.d, "keys", after_speech=True)

    def test_cli_selects_repeat_after_speech(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            a, b, dest = root / "private_a.wav", root / "private_b.wav", root / "out"
            for name, samples in ((a, self.x), (b, self.d)):
                test.host.sf.write(name, samples, 48000, subtype="FLOAT")
            args = ["compare_repeats", "--voice", str(a), "--noise", str(b), "--out", str(dest),
                    "--livetrack", str(root / "test.vst3"), "--kind", "keys",
                    "--after-speech", "--background-dbfs", "-60", "--seed", "9876"]
            with mock.patch.object(sys, "argv", args), mock.patch.object(test.host, "render", side_effect=render), \
                    contextlib.redirect_stdout(io.StringIO()):
                test.main()
            raw = (dest / "report.json").read_text("utf8")
            report = json.loads(raw)
            self.assertNotIn("private", raw)
            self.assertNotIn(str(root), raw)
            self.assertEqual(report["seed"], 9876)
            self.assertEqual(report["background_dbfs"], -60)
            self.assertEqual(report["scene"], "after_speech")
            self.assertEqual(report["trials"]["v1_100"]["cases"][4]["hits_so_far"], 5)


if __name__ == "__main__":
    unittest.main()
