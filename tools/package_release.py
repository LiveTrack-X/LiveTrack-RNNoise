# SPDX-License-Identifier: GPL-3.0-or-later
"""Package only the host-facing products of a Release build, separately from build/."""
import argparse
import os
import sys
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

from verify_release import ROOT, archive_name, check, expected_files, notices, notices_path, version

SYSTEM = {"win32": "windows", "darwin": "macos", "linux": "linux"}
JUCE_FORMAT = {"EXE": "Standalone", "VST2": "VST"}


def package(build, output, system):
    products = build / "LiveTrackRNNoise_artefacts"
    if (products / "Release").is_dir():
        products /= "Release"
    required, optional = expected_files(system)
    output.mkdir(parents=True, exist_ok=True)
    archive = output / archive_name(system)
    # An incomplete build must never replace a previously verified ZIP.
    with tempfile.TemporaryDirectory(dir=output) as temp:
        candidate = Path(temp) / archive.name
        with ZipFile(candidate, "w", compression=ZIP_DEFLATED) as zipped:
            for name in sorted(required | optional):
                if name == notices_path(system):
                    zipped.writestr(name, notices())
                    continue
                folder, relative = name.split("/", 1)
                path = products / JUCE_FORMAT.get(folder, folder) / relative
                if name in optional and not path.exists():
                    continue
                if not path.is_file() or not path.resolve().is_relative_to(products.resolve()):
                    raise ValueError(f"Missing or invalid build product: {path}")
                zipped.write(path, name)
        check(candidate, system)
        candidate.replace(archive)
    return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build")
    parser.add_argument("--output-dir", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    if os.getenv("GITHUB_REF_TYPE") == "tag" and os.getenv("GITHUB_REF_NAME") != f"v{version()}":
        raise ValueError("Release tag must match the CMake version")
    archive = package(args.build_dir, args.output_dir, SYSTEM[sys.platform])
    print(archive)
    if "GITHUB_OUTPUT" in os.environ:
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            print(f"name={archive.stem}", file=output)
            print(f"file={archive.name}", file=output)


if __name__ == "__main__":
    main()
