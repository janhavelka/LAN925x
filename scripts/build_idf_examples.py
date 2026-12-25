#!/usr/bin/env python3
"""Build all ESP32-S3 examples against one verified component in an active IDF environment."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("component", type=Path, help="extraction from check_package.py esp-idf")
    parser.add_argument("output", type=Path, help="new directory outside the checkout")
    args = parser.parse_args()
    library = args.component.resolve()
    output = args.output.resolve()
    idf = Path(os.environ["IDF_PATH"]) / "tools/idf.py"
    # Name, app to copy, extra CMake declarations. Keep each sdkconfig isolated.
    configurations = [
        ("consumer", library / "examples/esp_idf", []),
        ("offline", ROOT / "examples/esp_idf_bringup", []),
        ("declared", ROOT / "examples/esp_idf_bringup",
         [f"LAN925X_BOARD={ROOT / 'tests/boards/compile_only.h'}"]),
    ]
    for name, source, settings in configurations:
        # Preserve relative includes of sibling examples in the package.
        directory = output / name
        app = directory / "examples" / source.name
        ignored = shutil.ignore_patterns(".pio", "build*", "sdkconfig", "sdkconfig.old",
                                        "dependencies.lock", "managed_components")
        shutil.copytree(source.parent, app.parent, ignore=ignored)
        command = [sys.executable, str(idf), "-C", str(app), "-B", str(directory / "build"),
                   "-D", "IDF_TARGET=esp32s3", "-D", f"LAN925X_ROOT={library}"]
        for setting in settings:
            command.extend(["-D", setting])
        print(f"Building {name}", flush=True)
        subprocess.run([*command, "build"], check=True)


if __name__ == "__main__":
    main()
