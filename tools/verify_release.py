"""Check the three release archives without installing or running their contents."""
import argparse
import hashlib
import re
from pathlib import Path, PurePosixPath
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
VST3 = "LiveTrack RNNoise.vst3/Contents/"
BINARIES = {
    "windows": [VST3 + "x86_64-win/LiveTrack RNNoise.vst3",
                "LiveTrack RNNoise.dll", "LiveTrack RNNoise.exe"],
    "linux": [VST3 + "x86_64-linux/LiveTrack RNNoise.so",
              "libLiveTrack RNNoise.so", "LiveTrack RNNoise"],
    "macos": [f"LiveTrack RNNoise.{extension}/Contents/MacOS/LiveTrack RNNoise"
              for extension in ("vst3", "vst", "component", "app")],
}


def check(archive, binaries, version, model, presets):
    with ZipFile(archive) as package:
        members = {}
        for item in package.infolist():
            if item.is_dir():
                continue
            path = PurePosixPath(item.filename)
            name = path.as_posix()
            if path.is_absolute() or ".." in path.parts or name in members:
                raise ValueError(f"{archive.name}: invalid or duplicate path {name}")
            members[name] = item
        bad = package.testzip()
        if bad is not None:
            raise ValueError(f"{archive.name}: CRC error in {bad}")
        for name in ("LICENSE", "THIRD_PARTY_NOTICES.md", "thirdparty/FST/LICENSE",
                     "README.md", "RELEASE_NOTES.md", "docs/USER_GUIDE.ko.md"):
            if not members[name].file_size:
                raise ValueError(f"{archive.name}: empty {name}")
        for name in binaries:
            if model not in package.read(members[name]):
                raise ValueError(f"{archive.name}: missing LiveTrack weights in {name}")
        info = package.read(members[VST3 + "Resources/moduleinfo.json"]).decode("utf-8-sig")
        # JUCE module info can contain trailing commas.
        if not re.search(r'"Version"\s*:\s*"' + re.escape(version) + '"', info):
            raise ValueError(f"{archive.name}: incorrect VST3 version")
        ids = re.findall(r'"CID"\s*:\s*"([0-9A-Fa-f]{32})"', info)
        if {n for n in members if n.endswith(".vstpreset")} != set(presets):
            raise ValueError(f"{archive.name}: preset list differs from source")
        for name, data in presets.items():
            if data[8:40].decode("ascii") not in ids or package.read(members[name]) != data:
                raise ValueError(f"{archive.name}: incompatible preset {name}")
    print(f"{archive.name} passed for {len(binaries)} binaries and {len(presets)} presets")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="Directory containing the three OS ZIPs")
    folder = parser.parse_args().directory
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    version = re.search(r"project\(LiveTrackRNNoise VERSION ([0-9.]+) ", cmake).group(1)
    model = (ROOT / "models/livetrack_rnnoise_model.bin").read_bytes()
    presets = {path.relative_to(ROOT).as_posix(): path.read_bytes()
               for path in (ROOT / "Presets").glob("*.vstpreset")}
    if not model or not presets:
        raise ValueError("Missing source weights or presets")
    print("LiveTrack model SHA-256", hashlib.sha256(model).hexdigest())
    for system, binaries in BINARIES.items():
        archive = folder / f"LiveTrackRNNoise-v{version}-{system}.zip"
        check(archive, binaries, version, model, presets)


if __name__ == "__main__":
    main()
