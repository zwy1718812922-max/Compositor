"""Verify the native ZIP, installer extraction, checksums and build identity offline."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile


def require(ok, detail):
    if not ok:
        raise RuntimeError(detail)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def verify(folder, extractor):
    native = Path(__file__).resolve().parents[1]
    version = re.search(r"project\(CompositorNative VERSION ([0-9.]+)", (native / "CMakeLists.txt").read_text("utf8")).group(1)
    stem = f"PrismPhotoStudio-{version}-x64-Native"
    installer = folder / (stem + "-Setup.exe")
    portable = folder / (stem + ".zip")
    expected = [digest(f) + "  " + f.name for f in (portable, installer)]
    require((folder / "SHA256SUMS.txt").read_text("ascii").splitlines() == expected, "Invalid release checksums")
    with tempfile.TemporaryDirectory() as scratch, zipfile.ZipFile(portable) as archive:
        target = Path(scratch)
        subprocess.run([extractor, "x", str(installer), "-y", "-o" + scratch], check=True, stdout=subprocess.DEVNULL)
        manifest = target / "payload-manifest.json"
        data = json.loads(manifest.read_text("utf8"))
        require(data["version"] == version, "Unexpected manifest version")
        require(data["executableSHA256"] == digest(native / "build/Release/Release/PrismPhotoStudio.exe") ==
                digest(target / "PrismPhotoStudio.exe"), "Executable differs from tested build")
        files = {f["path"]: f["sha256"] for f in data["files"]}
        files[manifest.name] = digest(manifest)
        require(len(files) == len(data["files"]) + 1, "Duplicate file in manifest")
        require(sorted(archive.namelist()) == sorted("Compositor-Native/" + p for p in files), "Unexpected ZIP members")
        for name, checksum in files.items():
            path = (target / name).resolve()
            require(path.is_relative_to(target.resolve()) and digest(path) == checksum, "Installer mismatch " + name)
            with archive.open("Compositor-Native/" + name) as stream:
                require(hashlib.file_digest(stream, "sha256").hexdigest() == checksum, "ZIP mismatch " + name)
        print(f"Verified Prism {version} installer and ZIP with {len(files)} files")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--extractor", default=shutil.which("7z") or "C:/Program Files/7-Zip/7z.exe")
    args = parser.parse_args()
    verify(args.folder.resolve(), args.extractor)
