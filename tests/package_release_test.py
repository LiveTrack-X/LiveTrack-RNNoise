# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline release layout tests. No audio device, SDK or compiler needed."""
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import package_release as pack
import verify_release as verify


class ReleaseLayout(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.products = self.base / "build/LiveTrackRNNoise_artefacts/Release"
        self.output = self.base / "dist"
        self.source = self.base / "source"
        for name in ("CMakeLists.txt", "Presets/Default.vstpreset", "LICENSE", "THIRD_PARTY_NOTICES.md",
                     "thirdparty/FST/LICENSE", "README.md"):
            path = self.source / name
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes((verify.ROOT / name).read_bytes())
        (self.source / "models").mkdir()
        (self.source / "models/livetrack_rnnoise_model.bin").write_bytes(b"test weights")
        switch = patch.object(verify, "ROOT", self.source)
        switch.start()
        self.addCleanup(switch.stop)
        cid = (self.source / "Presets/Default.vstpreset").read_bytes()[8:40].decode("ascii")
        self.info = f'{{"Version":"{verify.version()}","CID":"{cid}",}}'.encode()
        self.files = {"VST/LiveTrack RNNoise.dll": b"test weights vst2",
                      "Standalone/LiveTrack RNNoise.exe": b"test weights exe",
                      verify.MODULE_INFO: self.info,
                      verify.BINARIES["windows"][0]: b"test weights vst3"}
        for name, data in self.files.items():
            path = self.products / name
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(data)

    def package(self):
        return pack.package(self.base / "build", self.output, "windows")

    def test_only_three_windows_products(self):
        for extra in ("VST/LiveTrack RNNoise.lib", "VST/LiveTrack RNNoise.exp", "README.md",
                      "VST3/LiveTrack RNNoise.vst3/Contents/debug.pdb", "Standalone/extra.vstpreset"):
            (self.products / extra).write_bytes(b"not for distribution")
        with ZipFile(self.package()) as archive:
            self.assertEqual(set(archive.namelist()), {
                "EXE/LiveTrack RNNoise.exe", "VST2/LiveTrack RNNoise.dll",
                "VST3/LiveTrack RNNoise.vst3/Contents/x86_64-win/LiveTrack RNNoise.vst3",
                "VST3/LiveTrack RNNoise.vst3/Contents/Resources/moduleinfo.json",
                "VST3/LiveTrack RNNoise.vst3/Contents/Resources/LICENSES.txt"})
            text = archive.read(verify.notices_path("windows")).decode()
            for credit in ("GNU GENERAL PUBLIC LICENSE", "Xiph.Org", "AI 허브", "FST", "VocalSet"):
                self.assertIn(credit, text)

    def test_reject_unexpected_files_on_download(self):
        for extra in ("README.md", "VST2/test.lib", "VST3/other.vstpreset", "../debug.txt"):
            with self.subTest(name=extra):
                archive = self.package()
                with ZipFile(archive, "a") as modified:
                    modified.writestr(extra, b"unexpected")
                with self.assertRaisesRegex(ValueError, "unexpected"):
                    verify.check(archive, "windows")

    def test_broken_build_cannot_replace_good_package(self):
        archive = self.package()
        good = archive.read_bytes()
        for name, data in (("VST/LiveTrack RNNoise.dll", b"wrong model"),
                           (verify.MODULE_INFO, self.info.replace(verify.version().encode(), b"0.0")),
                           (verify.MODULE_INFO, self.info.replace(b'"CID"', b'"other"')),
                           ("Standalone/LiveTrack RNNoise.exe", None)):
            path = self.products / name
            if data is None:
                path.unlink()
            else:
                path.write_bytes(data)
            with self.subTest(name=name), self.assertRaises(ValueError):
                self.package()
            self.assertEqual(archive.read_bytes(), good)
            path.write_bytes(self.files[name])

    def test_tag_must_match(self):
        with patch.dict(os.environ, GITHUB_REF_TYPE="tag", GITHUB_REF_NAME="v9.9.9-invalid"), \
                patch.object(sys, "argv", ["package_release"]), self.assertRaisesRegex(ValueError, "tag"):
            pack.main()


class ReleaseDocuments(unittest.TestCase):
    def test_release_links_and_single_restore_file(self):
        verify.check_release_links()
        self.assertEqual(list((verify.ROOT / "Presets").glob("*.vstpreset")),
                         [verify.ROOT / "Presets/Default.vstpreset"])


if __name__ == "__main__":
    unittest.main()
