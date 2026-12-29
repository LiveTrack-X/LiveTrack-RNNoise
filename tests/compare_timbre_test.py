# SPDX-License-Identifier: GPL-3.0-or-later
"""Run python -B tests/compare_timbre_test.py with the VST3 comparison dependencies."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import compare_timbre as study


class SpectrumTests(unittest.TestCase):
    def setUp(self):
        self.x = np.random.default_rng(9711).normal(0., .04, 529123)
        self.mask = np.arange(len(self.x) // 480) % 6 == 2
        self.ref = study.reference(self.x, self.mask, 44100)

    def test_constant_gain_is_not_shape(self):
        for scale in (.25, .5, 1., 1.5):
            r = study.spectrum(self.ref, scale * self.x)["active"]
            self.assertAlmostEqual(r["mean_gain_db"], 20. * np.log10(scale))
            self.assertAlmostEqual(r["shape_db"], 0.)
            self.assertAlmostEqual(r["error_db"], abs(r["mean_gain_db"]))
            self.assertEqual(r["windows"], len(self.mask) - 1)

    def test_mute_keeps_total_penalty(self):
        r = study.spectrum(self.ref, self.x * 0.)["active"]
        self.assertAlmostEqual(r["error_db"], 48.)
        self.assertAlmostEqual(r["shape_db"], 0.)
        self.assertEqual(r["below_6db_pct"], 100.)

    def test_filter_and_identity(self):
        changed = signal.sosfilt(signal.butter(3, .25, output="sos"), self.x)
        r = study.spectrum(self.ref, changed)["contact"]
        self.assertGreater(r["shape_db"], 1.)
        self.assertAlmostEqual(r["error_db"] ** 2, r["shape_db"] ** 2 + r["gain_error_db"] ** 2)
        # Magnitude alone cannot detect a polarity reversal.
        self.assertEqual(study.spectrum(self.ref, -self.x)["contact"]["error_db"], 0.)

    def test_too_quiet_has_no_valid_score(self):
        ref = study.reference(self.x * 1e-5, self.mask, 48000)
        for value in study.spectrum(ref, self.x).values():
            self.assertEqual(value, {"windows": 0, "status": "insufficient_voice"})

    def test_limits_and_input_contract(self):
        self.assertEqual(study.edges(16000)[-1], 7600)
        self.assertEqual(study.edges(22050)[-1], 10000)
        self.assertEqual(study.edges(44100)[-1], 16000)
        for rate in (0, -1, 8000, True, 44100.1):
            with self.assertRaises(ValueError):
                study.edges(rate)
        for invalid in (np.zeros(40), np.full(48000, np.inf), np.zeros((960, 2))):
            with self.assertRaises(ValueError):
                study.band_energy(invalid, study.edges(44100))
        with self.assertRaises(ValueError):
            study.reference(self.x, self.mask[1:], 48000)
        with self.assertRaises(ValueError):
            study.spectrum(self.ref, self.x[:-500])


class ProjectionTests(unittest.TestCase):
    def test_boundary_and_floor(self):
        levels = np.array([-36., -30., -31., -42., -43., -24., -78., -85.])
        z = study.partitions(levels, np.full(8, -36.), np.ones(8, dtype=bool))
        self.assertEqual(list(np.flatnonzero(z["voice_louder"])), [5])
        self.assertEqual(list(np.flatnonzero(z["similar"])), [0, 1, 2, 3])
        self.assertEqual(list(np.flatnonzero(z["device_louder"])), [4])
        np.testing.assert_array_equal(z["all"].astype(int),
                                      z["voice_louder"].astype(int) + z["similar"] + z["device_louder"])

    def test_known_projection_and_bandwidth(self):
        s, n = np.random.default_rng(412).normal(0, .01, (2, 48000))
        overlap = np.ones(100, dtype=bool)
        y = .35 * s - .2 * n
        r = study.overlap_scores(s, n, s, y, overlap, 16000)
        for k in ("8000_12000", "12000_16000"):
            self.assertEqual(r[k], {"status": "outside_source_bandwidth"})
        for k in ("300_3000", "3000_7600"):
            all_frames = r[k]["groups"]["all"]
            self.assertEqual(all_frames["valid_frames"], 100)
            self.assertAlmostEqual(all_frames["median_voice_amplitude"], .35)
            self.assertEqual(all_frames["below_6db_pct"], 100.)
            self.assertAlmostEqual(all_frames["device_rms_gain_db"], 20 * np.log10(.2))

    def test_collinear_and_short_contacts(self):
        s, n = np.random.default_rng(7121).normal(0, .01, (2, 48000))
        for d, selected in [(s, 100), (n, 2), (n * 0, 50)]:
            r = study.overlap_scores(s, d, s, s + d, np.arange(100) < selected, 48000)
            for band in r.values():
                self.assertTrue(all(v["status"] == "insufficient_separation"
                                    for v in band["groups"].values()))
        x = study.overlap_scores(s, n, s * 0, s * .1, np.ones(100, dtype=bool), 48000)
        self.assertIsNone(x["3000_7600"]["groups"]["all"]["extra_voice_drop_pct"])


class ReversalTests(unittest.TestCase):
    def test_identity_and_dry_mix(self):
        s, d = np.random.default_rng(727).normal(0., .02, (2, 48013))
        mask = np.ones(100, dtype=bool)
        for leak in (0., .03, .97, 1.):
            result = study.reversal_scores(s, d, s + d * leak, s - d * leak, mask)
            self.assertEqual(result["status"], "ok")
            self.assertEqual(result["frames"], 100)
            self.assertEqual(result["even_error_db"], -120.)
            for k in ("odd_gain_db", "device_projection_db"):
                self.assertAlmostEqual(result[k], 20 * np.log10(max(1e-6, leak)))
            self.assertEqual(result["voice_lost_pct"], 0.)
            if leak:
                self.assertAlmostEqual(result["odd_share_pct"], 100.)
            else:
                self.assertIsNone(result["odd_share_pct"])

    def test_sign_and_nonlinearity(self):
        s, d = np.random.default_rng(2187).normal(0., .02, (2, 48000))
        mask = np.ones(100, dtype=bool)
        p, n = (s + d) ** 2, (s - d) ** 2
        result = study.reversal_scores(s, d, p, n, mask)
        self.assertGreater(result["odd_gain_db"], result["device_projection_db"] + 8)
        total = ((p - s) ** 2).sum() + ((n - s) ** 2).sum()
        self.assertAlmostEqual(result["both_error_db"], 10 * np.log10(.5 * total / (s * s).sum()))
        r = study.reversal_scores(s, d, -s, -s, mask)
        self.assertEqual(r["voice_lost_pct"], 100.)
        self.assertAlmostEqual(r["even_error_db"], 20 * np.log10(2))

    def test_insufficient_and_clipping(self):
        s, d = np.random.default_rng(812).normal(0., .02, (2, 48000))
        mask = np.arange(100) < 2
        self.assertEqual(study.reversal_scores(s, d, s, s, mask)["status"], "insufficient_overlap")
        s[10], d[10] = .61, -.55
        with self.assertRaisesRegex(ValueError, "would clip"):
            study.analyze({}, s, d, 16000, polarity=True)

    def test_changed_controls_or_short_return(self):
        s, d = np.random.default_rng(213).normal(0., .02, (2, 48000))
        keys = {"settings": {"mix": "100"}, "raw_values": {"mix": 1.}, "latency_samples": 1440}
        trial = dict(keys, product="livetrack")
        for output, actual in [(s[:-1], keys), (s, dict(keys, latency_samples=960)),
                               (s, dict(keys, raw_values={"mix": .99}))]:
            with mock.patch.object(study.host, "render", return_value=(output, actual)):
                with self.assertRaisesRegex(ValueError, "same settings"):
                    study.reversal_trial(None, trial, s, d, s + d, None, None, 48000)


class FileTests(unittest.TestCase):
    def test_all_plugins_and_no_audio_written(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            out = d / "result"
            args = ["compare_timbre", "--polarity", "--out", str(out), "--voice-source-rate", "44100"]
            rng = np.random.default_rng(733)
            for key in ("voice", "noise"):
                f = d / (key + ".wav")
                study.host.sf.write(f, rng.normal(0, .03, 48113), 48000, subtype="DOUBLE")
                args.extend(["--" + key, str(f)])
            for name in ("livetrack", "candidate", "werman"):
                file = d / (name + ".vst3")
                file.write_bytes(name.encode())
                args.extend(["--" + name, str(file)])

            def render(file, x, *, match):
                p = {"model": "LiveTrack RNNoise", "mix": "100",
                     "attenuation_limit": "MAX", "bypass": "Off"}
                if file.stem == "werman":
                    p = {"mix": "1.00", "vad_threshold": "0.85"}
                settings = match or {"settings": p, "raw_values": {k: 1. for k in p}}
                return .7 * x, dict(settings, latency_samples=1440)

            with mock.patch.object(sys, "argv", args), mock.patch.object(study.host, "render", render):
                with contextlib.redirect_stdout(io.StringIO()):
                    study.main()
                with self.assertRaises(SystemExit), contextlib.redirect_stderr(io.StringIO()):
                    study.main()
                basic = d / "basic"
                sys.argv.remove("--polarity")
                sys.argv[sys.argv.index("--out") + 1] = str(basic)
                with contextlib.redirect_stdout(io.StringIO()):
                    study.main()
            self.assertEqual([p.name for p in out.iterdir()], ["report.json"])
            report = json.loads((out / "report.json").read_bytes())
            self.assertEqual(set(report["trials"]),
                             {"v1_100", "v1_97", "werman", "candidate_100", "candidate_97"})
            plain = json.loads((basic / "report.json").read_bytes())
            self.assertNotIn("polarity_settings", plain)
            for name, t in report["trials"].items():
                expected = {k: v for k, v in t.items() if k != "polarity"}
                self.assertEqual(plain["trials"][name], expected)
                self.assertAlmostEqual(t["polarity"]["broad"]["odd_gain_db"], 20 * np.log10(.7))
                self.assertAlmostEqual(t["polarity"]["broad"]["median_voice"], .7)
                self.assertEqual(t["polarity"]["contact"]["plus"], t["spectrum"]["mixed"]["contact"])
                self.assertAlmostEqual(t["spectrum"]["clean"]["active"]["shape_db"], 0.)
                for k, r in t["bands"].items():
                    self.assertEqual(r["below_6db_pct"],
                                     t["band_overlap"][k]["groups"]["all"]["below_6db_pct"])


if __name__ == "__main__":
    unittest.main()
