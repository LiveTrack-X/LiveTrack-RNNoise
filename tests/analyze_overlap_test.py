# SPDX-License-Identifier: GPL-3.0-or-later
"""Run python -B tests/analyze_overlap_test.py with the comparison dependencies."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

import numpy as np
import soundfile as sf

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import analyze_overlap as audit

compare = audit.compare


class ErrorTests(unittest.TestCase):
    def setUp(self):
        self.mask = np.array([True, True, False, True, True])
        self.v, self.k, self.z = np.eye(compare.HOP)[:3].repeat(5, axis=0).reshape(3, -1)

    def test_controlled_components(self):
        factor = np.repeat([.25, .75, -3, .25, .75], compare.HOP)
        y = factor * self.v - self.k * .2 + self.z * .3
        out = audit.decompose(self.v, self.k, y, self.mask)
        self.assertEqual(out["frames_10ms"], 4)
        self.assertEqual(out["frames_with_device_fit"], 4)
        self.assertAlmostEqual(out["mean_voice_projection"], .5)
        self.assertAlmostEqual(out["error_energy_pct_of_voice"], 44.25)
        parts = out["parts_pct_of_voice"]
        self.assertAlmostEqual(parts["mean_voice_gain_error"], 25.)
        self.assertAlmostEqual(parts["voice_gain_variation"], 6.25)
        self.assertAlmostEqual(parts["device_orthogonal_to_voice"], 4.)
        self.assertAlmostEqual(parts["remaining_error"], 9.)

    def test_correlated_voice_is_assigned_first(self):
        key = .4 * self.v + .8 * self.k
        out = audit.decompose(self.v, key, self.v + .5 * key, self.mask)
        self.assertAlmostEqual(out["mean_voice_projection"], 1.2)
        self.assertAlmostEqual(out["parts_pct_of_voice"]["device_orthogonal_to_voice"], 16.)
        self.assertAlmostEqual(out["parts_pct_of_voice"]["remaining_error"], 0.)

    def test_ambiguous_frames_are_retained(self):
        key = self.v.copy()
        key[:compare.HOP] = 0
        out = audit.decompose(self.v, key, self.v + self.k, self.mask)
        self.assertEqual(out["frames_with_device_fit"], 0)
        self.assertAlmostEqual(out["parts_pct_of_voice"]["remaining_error"], 100.)
        self.assertAlmostEqual(out["error_energy_pct_of_voice"], 100.)

    def test_mute_identity_and_inversion(self):
        for gain, expected in ((0, 100), (1, 0), (-1, 400)):
            out = audit.decompose(self.v, self.k, self.v * gain, self.mask)
            self.assertEqual(out["error_energy_pct_of_voice"], expected)
            self.assertEqual(out["mean_voice_projection"], gain)
            json.dumps(out, allow_nan=False)

    def test_random_residual_reconstructs_score(self):
        rng = np.random.default_rng(83)
        for _ in range(18):
            v, k, y = rng.normal(size=(3, len(self.v) + 39))
            k += .5 * v
            out = audit.decompose(v, k, y, self.mask)
            snr = compare.score(v, k, y, self.mask, self.mask)["overlap_snr_db"]
            self.assertAlmostEqual(-10 * np.log10(sum(out["parts_pct_of_voice"].values()) / 100.), snr)
            other = audit.decompose(-.1 * v, -.1 * k, -.1 * y, self.mask)
            for name, value in out["parts_pct_of_voice"].items():
                self.assertAlmostEqual(other["parts_pct_of_voice"][name], value)

    def test_invalid_input(self):
        for v, k, y, mask in [
            (self.v, self.k, self.v[:-1], self.mask),
            (self.v, self.k, self.v[:, None], self.mask),
            (self.v, self.k + np.nan, self.v, self.mask),
            (self.v, self.k, self.v, self.mask.astype(int)),
            (self.v, self.k, self.v, self.mask[:-1]),
            (self.v, self.k, self.v, self.mask & False),
            (self.v * 0, self.k, self.v, self.mask),
        ]:
            with self.assertRaises(ValueError):
                audit.decompose(v, k, y, mask)


class FolderTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.p = Path(temp.name)
        x, n = np.random.default_rng(141).normal(size=(2, 48212)) * .01
        self.write("speech", x)
        self.write("device", n)
        self.args = (self.p, self.p / "speech.wav", self.p / "device.wav")
        s, k = map(compare.read_mono, self.args[1:])
        active, mask = compare.masks(s, k)
        self.write("reference", s)
        self.write("mixture", s + k)
        doc = dict(sample_rate=compare.RATE, frames=len(s), active_frames_10ms=int(active.sum()),
                   overlap_frames_10ms=int(mask.sum()))
        for key in compare_names():
            render = (s + k * .1 if key != "werman" else s * 0).astype(np.float32)
            self.write(key, render)
            doc[key] = compare.score(s, k, render.astype(float), active, mask)
        (self.p / "report.json").write_text(json.dumps(doc), encoding="utf8")

    def write(self, name, samples):
        sf.write(self.p / (name + ".wav"), samples, compare.RATE, subtype="FLOAT")

    def test_local_float_wavs(self):
        out = audit.analyze(*self.args)["trials"]
        self.assertEqual(sorted(out), sorted(compare_names()))
        self.assertAlmostEqual(out["werman"]["error_energy_pct_of_voice"], 100.)
        self.assertLess(out["livetrack"]["error_energy_pct_of_voice"], 2.)
        self.assertLess(out["candidate_wet"]["parts_pct_of_voice"]["remaining_error"], 1.e-10)

    def test_unrelated_files(self):
        for name in ("reference", "mixture", "original", "candidate_matched"):
            f = self.p / (name + ".wav")
            before = f.read_bytes()
            self.write(name, np.zeros(48212))
            with self.assertRaises(ValueError):
                audit.analyze(*self.args)
            f.write_bytes(before)

    def test_missing_audio(self):
        (self.p / "reference.wav").rename(self.p / "other.wav")
        with self.assertRaisesRegex(ValueError, "--audio"):
            audit.analyze(*self.args)


def compare_names():
    return ("werman", "livetrack", "original", "candidate_matched", "candidate_wet")


if __name__ == "__main__":
    unittest.main()
