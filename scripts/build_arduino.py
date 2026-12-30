#!/usr/bin/env python3
"""Build the checkout console against a verified PlatformIO extraction."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess

from check_repository import ROOT, package_files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path, help="check_package.py platformio output")
    parser.add_argument("output", type=Path, help="fresh directory outside the checkout")
    args = parser.parse_args()
    library, output = args.library.resolve(), args.output.resolve()
    if library.is_relative_to(ROOT) or output.is_relative_to(ROOT):
        parser.error("Use an external extraction and build directory")
    output.mkdir(parents=True)
    project = Path("examples/02_arduino_bringup_cli")
    # Keep the symlink dependency relative to the copied example. Copy
    # only public package inputs from the extraction, never the source tree.
    for name in package_files():
        if (library / name).read_bytes() != (ROOT / name).read_bytes():
            raise ValueError(f"Stale package input: {name}")
        (output / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(library / name, output / name)
    for path in (project / "platformio.ini", project / "src/main.cpp", project / "src/Console.h",
                 Path("examples/common/Lan925xCli.h"), Path("examples/common/FixtureCases.h"),
                 Path("examples/esp_idf_bringup/main/Port.h"), Path("examples/esp_idf_bringup/main/LanePlan.h"),
                 Path("tests/boards/arduino/BoardConfig.h")):
        (output / path).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / path, output / path)

    pio = ROOT / "scripts/pio.cmd" if os.name == "nt" else "pio"
    app = output / project
    for env in ("offline", "compile_only", "direct_compile_only"):
        subprocess.run([pio, "run", "-e", env], cwd=app, check=True)
        image = (app / ".pio/build" / env / "firmware.bin").read_bytes()
        for marker in (b"version firmware=", b"commands help version", b"generation=%lu calls="):
            if (marker in image) != (env != "offline"):
                raise ValueError(f"Unexpected console selection in {env}: {marker}")
        print(f"Verified {env} console selection", flush=True)


if __name__ == "__main__":
    main()
