# SPDX-License-Identifier: GPL-3.0-or-later
"""Run python -B tests/compare_voice_test.py with the VST3 comparison dependencies."""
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
import compare_voice as voice


class ProjectionTests(unittest.TestCase):
    def test_controls_and_signed_gains(self):
        rng = np.random.default_rng(2410)
        s, d = rng.normal(0, .01, (2, 16, 480))
        d += .35 * s
        a = np.linspace(-.1, 1, 16)
        b = np.linspace(1, .1, 16)
        clean = a[:, None] * s + .13 * d
        mixed = clean + (b - a)[:, None] * s - .2 * d
        mask = np.arange(16) % 2 == 0
        before, after = voice.voice_gains(s.ravel(), d.ravel(), mixed.ravel(), clean.ravel(), mask)
        expected = np.sum(clean * s, axis=1) / np.sum(s * s, axis=1)
        np.testing.assert_allclose(before, expected[mask], atol=1e-11)
        np.testing.assert_allclose(after, (expected + b - a)[mask], atol=1e-11)
        drop = voice.drops(before, after)
        self.assertEqual(drop["valid_frames"], 8)
        self.assertEqual(drop["below_6db_pct"], np.mean(after < voice.THRESHOLD) * 100)

    def test_same_reference_frames(self):
        a = np.array([1., .1, .9, 1., .8])
        b = np.array([.1, .1, .2, .8, .2])
        c = np.array([.1, 1., 1., .1, 1.])
        d = np.array([.1, .1, .4, .8, .8])
        r = voice.paired((a, b), (c, d))
        self.assertEqual(r["common_frames"], 2)
        self.assertEqual(r["left_extra_pct"], 100.)
        self.assertEqual(r["right_extra_pct"], 50.)
        self.assertEqual(r["right_minus_left_pp"], -50.)

    def test_silent_and_collinear(self):
        x = np.linspace(.01, .2, 4 * 480)
        est = voice.voice_gains(x, 2 * x, x, x, np.ones(4, dtype=bool))
        self.assertEqual(voice.drops(*est)["valid_frames"], 0)
        self.assertIsNone(voice.drops(*est)["below_6db_pct"])
        self.assertIsNone(voice.paired(est, est)["right_minus_left_pp"])
        zero = np.zeros(3)
        self.assertEqual(voice.drops(zero, zero)["below_6db_pct"], 100.)
        self.assertIsNone(voice.drops(zero, zero)["extra_voice_drop_pct"])

    def test_mask_and_headroom(self):
        s, n = np.random.default_rng(12).normal(0, .02, (2, 48212))
        n[24000:] *= 10 ** (-15 / 20)
        a, wider = voice.masks(s, n)
        active, narrow = voice.host.masks(s, n)
        np.testing.assert_array_equal(a, active)
        self.assertGreater(wider.sum(), narrow.sum())
        self.assertFalse(np.any(narrow & ~wider))
        for x in (n[:-1], np.ones_like(n), np.zeros_like(n)):
            with self.assertRaises(ValueError):
                voice.masks(s, x)

    def test_perfect_and_inverted(self):
        rng = np.random.default_rng(796)
        s, d = rng.normal(0, .03, (2, 480 * 8))
        for scale in (1, -1, 0):
            est = voice.voice_gains(s, d, scale * s, s, np.ones(8, dtype=bool))
            result = voice.drops(*est)
            self.assertEqual(result["below_12db_pct"], 0. if scale == 1 else 100.)
            self.assertEqual(result["extra_voice_drop_pct"], 0. if scale == 1 else 100.)


class FileTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.p = Path(tmp.name)
        self.files = {k: self.p / (k + ".vst3") for k in ("livetrack", "werman", "candidate")}
        for k, path in self.files.items():
            path.write_bytes(k.encode())
        self.s, self.d = np.random.default_rng(593).normal(0, .01, (2, 48129))
        for stem, x in (("s", self.s), ("d", self.d)):
            voice.host.sf.write(self.p / (stem + ".wav"), x, 48000, subtype="DOUBLE")
        self.start = {"model": "LiveTrack RNNoise", "attenuation_limit": "MAX",
                      "mix": "100", "bypass": "Off", "vad_gate": "On"}
        self.calls = []

    def render(self, path, x, *, match):
        settings = dict(self.start)
        if path == self.files["werman"]:
            settings = {"mix": "1.00", "vad_threshold": "0.85"}
        meta = {"settings": settings, "raw_values": {k: 1. for k in settings}, "latency_samples": 1440}
        if match:
            meta.update(settings=dict(match["settings"]), raw_values=dict(match["raw_values"]))
        self.calls.append((path, meta))
        y = .4 * x if meta["settings"]["mix"] == "100" else .8 * x
        return y, meta

    def command(self, out, *, audio=False):
        args = ["compare_voice", "--voice", str(self.p / "s.wav"), "--noise", str(self.p / "d.wav"),
                "--out", str(out)]
        for key, path in self.files.items():
            args.extend(["--" + key, str(path)])
        if audio:
            args.append("--audio")
        with mock.patch.object(sys, "argv", args), mock.patch.object(voice.host, "render", self.render), \
                contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            voice.main()

    def test_analysis_and_opt_in(self):
        folder = self.p / "stats"
        self.command(folder)
        self.assertEqual([p.name for p in folder.iterdir()], ["report.json"])
        doc = json.loads((folder / "report.json").read_text(encoding="utf8"))
        self.assertEqual(doc["contact_window_db"], 18)
        self.assertEqual(len(doc["trials"]), 5)
        self.assertEqual(len(doc["pairs"]), 10)
        self.assertEqual(len(self.calls), 10)
        for key in ("v1_97", "candidate_97"):
            self.assertEqual(doc["trials"][key]["settings"], dict(self.start, mix="97"))
        self.assertEqual(doc["trials"]["v1_100"]["overlap"]["below_6db_pct"], 100.)
        self.assertEqual(doc["trials"]["v1_97"]["overlap"]["below_6db_pct"], 0.)
        with self.assertRaises(SystemExit):
            self.command(folder, audio=True)
        self.assertEqual(len(self.calls), 10)
        out = self.p / "audio"
        self.command(out, audio=True)
        self.assertEqual(len(list(out.glob("*.wav"))), 12)
        page = (out / "listen.html").read_text(encoding="utf8")
        self.assertNotIn("__TRIAL_DATA__", page)
        self.assertNotIn(str(self.p), page)
        self.assertNotIn("autoplay", page)
        self.assertNotIn("https://", page)
        self.assertNotIn("http://", page)
        for key in doc["trials"]:
            self.assertIn('["' + key + '"', page)
        y, rate = voice.host.sf.read(out / "v1_100_clean.wav")
        self.assertEqual(rate, 48000)
        np.testing.assert_array_equal(y, (.4 * self.s).astype(np.float32))

    def test_two_live_settings_without_other_plugins(self):
        with mock.patch.object(voice.host, "render", self.render):
            report, audio = voice.analyze({"livetrack": self.files["livetrack"]}, self.s, self.d)
        self.assertFalse(audio)
        self.assertEqual(len(report["pairs"]), 1)
        self.assertEqual(set(report["trials"]), {"v1_100", "v1_97"})

    def test_reject_mismatched_controls(self):
        self.start["attenuation_limit"] = "30"
        with mock.patch.object(voice.host, "render", self.render), self.assertRaises(ValueError):
            voice.analyze(self.files, self.s, self.d)

    def test_changed_latency(self):
        def render(*args, **kwargs):
            x, meta = self.render(*args, **kwargs)
            if len(self.calls) == 2:
                meta["latency_samples"] += 1
            return x, meta

        with mock.patch.object(voice.host, "render", render), self.assertRaises(ValueError):
            voice.analyze(self.files, self.s, self.d)

    def test_duplicates(self):
        self.files["candidate"].write_bytes(self.files["livetrack"].read_bytes())
        with self.assertRaises(ValueError):
            voice.analyze(self.files, self.s, self.d)


if __name__ == "__main__":
    unittest.main()
