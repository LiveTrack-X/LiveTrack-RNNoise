# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the three installation ZIPs without installing or running their contents."""
import argparse
import hashlib
import re
import stat
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
VST3 = "VST3/LiveTrack RNNoise.vst3/Contents/"
MODULE_INFO = VST3 + "Resources/moduleinfo.json"
BINARIES = {
    "windows": [VST3 + "x86_64-win/LiveTrack RNNoise.vst3",
                "VST2/LiveTrack RNNoise.dll", "EXE/LiveTrack RNNoise.exe"],
    "linux": [VST3 + "x86_64-linux/LiveTrack RNNoise.so",
              "VST2/libLiveTrack RNNoise.so", "Standalone/LiveTrack RNNoise"],
    "macos": [f"{folder}/LiveTrack RNNoise.{ext}/Contents/MacOS/LiveTrack RNNoise"
              for folder, ext in (("VST3", "vst3"), ("VST2", "vst"),
                                  ("AU", "component"), ("Standalone", "app"))],
}


def version():
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    return re.search(r"project\(LiveTrackRNNoise VERSION (\d+\.\d+\.\d+) ", cmake).group(1)


def archive_name(system):
    return f"LiveTrackRNNoise-v{version()}-{system}.zip"


def notices_path(system):
    # Never edit a signed macOS bundle after the build.
    return "VST3/LICENSES.txt" if system == "macos" else VST3 + "Resources/LICENSES.txt"


def notices():
    def read(path):
        return (ROOT / path).read_text(encoding="utf-8").strip()

    source = f"https://github.com/LiveTrack-X/LiveTrack-RNNoise/tree/v{version()}"
    datasets = read("README.md").partition("\n## Training datasets\n")[2].split("\n## ", 1)[0]
    if not datasets.strip():
        raise ValueError("Missing training data credits in README.md")
    parts = [f"LiveTrack RNNoise {version()}\nSource code and documentation\n{source}",
             "LiveTrack RNNoise (GPL-3.0)\n" + read("LICENSE"),
             read("THIRD_PARTY_NOTICES.md"),
             "FST (thirdparty/FST/LICENSE)\n" + read("thirdparty/FST/LICENSE"),
             "Training datasets\n" + datasets.strip()]
    return ("\n\n".join(parts) + "\n").encode("utf-8")


def expected_files(system):
    required = set(BINARIES[system]) | {MODULE_INFO, notices_path(system)}
    optional = set()
    if system == "macos":
        for binary in BINARIES[system]:
            contents = binary.split("MacOS/")[0]
            required.update({contents + "Info.plist", contents + "PkgInfo"})
            optional.add(contents + "_CodeSignature/CodeResources")
        required.add("Standalone/LiveTrack RNNoise.app/Contents/Resources/RecentFilesMenuTemplate.nib")
    return required, optional


def check(archive, system):
    required, optional = expected_files(system)
    model = (ROOT / "models/livetrack_rnnoise_model.bin").read_bytes()
    if not model:
        raise ValueError("Empty LiveTrack weights")
    with ZipFile(archive) as package:
        names = set()
        for item in package.infolist():
            name = item.filename
            mode = item.external_attr >> 16
            if (name in names or name not in required | optional or not item.file_size
                    or stat.S_IFMT(mode) not in (0, stat.S_IFREG)):
                raise ValueError(f"{archive.name}: unexpected, duplicate or invalid file {name}")
            if system != "windows" and name in BINARIES[system] and not mode & stat.S_IXUSR:
                raise ValueError(f"{archive.name}: executable permission missing for {name}")
            names.add(name)
        missing = required - names
        if missing:
            raise ValueError(f"{archive.name}: missing files {sorted(missing)}")
        bad = package.testzip()
        if bad:
            raise ValueError(f"{archive.name}: CRC error in {bad}")
        if package.read(notices_path(system)) != notices():
            raise ValueError(f"{archive.name}: license or credit text differs from source")
        for name in BINARIES[system]:
            if model not in package.read(name):
                raise ValueError(f"{archive.name}: missing LiveTrack weights in {name}")
        info = package.read(MODULE_INFO).decode("utf-8-sig")
        # JUCE module info can contain trailing commas.
        if set(re.findall(r'"Version"\s*:\s*"([^"]+)"', info)) != {version()}:
            raise ValueError(f"{archive.name}: incorrect VST3 version")
        ids = re.findall(r'"CID"\s*:\s*"([0-9A-Fa-f]{32})"', info)
        preset = (ROOT / "Presets/Default.vstpreset").read_bytes()
        if not ids or preset[:4] != b"VST3" or preset[8:40].decode("ascii") != ids[0]:
            raise ValueError(f"{archive.name}: incompatible Default preset")
    print(f"{system} passed for {len(BINARIES[system])} binaries and the separate Default preset")


def check_release_links():
    tag = f"v{version()}"
    files = [archive_name(system) for system in BINARIES] + ["SHA256SUMS.txt"]
    for name in ("README.md", "RELEASE_NOTES.md", "docs/USER_GUIDE.ko.md",
                 "docs/BUILD_AND_RELEASE.ko.md"):
        doc = (ROOT / name).read_text(encoding="utf-8")
        for filename in files:
            if f"/releases/download/{tag}/{filename})" not in doc:
                raise ValueError(f"{name}: missing release link to {filename}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="Directory containing the three OS ZIPs")
    folder = parser.parse_args().directory
    check_release_links()
    model = (ROOT / "models/livetrack_rnnoise_model.bin").read_bytes()
    print("LiveTrack model SHA-256", hashlib.sha256(model).hexdigest())
    for system in BINARIES:
        check(folder / archive_name(system), system)


if __name__ == "__main__":
    main()
