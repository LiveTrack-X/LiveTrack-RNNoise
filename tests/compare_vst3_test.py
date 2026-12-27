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


class LiveTrackGate(LiveTrack):
    def __init__(self):
        super().__init__()
        self.parameters["vad_gate"] = Switch("Off", "On", 1.0)


class Werman(Passthrough):
    def __init__(self):
        self.parameters = {
            "vad_threshold": Switch("0.00", "0.85", 1.0),
            "mix": Switch("0.00", "1.00", 1.0),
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

    def test_device_change_separates_voice_damage_from_colored_clean_output(self):
        a, b = self.voice, self.noise
        _, hits = compare.masks(a, b)
        clean = 0.8 * a + 0.13 * b
        change = 0.04 * b
        change[24000:36000] -= 0.6 * a[24000:36000]
        result = compare.device_change_score(a, b, clean + change, clean, hits)
        self.assertEqual(result["valid_frames"], 50)
        self.assertEqual(result["audible_clean_frames"], 50)
        self.assertAlmostEqual(result["device_rms_gain_db"], 20 * np.log10(0.04))
        self.assertAlmostEqual(result["device_p90_gain_db"], 20 * np.log10(0.04))
        self.assertAlmostEqual(result["extra_voice_drop_pct"], 50.0)

    def test_opposite_polarity_hits_do_not_cancel(self):
        a, b = self.voice, self.noise
        _, hits = compare.masks(a, b)
        change = b.copy()
        change[24000:36000] *= -1.0
        result = compare.device_change_score(a, b, a + change, a, hits)
        self.assertAlmostEqual(result["device_rms_gain_db"], 0.0)
        self.assertAlmostEqual(result["device_p90_gain_db"], 0.0)
        self.assertEqual(result["extra_voice_drop_pct"], 0.0)
        self.assertAlmostEqual(result["change_to_voice_db"],
                               compare.level(compare.frames(b)[hits]) - compare.level(compare.frames(a)[hits]))

    def test_device_change_highlights_intermittent_leakage(self):
        a = self.voice
        b = np.tile(self.noise[24000:24480], 100)
        a = a[:len(b)]
        change = b.copy()
        change[:38400] *= 0.01
        hits = np.ones(100, dtype=bool)
        result = compare.device_change_score(a, b, a + change, a, hits)
        self.assertAlmostEqual(result["device_rms_gain_db"], 10 * np.log10(.2 + .8 * .01 ** 2))
        self.assertAlmostEqual(result["device_p90_gain_db"], 0.0)

    def test_device_change_reports_unidentifiable_frames_and_closed_gate(self):
        a, b = self.voice, self.noise.copy()
        mute = np.zeros_like(a)
        hits = np.ones(100, dtype=bool)
        b[24000:36000] = a[24000:36000]
        result = compare.device_change_score(a, b, mute, mute, hits)
        self.assertEqual(result["valid_frames"], 25)
        self.assertEqual(result["skipped_frames"], 75)
        self.assertEqual(result["audible_clean_frames"], 0)
        self.assertIsNone(result["extra_voice_drop_pct"])
        empty = compare.device_change_score(a, a, mute, mute, hits)
        self.assertEqual(empty["valid_frames"], 0)
        self.assertIsNone(empty["device_rms_gain_db"])
        self.assertIsNone(empty["device_p90_gain_db"])
        json.dumps(empty, allow_nan=False)
        with self.assertRaises(ValueError):
            compare.device_change_score(a, b, mute, mute, ~hits)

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

    def test_wet_controls_read_back_exactly(self):
        for params in (dict(wet="livetrack"), dict(wet="livetrack", original=True)):
            with patch.object(compare.pedalboard, "load_plugin", return_value=LiveTrackGate()):
                _, meta = compare.render(Path("live.vst3"), self.voice, **params)
                self.assertEqual(meta["settings"], {
                    "model": "Original" if params.get("original") else "LiveTrack RNNoise",
                    "vad_gate": "Off", "mix": "100", "attenuation_limit": "MAX",
                })
        with patch.object(compare.pedalboard, "load_plugin", return_value=Werman()):
            _, meta = compare.render(Path("w.vst3"), self.voice, wet="werman")
            self.assertEqual(meta["settings"], {"mix": "1.00", "vad_threshold": "0.00"})

    def test_reject_unsupported_wet_controls(self):
        for fake, mode in ((LiveTrack(), "livetrack"), (LiveTrackGate(), "werman"),
                           (Werman(), "livetrack"), (Werman(), "unknown")):
            with patch.object(compare.pedalboard, "load_plugin", return_value=fake), self.assertRaises(ValueError):
                compare.render(Path("fixture.vst3"), self.voice, wet=mode)

    def test_clean_voice_keeps_muted_parts_in_denominator(self):
        active, _ = compare.masks(self.voice, self.noise)
        out = self.voice.copy()
        out[:12 * compare.HOP] *= 0.5
        out[88 * compare.HOP:] = 0
        result = compare.clean_score(self.voice, out, active)
        self.assertAlmostEqual(result["onset_gain_db"], -6.020599913)
        self.assertLess(result["tail_gain_db"], -120)
        self.assertEqual(result["loss_over_12_db_pct"], 12.0)
        self.assertEqual(result["band_12000_16000_hz"]["frames_10ms"], 100)
        self.assertTrue(np.isfinite(result["band_12000_16000_hz"]["snr_db"]))

    def test_clean_voice_does_not_invent_missing_band_scores(self):
        tone = np.sin(2 * np.pi * 400 * np.arange(48000) / 48000) * 0.05
        result = compare.clean_score(tone, tone, np.ones(100, dtype=bool))
        for band in ("band_8000_12000_hz", "band_12000_16000_hz"):
            self.assertLess(result[band]["frames_10ms"], 10)
            self.assertIsNone(result[band]["snr_db"])
            self.assertIsNone(result[band]["gain_db"])

    def test_candidate_must_accept_identical_controls(self):
        with patch.object(compare.pedalboard, "load_plugin", return_value=LiveTrackGate()):
            _, meta = compare.render(Path("local.vst3"), self.voice)
        bad_scale = LiveTrackGate()
        bad_scale.parameters["mix"] = Switch("90", "100", 1.0)
        for wrong in (Werman(), LiveTrack(), bad_scale):
            with patch.object(compare.pedalboard, "load_plugin", return_value=wrong), self.assertRaises(ValueError):
                compare.render(Path("trial.vst3"), self.voice, match=meta)

    def test_candidate_and_clean_wet_passes_use_fresh_instances(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name, x in (("voice", self.voice), ("noise", self.noise)):
                sf.write(root / (name + ".wav"), x, 48000, subtype="FLOAT")
            folder = root / "result"
            args = ["compare_vst3.py", "--werman", "a.vst3", "--livetrack", "b.vst3",
                    "--candidate", "c.vst3", "--wet", "--controls", "--clean", "--audio",
                    "--voice", str(root / "voice.wav"), "--noise", str(root / "noise.wav"),
                    "--out", str(folder)]
            loaded = []

            def instance(file):
                loaded.append(Path(file).name)
                if loaded[-1] == "a.vst3":
                    return Werman()
                plugin = LiveTrackGate()
                if loaded[-1] == "c.vst3":
                    plugin.parameters["attenuation_limit"].raw_value = 1.0
                return plugin

            with patch.object(compare.pedalboard, "load_plugin", side_effect=instance), \
                    patch.object(sys, "argv", args), patch("builtins.print"):
                compare.main()
            self.assertEqual([loaded.count(k + ".vst3") for k in "abc"], [4, 12, 6])
            report = json.loads((folder / "report.json").read_text())
            self.assertEqual(len(report["clean"]), 11)
            self.assertEqual(report["candidate_minus_livetrack_db"]["overlap_snr_db"], 0.0)
            self.assertEqual(report["candidate"]["settings"]["attenuation_limit"], "MAX")
            self.assertEqual(report["candidate_matched"]["settings"]["attenuation_limit"], "30.0 dB")
            self.assertEqual(report["candidate_matched"]["raw_values"], report["livetrack"]["raw_values"])
            self.assertEqual(report["candidate_wet"]["settings"], report["livetrack_wet"]["settings"])
            self.assertEqual(report["candidate_wet_minus_livetrack_wet_db"]["overlap_snr_db"], 0.0)
            self.assertEqual(report["candidate_matched_minus_livetrack_db"]["overlap_snr_db"], 0.0)
            self.assertEqual(report["candidate_minus_candidate_matched_db"]["overlap_snr_db"], 0.0)
            self.assertEqual(report["livetrack_wet_minus_werman_wet_db"]["overlap_snr_db"], 0.0)
            self.assertEqual(set(report["device_change"]), set(report["clean"]))
            self.assertAlmostEqual(report["device_change"]["livetrack"]["device_rms_gain_db"], 0.0, places=5)
            self.assertEqual(report["device_change"]["candidate_wet"]["valid_frames"], 50)
            self.assertEqual(len(list(folder.glob("*.wav"))), 24)
            self.assertEqual(report["livetrack"]["settings"]["vad_gate"], "On")
            self.assertEqual(report["original_wet"]["settings"]["vad_gate"], "Off")
            clean, rate = sf.read(folder / "candidate_clean.wav", dtype="float32")
            self.assertEqual(rate, 48000)
            np.testing.assert_array_equal(clean, self.voice.astype("float32"))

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
                self.assertNotIn("device_change", report)
                self.assertFalse(list(folder.glob("*.wav")))
                with patch("sys.stderr"), self.assertRaises(SystemExit) as error:
                    compare.main()
                self.assertEqual(error.exception.code, 2)


if __name__ == "__main__":
    unittest.main()
