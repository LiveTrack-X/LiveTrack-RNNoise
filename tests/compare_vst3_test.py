# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline math and host-contract tests. Run with python -B tests/compare_vst3_test.py."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
import soundfile as sf

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import compare_vst3 as compare


class Passthrough:
    parameters = {}
    reported_latency_samples = 1440

    def process(self, data, rate, *, buffer_size, reset):
        if (rate, buffer_size, reset) != (48000, 512, True) or data[-4800:].any():
            raise AssertionError("Expected fresh processing and a silent tail")
        return data


class Switch:
    def __init__(self, off, on, default):
        self.values = (off, on)
        self.raw_value = default

    @property
    def string_value(self):
        return self.values[int(self.raw_value)]


class LiveTrack(Passthrough):
    def __init__(self):
        self.parameters = {
            "model": Switch("Original", "LiveTrack RNNoise", 1.0),
            "attenuation_limit": Switch("30.0 dB", "MAX", 0.75),
            "mix": Switch("95", "100", 0.95),
        }


class ComparisonTest(unittest.TestCase):
    def setUp(self):
        rng = np.random.default_rng(104)
        self.voice = 0.04 * rng.standard_normal(48073)
        self.noise = 0.02 * rng.standard_normal(48073)
        self.noise[:24000] = 0

    def test_separate_components(self):
        a, b = self.voice, self.noise
        active, overlap = compare.masks(a, b)
        self.assertEqual(len(active), 100)
        self.assertEqual(overlap.sum(), 50)
        result = compare.score(a, b, 0.5 * a + 0.01 * b, active, overlap)
        self.assertAlmostEqual(result["voice_gain_db"], -6.020599913)
        self.assertAlmostEqual(result["device_gain_db"], -40.0)
        self.assertLess(result["unexplained_to_voice_db"], -180)

    def test_unsuitable_stems(self):
        a, b = self.voice, self.noise
        for bad in (b[:-1], b * 100, np.zeros_like(a)):
            with self.assertRaises(ValueError):
                compare.masks(a, bad)
        with self.assertRaises(ValueError):
            compare.score(a, a, a, *compare.masks(a, a))

    def test_host_latency(self):
        plugin = Passthrough()
        plugin.reported_latency_samples = 0
        with patch.object(compare.pedalboard, "load_plugin", return_value=plugin):
            with self.assertRaises(ValueError):
                compare.render(Path("fixture.vst3"), self.voice)

    def test_matched_controls_are_isolated(self):
        with patch.object(compare.pedalboard, "load_plugin", side_effect=lambda _: LiveTrack()):
            for original in (False, True):
                for unlimited in (False, True):
                    _, meta = compare.render(Path("local.vst3"), self.voice, original=original,
                                             unlimited=unlimited)
                    self.assertEqual(meta["settings"], {
                        "model": "Original" if original else "LiveTrack RNNoise",
                        "attenuation_limit": "MAX" if unlimited else "30.0 dB",
                        "mix": "95",
                    })

    def test_unsupported_control_and_changed_settings_rejected(self):
        with patch.object(compare.pedalboard, "load_plugin", return_value=Passthrough()):
            with self.assertRaisesRegex(ValueError, "trained model"):
                compare.render(Path("fixture.vst3"), self.voice, original=True)
        plugin = LiveTrack()

        def shift(data, *args, **kwargs):
            plugin.parameters["mix"].raw_value = 1.0
            return data

        with patch.object(compare.pedalboard, "load_plugin", return_value=plugin), \
                patch.object(plugin, "process", side_effect=shift):
            with self.assertRaisesRegex(ValueError, "unchanged settings"):
                compare.render(Path("fixture.vst3"), self.voice, unlimited=True)

    def test_reject_bundle_and_its_own_executable(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            bundle = root / "example.vst3"
            binary = bundle / "Contents" / "x86_64-win" / bundle.name
            binary.parent.mkdir(parents=True)
            binary.write_bytes(b"identical")
            args = ["compare_vst3.py", "--werman", str(bundle), "--livetrack", str(binary),
                    "--voice", "a.wav", "--noise", "b.wav", "--out", str(root / "out")]
            with patch.object(sys, "platform", "win32"):
                self.assertEqual(compare.plugin_path(bundle), binary)
                with patch.object(sys, "argv", args), patch("sys.stderr"), self.assertRaises(SystemExit) as error:
                    compare.main()
            self.assertEqual(error.exception.code, 2)
            self.assertFalse((root / "out").exists())

    def test_same_input_preserved_and_no_overwrite(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name, x in (("voice", self.voice), ("noise", self.noise)):
                sf.write(root / (name + ".wav"), x, 48000, subtype="FLOAT")
            folder = root / "result"
            args = ["compare_vst3.py", "--werman", "a.vst3", "--livetrack", "b.vst3",
                    "--voice", str(root / "voice.wav"), "--noise", str(root / "noise.wav"),
                    "--out", str(folder)]
            with patch.object(compare.pedalboard, "load_plugin", side_effect=lambda _: Passthrough()), \
                    patch.object(sys, "argv", args), patch("builtins.print"):
                compare.main()
                report = json.loads((folder / "report.json").read_text())
                self.assertEqual(report["werman"], report["livetrack"])
                self.assertEqual(report["frames"], len(self.voice))
                self.assertFalse(list(folder.glob("*.wav")))
                with patch("sys.stderr"), self.assertRaises(SystemExit) as error:
                    compare.main()
                self.assertEqual(error.exception.code, 2)


if __name__ == "__main__":
    unittest.main()
