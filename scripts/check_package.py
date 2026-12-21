#!/usr/bin/env python3
"""Pack a disposable copy with a real package tool and export only verified files."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory

from check_repository import ROOT, check_package, package_files


def verify(archive, expected, component):
    files = {}
    with tarfile.open(archive, "r:gz") as package:
        for item in package:
            name = item.name.removeprefix("./")
            if item.isdir() and (name == "." or any(path.startswith(name + "/") for path in expected)):
                continue
            if not item.isfile() or name not in expected or name in files:
                raise ValueError(f"Unexpected or duplicate archive member: {name}")
            data = package.extractfile(item).read()
            if component and name == "idf_component.yml":
                # Component Manager serializes the manifest on pack.
                from ruamel.yaml import YAML
                yaml = YAML(typ="safe")
                if yaml.load(data) != yaml.load(expected[name]):
                    raise ValueError("Component manifest changed during packaging")
            elif data != expected[name]:
                raise ValueError(f"Changed archive member: {name}")
            files[name] = data
    missing = expected.keys() - files.keys()
    if missing:
        raise ValueError(f"Missing package files: {sorted(missing)}")
    return files


def write_files(root, files):
    for name, data in files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", choices=("esp-idf", "platformio"))
    parser.add_argument("output", type=Path, help="new directory for the verified library")
    args = parser.parse_args()
    check_package()
    expected = {name: (ROOT / name).read_bytes() for name in package_files()}
    component = args.tool == "esp-idf"
    with TemporaryDirectory() as work:
        stage = Path(work) / "LAN925x"
        write_files(stage, expected)
        write_files(stage, {name: b"exclude this file" for name in (
            "docs/reference/cache/local.pdf", "src/untracked.cpp",
            "include/LAN925x/Untracked.h", "examples/esp_idf/sdkconfig", "notes.md")})
        if component:
            subprocess.run([sys.executable, "-m", "idf_component_manager", "component",
                            "pack", "--name", "lan925x", "--dest-dir", "packed"],
                           cwd=stage, check=True)
            archive, = (stage / "packed").glob("*.tgz")
        else:
            archive = stage.parent / "library.tar.gz"
            pio = "pio"
            if os.name == "nt":
                core = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
                managed = core / "penv/Scripts/pio.exe"
                if managed.is_file():
                    pio = str(managed)
            subprocess.run([pio, "pkg", "pack", ".", "-o", str(archive)], cwd=stage,
                           env=dict(os.environ, PLATFORMIO_SETTING_ENABLE_TELEMETRY="no"),
                           check=True)
        files = verify(archive, expected, component)
    args.output.mkdir(parents=True)
    write_files(args.output, files)
    print(f"Verified {len(files)} {args.tool} files in {args.output}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"Package check failed: {error}")
