# SPDX-License-Identifier: AGPL-3.0-only
"""Package only the verified install, never the build tree. No publication here."""
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import zipfile


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def package(platform, stage, out):
    suffix = {"windows-x86_64": "dll", "linux-x86_64": "so"}[platform]
    project = Path(__file__).resolve().parents[1] / "CMakeLists.txt"
    version, = re.findall(r"^project\(Neptunia VERSION (\S+) LANGUAGES CXX\)$",
                          project.read_text(encoding="utf-8"), flags=re.M)
    number = r"(?:0|[1-9][0-9]*)"
    require(re.fullmatch(rf"{number}\.{number}\.{number}", version), "Invalid project version")
    event = os.getenv("GITHUB_EVENT_NAME")
    if event:
        expected = {"push": f"refs/tags/v{version}", "workflow_dispatch": "refs/heads/main"}
        require(event in expected and os.getenv("GITHUB_REF") == expected[event],
                "Push the tag matching PROJECT_VERSION or run manually on main")

    root = stage / "Neptunia.ayplug"
    pin = stage / "Neptunia.ayplug.sha256"
    require(not stage.is_symlink() and root.is_dir() and not root.is_symlink() and
            pin.is_file() and not pin.is_symlink(), "Invalid installation")
    module = f"Neptunia.{suffix}"
    required = {module, "manifest.json", "NOTICE", "LICENSE", "LICENSES/GPL-3.0-only.txt"}
    files = {}
    for item in root.rglob("*"):
        path = item.relative_to(root).as_posix()
        require(not item.is_symlink(), "Links are not supported")
        if item.is_dir():
            require(path == "LICENSES", "Unexpected directory")
            continue
        require(path in required and item.is_file() and 0 < item.stat().st_size <= 32 * 1024**2,
                f"Unexpected or empty file: {path}")
        files[path] = item.read_bytes()
    require(set(files) == required, "Incomplete package")
    digest = sha(files[module])
    require(pin.read_bytes().strip() == digest.encode("ascii"), "Wrong module pin")
    require(json.loads(files["manifest.json"]) == {
        "format": "ayplug", "abi": 2, "id": "org.ayaori.neptunia",
        "name": "Neptunia", "vendor": "Ayaori", "version": version,
        "role": "effect", "target": platform, "module": module, "sha256": digest,
        "inputs": 2, "outputs": 2, "midi": True,
    }, "Wrong package identity, target, version or SHA-256")

    files = {f"{root.name}/{name}": blob for name, blob in files.items()}
    files[pin.name] = pin.read_bytes()
    out.mkdir(parents=True, exist_ok=True)
    asset = out / f"Neptunia-{version}-{platform}.ayplug.zip"
    with zipfile.ZipFile(asset, "x") as archive:
        for name, data in sorted(files.items()):
            # A stable container for a given installed package.
            archive.writestr(zipfile.ZipInfo(name), data, zipfile.ZIP_DEFLATED, 9)
    with zipfile.ZipFile(asset) as archive:
        require(not archive.testzip() and sorted(archive.namelist()) == sorted(files) and
                all(archive.read(k) == v for k, v in files.items()), "ZIP verification failed")
    checksum = f"{sha(asset.read_bytes())}  {asset.name}"
    with Path(str(asset)+".sha256").open("x", encoding="ascii", newline="\n") as f:
        f.write(checksum + "\n")
    print(checksum)


if __name__ == "__main__":
    package(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]))
