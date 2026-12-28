# SPDX-License-Identifier: GPL-3.0-or-later
"""Run python -B tests/compare_batch_test.py with the VST3 comparison dependencies."""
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
import compare_batch as batch


class PairedTests(unittest.TestCase):
    def test_equal_vote_for_sentences_with_multiple_microphones(self):
        rows = [("one", {"a": (1, 3)}), ("one", {"a": (1, 5)}), ("two", {"a": (6, 4)})]
        result = batch.summarize(rows)["a"]
        self.assertEqual(result, {"units": 2, "left": 3.5, "right": 4., "delta": .5,
                                  "interval95": [-2., 3.]})
        self.assertEqual(batch.summarize(rows[::-1])["a"], result)

    def test_repeated_measures_preserve_pairing(self):
        rows = [(str(i), {"gain": (i, i - 2), "loss": (0., 0.)}) for i in range(12)]
        out = batch.summarize(rows)
        self.assertEqual(out["gain"]["interval95"], [-2., -2.])
        self.assertEqual(out["loss"]["interval95"], [0., 0.])

    def test_missing_one_microphone_excludes_only_that_metric_and_unit(self):
        rows = [("a", {"x": (1, 5), "y": (0, 1)}), ("a", {"x": (None, 7), "y": (0, 3)}),
                ("b", {"x": (7, 1), "y": (0, 2)})]
        out = batch.summarize(rows)
        self.assertEqual(out["x"], {"units": 1, "left": 7., "right": 1., "delta": -6.,
                                    "interval95": None})
        self.assertEqual(out["y"]["units"], 2)
        self.assertEqual(out["y"]["delta"], 2.)
        self.assertEqual(batch.summarize(rows[:2])["x"], {
            "units": 0, "left": None, "right": None, "delta": None, "interval95": None})

    def test_bad_measurements_cannot_silently_disappear(self):
        for value in (np.nan, np.inf, -np.inf):
            with self.assertRaisesRegex(ValueError, "Non-finite"):
                batch.summarize([("one", {"a": (value, 0)})])

    def test_common_extra_loss_uses_the_paired_frames(self):
        trial = {"overlap": {"extra_voice_drop_pct": 90}}
        report = {"trials": {"a": trial, "b": trial}, "pairs": [
            {"left": "a", "right": "b", "left_extra_pct": 25, "right_extra_pct": 10}]}
        with mock.patch.object(batch, "metrics", return_value={}):
            out = batch.reduce_report(report)
        self.assertEqual(out["a", "b"][batch.COMMON], (25, 10))


class BatchTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.files = {k: self.root / (k + ".vst3") for k in ("livetrack", "candidate", "werman")}
        for k, file in self.files.items():
            file.write_bytes(k.encode())
        self.path = self.root / "cases.csv"
        self.out = self.root / "summary"
        self.title = ",".join(batch.COLUMNS) + "\n"
        rng = np.random.default_rng(381)
        for name in ("my,voice", "voice2", "device", "device2"):
            samples = rng.normal(0, .012, 48121)
            batch.voice.host.sf.write(self.root / (name + ".wav"), samples, 48000, subtype="FLOAT")
        self.first = '비공개,"my,voice.wav",device.wav,16000\n'
        self.second = "second,voice2.wav,device2.wav,48000\n"
        self.path.write_text(self.title + self.first + self.second, encoding="utf-8-sig")
        self.calls = 0

    def render(self, file, x, *, match):
        self.calls += 1
        values = {"model": "LiveTrack RNNoise", "attenuation_limit": "MAX", "mix": "100",
                  "bypass": "Off"}
        if file == self.files["werman"]:
            values = {"mix": "1.00", "vad_threshold": "0.85"}
        meta = {"settings": values, "raw_values": {"mix": 1.}, "latency_samples": 1440}
        if match is not None:
            meta.update(settings=match["settings"], raw_values=match["raw_values"])
        return x * (.8 if meta["settings"]["mix"] == "97" else .6), meta

    def run_cli(self):
        args = ["compare_batch", "--manifest", str(self.path), "--out", str(self.out)]
        for k, p in self.files.items():
            args.extend(["--" + k, str(p)])
        with mock.patch.object(sys, "argv", args), mock.patch.object(batch.voice.host, "render", self.render), \
                contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            batch.main()

    def test_all_comparisons_privacy_and_native_rate(self):
        self.run_cli()
        self.assertEqual(self.calls, 20)
        self.assertEqual({p.name for p in self.out.iterdir()}, {"index.html", "summary.json"})
        text = (self.out / "summary.json").read_text(encoding="utf8")
        result = json.loads(text)
        self.assertEqual(len(result["pairs"]), 10)
        self.assertEqual(result["source_rates"], {"16000": 1, "48000": 1})
        self.assertEqual(result["units"], 2)
        for row in result["pairs"]:
            self.assertEqual(row["metrics"]["8000_12000.mixed_snr_db"]["units"], 1)
            self.assertEqual(row["metrics"]["mixed.overlap_snr_db"]["units"], 2)
        html = (self.out / "index.html").read_text(encoding="utf8")
        for token in ("my,voice", "device.wav", "비공개", str(self.root), "__RESULTS__", "<audio"):
            self.assertNotIn(token, html + text)
        with self.assertRaises(SystemExit):
            self.run_cli()
        self.assertEqual(self.calls, 20)

    def test_repeated_and_inconsistent_inputs(self):
        for last in (self.first, 'other,"my,voice.wav",device2.wav,16000\n',
                     '비공개,"my,voice.wav",device2.wav,48000\n'):
            self.path.write_text(self.title + self.first + last, encoding="utf8")
            with self.assertRaises(SystemExit):
                self.run_cli()
            self.assertFalse(self.out.exists())
        self.assertEqual(self.calls, 0)

    def test_preflight_catches_hot_stem_even_when_the_mix_is_safe(self):
        speech = batch.voice.host.read_mono(self.root / "voice2.wav")
        noise = batch.voice.host.read_mono(self.root / "device2.wav")
        speech[130], noise[130] = -.2, 1.05
        self.assertLess(np.abs(speech + noise).max(), 1.)
        for name, data in (("voice2", speech), ("device2", noise)):
            batch.voice.host.sf.write(self.root / (name + ".wav"), data, 48000, subtype="DOUBLE")
        with mock.patch.object(batch.voice.host, "render", self.render), \
                self.assertRaisesRegex(ValueError, "Recording pair 2: Lower both stems"):
            batch.compare(self.files, self.path)
        with self.assertRaises(SystemExit):
            self.run_cli()
        self.assertEqual(self.calls, 0)
        self.assertFalse(self.out.exists())

    def test_reject_changed_waveform_after_preflight(self):
        original = batch.preflight

        def change(manifest):
            plan = original(manifest)
            audio = self.root / "device.wav"
            data = batch.voice.host.read_mono(audio)
            batch.voice.host.sf.write(audio, data * .9, 48000, subtype="DOUBLE")
            return plan

        with mock.patch.object(batch, "preflight", side_effect=change):
            with self.assertRaisesRegex(ValueError, "Recording pair 1: Input audio changed"):
                batch.compare(self.files, self.path)
        self.assertFalse(self.out.exists())

    def test_reject_drift_between_recordings(self):
        real = batch.voice.analyze

        def drift(*args, **kwargs):
            report, clips = real(*args, **kwargs)
            if self.calls > 10:
                report["trials"]["v1_100"]["settings"]["mix"] = "99"
            return report, clips

        with mock.patch.object(batch.voice, "analyze", side_effect=drift):
            with self.assertRaises(SystemExit):
                self.run_cli()
        self.assertFalse(self.out.exists())

    def test_empty_or_malformed_manifest(self):
        for text in ("", self.title, "unit,voice,noise\n", self.title + "1,v,n,0\n",
                     self.title + "1,v,n\n", self.title + "1,,n,48000\n", self.title + "1,v,n,48000,x\n"):
            self.path.write_text(text)
            with self.assertRaises(SystemExit):
                self.run_cli()
        self.assertEqual(self.calls, 0)

    def test_no_html_interpolation_of_untrusted_strings(self):
        probe = "</script><span>injection</span>"
        batch.write({"units": 1, "recordings": 1, "pairs": [{"left": probe}]}, self.out)
        html = (self.out / "index.html").read_text(encoding="utf8")
        self.assertNotIn(probe, html)
        self.assertIn("\\u003c/script>", html)


if __name__ == "__main__":
    unittest.main()
