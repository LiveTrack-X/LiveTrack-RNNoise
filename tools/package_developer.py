# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the standalone V1 developer ZIP from a local RNNoise v0.2 tarball."""
import argparse
import hashlib
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from verify_release import ROOT, version


def package(upstream, output):
    name = f"LiveTrackRNNoise-v{version()}-developer"
    cmake = (ROOT / "developer/CMakeLists.txt").read_text(encoding="utf-8")
    if f"project(LiveTrackV1 VERSION {version()} " not in cmake:
        raise ValueError("Review developer kit for this release before packaging")

    def read(path):
        return (ROOT / path).read_text(encoding="utf-8")

    def section(text, heading):
        result = text.partition("\n## " + heading + "\n")[2].split("\n## ", 1)[0]
        if not result.strip():
            raise ValueError("Missing section: " + heading)
        return ("# " + heading + "\n\n" + result.strip() + "\n").encode()

    model = "models/livetrack_rnnoise_model.bin"
    source = "vendor/rnnoise-0.2.tar.gz"
    files = {
        "CMakeLists.txt": cmake.encode(),
        "README.md": read("developer/README.md").encode(),
        model: (ROOT / model).read_bytes(),
        source: upstream.read_bytes(),
        "TRAINING_DATASETS.md": section(read("README.md"), "Training datasets"),
        "RNNOISE_NOTICES.md": section(read("THIRD_PARTY_NOTICES.md"), "RNNoise"),
    }
    for path in ("LICENSE", "examples/v1_smoke.cpp", "cmake/RnnoiseGainFloorPatch.cmake",
                 "cmake/rnnoise-shim/os_support.h"):
        files[path] = read(path).encode()
    hashes = {path: hashlib.sha256(data).hexdigest() for path, data in files.items()}
    for path in (model, source):
        if hashes[path] not in cmake:
            raise ValueError(f"Unexpected SHA-256: {path}")
    files["SHA256SUMS.txt"] = "".join(
        f"{hashes[path]}  {path}\n" for path in sorted(hashes)
    ).encode()
    output.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=output) as temp:
        candidate = Path(temp) / (name + ".zip")
        with ZipFile(candidate, "w") as z:
            for path, data in sorted(files.items()):
                entry = ZipInfo(f"{name}/{path}")
                entry.create_system = 3
                entry.external_attr = 0o100644 << 16
                z.writestr(entry, data, compress_type=ZIP_DEFLATED, compresslevel=9)
        with ZipFile(candidate) as z:
            for path, data in files.items():
                if not data or z.read(f"{name}/{path}") != data:
                    raise ValueError(f"ZIP content mismatch: {path}")
        return candidate.replace(output / candidate.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tarball", type=Path, help="Original rnnoise-0.2.tar.gz")
    parser.add_argument("--output-dir", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    archive = package(args.tarball, args.output_dir)
    print(hashlib.sha256(archive.read_bytes()).hexdigest(), archive.name)
