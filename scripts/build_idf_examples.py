#!/usr/bin/env python3
"""Build all ESP32-S3 examples against one verified component in an active IDF environment."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def check_image(name, build):
    """Inspect linked sections, excluding discarded input and symbol cross-references."""
    link_map, = build.glob("*.map")
    image = link_map.with_suffix(".bin").read_bytes()
    text = link_map.read_text(encoding="utf-8", errors="replace")
    linked = text.split("Linker script and memory map", 1)[1].split("Cross Reference Table", 1)[0]
    console = name in ("read", "fast", "bench", "direct")
    port = console or name in ("declared", "segments", "lanes", "beckhoff")
    parallel = name == "parallel"
    for symbol, expected in {
        "lan925x::": port or parallel or name == "consumer",
        "spi_device_polling_start": port,
        "spi_device_polling_end": port,
        "spi_device_queue_trans": False,
        "lan925x::Controller::exchangeLanes(": name == "lanes",
        "lan925x::detail::SpiSystem::exchangeParallel(": parallel,
        "lan925x::detail::SpiSystem::systemBeckhoff(": name == "beckhoff",
        "Lan925xCli": console,
        "FixtureCases": console,
        "lan925x::planDirect(": name == "direct",
        "lan925x::detail::SpiSystem::exchangeSegments(": name == "segments",
        "gpio_isr_handler_add": console,
        "benchFrame": name == "bench",
        "measurementFrame": name == "bench",
    }.items():
        if (symbol in linked) != expected:
            raise ValueError(f"{name}: expected {symbol} linked={expected}")
    if (b"bench CONFIRM" in image) != (name == "bench"):
        raise ValueError(f"{name}: unexpected bench command selection")
    print(f"Verified {name} map and binary", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("component", type=Path, help="extraction from check_package.py esp-idf")
    parser.add_argument("output", type=Path, help="new directory outside the checkout")
    args = parser.parse_args()
    library = args.component.resolve()
    output = args.output.resolve()
    idf = Path(os.environ["IDF_PATH"]) / "tools/idf.py"
    # Name, app to copy, extra CMake declarations. Keep each sdkconfig isolated.
    bringup = ROOT / "examples/esp_idf_bringup"
    boards = ROOT / "tests/boards"
    fast = ["LAN925X_EXERCISER=ON", f"LAN925X_BOARD={boards / 'exerciser.h'}"]
    configurations = [
        ("beckhoff", bringup, ["LAN925X_ENABLE_BECKHOFF_SPI=ON",
                                f"LAN925X_BOARD={boards / 'beckhoff_compile_only.h'}"]),
        ("parallel", bringup, ["LAN925X_ENABLE_PARALLEL_BUS=ON",
                               f"LAN925X_BOARD={boards / 'parallel_compile_only.h'}"]),
        ("lanes", bringup, ["LAN925X_ENABLE_MULTI_LANE=ON",
                            f"LAN925X_BOARD={boards / 'lanes_compile_only.h'}"]),
        ("segments", bringup, ["LAN925X_ENABLE_DIRECT_SPI=ON", "LAN925X_ENABLE_DIRECT_RATES=ON",
                               f"LAN925X_BOARD={boards / 'segments_compile_only.h'}"]),
        ("direct", bringup, ["LAN925X_EXERCISER=ON", "LAN925X_ENABLE_DIRECT_SPI=ON",
                             f"LAN925X_BOARD={boards / 'direct10.h'}"]),
        ("consumer", library / "examples/esp_idf", []),
        ("offline", bringup, ["LAN925X_EXERCISER=ON"]),
        ("absent", bringup, ["LAN925X_NO_DRIVER=ON"]),
        ("declared", bringup, [f"LAN925X_BOARD={boards / 'compile_only.h'}"]),
        ("read", bringup, ["LAN925X_EXERCISER=ON", f"LAN925X_BOARD={boards / 'read20.h'}"]),
        ("fast", bringup, fast),
        ("bench", bringup, [*fast, "LAN925X_BENCH_FRAME=ON", "LAN925X_CLI_MAINTENANCE=ON"]),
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
        check_image(name, directory / "build")


if __name__ == "__main__":
    main()
