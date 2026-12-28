# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline tests of voice-only measurements and local export. No device access."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import compare_phrases as ph


class PhraseTests(unittest.TestCase):
    def setUp(self):
        h = ph.HOP
        self.x = np.zeros(203*h + 39)
        self.x[10*h:70*h] = .15
        self.x[90*h:100*h] = -.03
        self.x[100*h:120*h] = -.04
        self.files = {"livetrack": Path("private-source/V1"), "candidate": Path("C"), "werman": Path("W")}

    @staticmethod
    def render(file, x, *, match=None):
        state = {"settings": ph.gate.DEFAULTS, "raw_values": {"mix": 1., "vad_gate": 1.}}
        y = x.copy()
        if match is not None:
            state = match
        elif file.name == "W":
            state = {"settings": {"vad_threshold": "0.85", "mix": "1.00", "bypass": "Off",
                                  "vad_grace_period_10ms_per_unit": "20"},
                     "raw_values": {"vad_threshold": .85, "mix": 1.}}
        if state["settings"].get("vad_gate") == "On":
            y[10*ph.HOP:13*ph.HOP] = 0
        else:
            y[119*ph.HOP:120*ph.HOP] = 0
        return y, {**state, "latency_samples": 1440}

    def test_boundaries_and_quiet_ties(self):
        masks, info = ph.sections(self.x)
        self.assertEqual(info["trailing_samples_omitted"], 39)
        self.assertEqual(info["phrases"], 2)
        self.assertEqual(info["frames"], dict(first=12, last=12, quiet=30, active=90))
        np.testing.assert_array_equal(np.flatnonzero(masks["first"]), np.r_[10:16, 90:96])
        np.testing.assert_array_equal(np.flatnonzero(masks["last"]), np.r_[64:70, 114:120])
        self.x[89*ph.HOP:90*ph.HOP] = .08
        self.assertEqual(ph.sections(self.x)[1]["phrases"], 1)

    def test_count_only_active_frames_and_allow_short_phrases(self):
        h = ph.HOP
        x = np.zeros_like(self.x)
        x[2*h:4*h] = .12
        x[5*h:6*h] = .15
        x[202*h:] = .15
        masks, info = ph.sections(x)
        self.assertEqual(info["phrases"], 2)
        self.assertEqual(info["frames"]["first"], 4)
        self.assertEqual(info["frames"]["last"], 4)
        self.assertFalse(masks["first"][4])
        self.assertFalse(masks["last"][4])
        self.assertTrue(masks["last"][202])

    def test_signed_projection_and_perfect_reconstruction(self):
        masks, _ = ph.sections(self.x)
        y = self.x.copy()
        y[:16*ph.HOP] *= -1
        y[117*ph.HOP:120*ph.HOP] = 0
        scores, lost = ph.measure(self.x, y, masks)
        self.assertEqual(scores["first"]["below_6db_pct"], 50.)
        self.assertEqual(scores["last"]["below_6db_pct"], 25.)
        self.assertEqual(int(lost.sum()), 9)
        same, lost = ph.measure(self.x, self.x, masks)
        self.assertIsNone(same["active"]["snr_db"])
        self.assertFalse(lost.any())
        self.assertFalse(ph.measure(self.x, self.x * .502, masks)[1].any())
        self.assertEqual(ph.measure(self.x, self.x * .501, masks)[1].sum(), 90)

    def test_sensitivity_reselects_windows_without_changing_the_audio(self):
        x = self.x.copy()
        h = ph.HOP
        # A separate 80 ms offset and clean alternating samples.
        x[:] = 0
        x[2*h:10*h] = .16
        x[34*h:98*h] = np.tile([.1, -.1], 32*h)
        original = x.copy()
        with mock.patch.object(ph.host, "render", self.render):
            report, clips = ph.compare(self.files, x, audio=True)
        np.testing.assert_array_equal(original, x)
        np.testing.assert_array_equal(clips["input"], x)
        self.assertEqual(report["windows"]["phrases"], 2)
        self.assertEqual(report["centered_windows"]["phrases"], 1)
        self.assertEqual(report["centered_windows"]["trailing_samples_omitted"], 39)
        self.assertEqual(report["offset_dominated_frames"]["first"], 6)
        self.assertEqual(report["offset_dominated_frames"]["active"], 8)
        self.assertEqual(report["trials"]["v1_100"]["centered_scores"]["first"]["below_6db_pct"], 0.)
        self.assertIn("centered_scores", ph.table(report))
        self.assertIn('"check":{"count":1', ph.render_page(report, clips))
        report["trials"]["v1_100"]["centered_scores"]["first"]["below_6db_pct"] = 90.
        with self.assertRaisesRegex(ValueError, "changed"):
            ph.render_page(report, clips)

    def test_no_active_signal_after_centering(self):
        with mock.patch.object(ph.host, "render", self.render):
            report, clips = ph.compare(self.files, self.x, audio=True)
        self.assertIsNone(report["centered_windows"])
        self.assertIsNone(report["trials"]["v1_97"]["centered_scores"])
        self.assertIn('"check":null', ph.render_page(report, clips))

    def test_invalid_input_or_output(self):
        for x in (self.x[:ph.RATE-1], self.x[:, None], self.x * 0., self.x * 7., self.x * np.nan):
            with self.assertRaises(ValueError):
                ph.sections(x)
        masks, _ = ph.sections(self.x)
        for y in (self.x[:-1], self.x * np.nan):
            with self.assertRaises(ValueError):
                ph.measure(self.x, y, masks)

    def test_distinct_files_and_changes(self):
        with self.assertRaisesRegex(ValueError, "distinct"):
            ph.compare(dict(self.files, candidate=self.files["livetrack"]), self.x)
        with mock.patch.object(ph.host, "file_identity", return_value="same"):
            with self.assertRaisesRegex(ValueError, "distinct"):
                ph.compare(self.files, self.x)
        with mock.patch.object(ph.host, "render", self.render), \
                mock.patch.object(ph.host, "file_identity", side_effect=["a", "b"]):
            with self.assertRaisesRegex(ValueError, "changed"):
                ph.compare({"livetrack": Path("V1")}, self.x)

    def test_settings_and_gate_effect(self):
        with mock.patch.object(ph.host, "render", self.render):
            r, files = ph.compare(self.files, self.x)
        self.assertFalse(files)
        self.assertEqual(tuple(r["trials"]), ph.CONDITIONS)
        for p in ("v1", "candidate"):
            self.assertEqual(r["trials"][p + "_97"]["settings"]["mix"], "97")
            self.assertEqual(r["trials"][p + "_open"]["settings"]["mix"], "100")
            self.assertEqual(r["trials"][p + "_open"]["raw_values"]["vad_gate"], 0.)
            self.assertEqual(r["gate_effect"][p]["active"],
                             dict(only_with_gate=3, only_without_gate=1, both=0))
            self.assertEqual(r["gate_effect"][p]["last"]["only_without_gate"], 1)
            self.assertEqual(r["trials"][p + "_100"]["scores"]["first"]["below_6db_pct"], 25.)

    def test_voice_trials_preserve_the_startup_choice(self):
        def render(file, x, *, match=None):
            y, state = self.render(file, x, match=match)
            if file.name == "V1" and match is None:
                state["settings"] = dict(state["settings"], channel_mode="Stereo", mono_source="Average",
                                         startup="Soft (1 ms)", startup_on_signal="Off")
                state["raw_values"] = dict(state["raw_values"], channel_mode=0., mono_source=0.,
                                           startup=.5, startup_on_signal=0.)
            return y, state

        with mock.patch.object(ph.host, "render", render):
            result, _ = ph.compare(self.files, self.x)
        for key, row in result["trials"].items():
            if key != "werman":
                self.assertEqual(row["settings"]["startup"], "Soft (1 ms)")
                self.assertEqual(row["raw_values"]["startup"], .5)
                self.assertEqual(row["raw_values"]["startup_on_signal"], 0.)
                self.assertEqual(row["settings"]["startup_on_signal"], "Off")
                self.assertEqual(row["settings"]["channel_mode"], "Stereo")

    def test_defaults_must_match_and_werman_must_be_independent(self):
        with mock.patch.object(ph.host, "render", self.render):
            with self.assertRaisesRegex(ValueError, "fresh"):
                ph.compare({"livetrack": Path("W")}, self.x)
            with self.assertRaisesRegex(ValueError, "werman"):
                ph.compare(dict(self.files, werman=Path("Unexpected")), self.x)
        with mock.patch.object(ph.host, "render", lambda f, x, **kw: self.render(f, x)):
            with self.assertRaisesRegex(ValueError, "matched"):
                ph.compare(self.files, self.x)

    def test_private_aggregate_is_the_default(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(ph.host, "render", self.render):
            folder = Path(tmp) / "output"
            report, files = ph.compare(self.files, self.x)
            ph.save(folder, report, files)
            out = folder / "report.json"
            self.assertEqual(list(folder.iterdir()), [out])
            text = out.read_text(encoding="utf8")
            self.assertNotIn("private-source", text)
            self.assertNotIn("listening_gain", json.loads(text))
            self.assertIn("v1_100", ph.table(report))
            with self.assertRaises(FileExistsError):
                ph.save(folder, report, files)
            self.assertEqual(out.read_text(encoding="utf8"), text)

    def test_explicit_audio_uses_common_attenuation_and_private_template(self):
        def loud(file, x, **kw):
            y, state = self.render(file, x, **kw)
            return y * (8 if file.name == "C" else 1), state

        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(ph.host, "render", loud):
            folder = Path(tmp) / "output"
            report, files = ph.compare(self.files, self.x, audio=True)
            ph.save(folder, report, files)
            page = (folder / "index.html").read_text(encoding="utf8")
            for value in ("private-source", "__PHRASE_DATA__", "autoplay", "https://"):
                self.assertNotIn(value, page)
            self.assertIn("default-src 'none'", page)
            self.assertIn("candidate_100", page)
            self.assertAlmostEqual(report["listening_gain"], .98 / 1.2)
            self.assertEqual(len(list(folder.glob("*.wav"))), 8)
            for name, x in files.items():
                path = folder / (name + ".wav")
                self.assertEqual(ph.host.sf.info(path).subtype, "PCM_24")
                y = ph.host.read_mono(path)
                np.testing.assert_allclose(y, x * report["listening_gain"], rtol=0, atol=1.01 / 2**23)

    def test_reject_inconsistent_audio_before_writing(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(ph.host, "render", self.render):
            out = Path(tmp) / "output"
            report, files = ph.compare(self.files, self.x, audio=True)
            with self.assertRaisesRegex(ValueError, "playback"):
                ph.save(out, dict(report, listening_gain=.4), files)
            with self.assertRaisesRegex(ValueError, "changed"):
                ph.save(out, report, dict(files, v1_100=-files["v1_100"]))
            with self.assertRaisesRegex(ValueError, "match"):
                ph.save(out, report, dict(files, extra=self.x))
            self.assertFalse(out.exists())


if __name__ == "__main__":
    unittest.main()
