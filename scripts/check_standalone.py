#!/usr/bin/env python3
"""Exercise the standalone compatibility driver and its isolated consumers."""

import argparse
from collections import Counter
import csv
from pathlib import Path
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

from check_inventory import INVENTORY, PARTS, ROOT, check_inventory, inputs, read_json, require

FLAGS = ("-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Werror "
         "-fno-exceptions -fno-rtti")
SANITIZER = " -fsanitize=undefined -fsanitize-trap=all -D_GLIBCXX_ASSERTIONS"


def passed_tests(results):
    passed = set()
    for test in ET.parse(results).iter("testcase"):
        name = test.attrib["name"]
        require(test.get("status") == "run" and not any(
            test.find(tag) is not None for tag in ("failure", "error", "skipped")),
            f"Test did not pass: {name}")
        require(name not in passed, f"Duplicate test: {name}")
        passed.add(name)
    return passed


def reconcile(document, passed, output, *, all_features=False):
    counts = {part: Counter() for part in PARTS}
    table = csv.writer(output)
    table.writerow(("part", "space", "address", "owner", "status", "tests", "reason", "bench_cases"))
    for row in document["rows"]:
        key = (row["space"], row["address"])
        missing = set(row["test_names"]) - passed
        require(not missing, f"{key}: no passing result for {sorted(missing)}")
        owner = row["owner_prompt"]
        for part, variant in row["variants"].items():
            status = row["disposition"]
            fields = variant.get("fields")
            # Keep the whole optional backlog visible, even where an address
            # already has metadata or a partial read on the compatibility path.
            if not all_features and 39 < owner < 65:
                status = "open"
            elif variant["pdi_read"] == variant["pdi_write"] == "no":
                status = "excluded"
            elif fields and all(field[1] == "Reserved" for field in fields):
                # The read-only LAN9252 byte at 030Eh has no error code.
                status = "excluded"
            counts[part][status] += 1
            table.writerow((part, *key, owner, status, " ".join(row["test_names"]), row["reason"],
                            " ".join(map(str, row.get("bench_cases", [])))))
    required = {"portable_independent", "portable_refusal", "portable_release", "console_wire",
                "console_transcript", "fixture_runner", "probe_compatibility", "compatibility_startup"}
    require(required <= passed, f"Missing standalone checks: {sorted(required - passed)}")
    return counts


def run(*args, cwd):
    subprocess.run(args, cwd=cwd, check=True)


def build(source, directory, *settings, sanitize=False, generator="Ninja", definitions=()):
    directory.parent.mkdir(parents=True, exist_ok=True)
    mode = "Debug" if sanitize else "Release"
    flags = FLAGS + (SANITIZER if sanitize else "")
    flags = " ".join((flags, *definitions))
    run("cmake", "-G", generator, "-S", source, "-B", directory, f"-DCMAKE_BUILD_TYPE={mode}",
        "-DCMAKE_CXX_STANDARD=17", "-DCMAKE_CXX_EXTENSIONS=OFF", f"-DCMAKE_CXX_FLAGS={flags}",
        f"-DPython3_EXECUTABLE={sys.executable}",
        *settings, cwd=directory.parent)
    run("cmake", "--build", directory, "--parallel", "4", cwd=directory.parent)
    run("ctest", "--output-on-failure", "--no-tests=error", "--output-junit", "results.xml",
        cwd=directory)
    return passed_tests(directory / "results.xml")


def check_symbols(symbols):
    """Audit GNU nm -P output for the strict GCC build, before dead stripping."""
    defined, imported = set(), set()
    timer = False
    for line in symbols.splitlines():
        if not line.strip() or line.endswith(":"):
            continue
        name, kind, *_ = line.split()
        if kind in {"U", "w", "v"}:
            imported.add(name)
        elif kind.isupper():
            defined.add(name)
        if kind == "T" and name.startswith("_ZN7lan925x10Controller11readFreeRunE"):
            timer = True
        if kind in {"t", "T", "W"} and not name.startswith(".text"):
            # GCC emits variant helpers for stepped operations in addition
            # to the driver functions. Review any other code pulled in.
            driver = name.startswith(("_ZN7lan925x", "_ZNK7lan925x"))
            variant = name.startswith(("_ZSt", "_ZNSt")) and "9__variant" in name and "7lan925x" in name
            local = kind == "t" and name.startswith((
                "_ZZN7lan925x10Controller10SpanAccess5checkEvENKUl",
                "_ZZN7lan925x10Controller13bindEmulationEvENKUl",
                "_ZZN7lan925x10ControllerC4ENS_8LanePortENS_10LaneFormatENS_10SpiProfileENS_12StartupBoardEENUl",
            ))
            require((driver or variant or local) and "8examples" not in name and "7fixture" not in name,
                    f"Review executable symbol: {name}")
        # GNU unique and weak object definitions do not identify their
        # section in nm output. Require review even if they might be const.
        if kind in "bBdDgGsSCuV":
            require((name, kind) in {(".bss", "b"), (".data", "d")},
                    f"Review possible writable storage: {name}")
    require(timer, "Missing LAN925x host timer operation in archive")
    external = imported - defined
    allowed = {"abort", "strlen", "memcpy", "memmove", "memset", "memcmp"}
    require(external <= allowed, f"Review external dependencies: {sorted(external - allowed)}")
    return sorted(external)


def audit_archive(archive):
    symbols = subprocess.check_output(["nm", "-P", archive], text=True, cwd=archive.parent)
    print(f"{archive}: imports {check_symbols(symbols)}, no writable objects")


def check_isolation(directory, library, generator="Ninja"):
    if generator == "MinGW Makefiles":
        entries = set()
        for depfile in directory.rglob("*.obj.d"):
            inputs = depfile.read_text(encoding="utf-8").split(": ", 1)[1].replace("\\\n", " ")
            entries.update(token.replace("\\ ", " ") for token in re.findall(r"(?:\\ |\S)+", inputs))
    else:
        dependencies = subprocess.check_output(["ninja", "-t", "deps"], cwd=directory, text=True)
        entries = {line.strip() for line in dependencies.splitlines() if line.startswith("    ")}
    paths = {(directory / entry).resolve() for entry in entries}
    for path in paths:
        require(not path.is_relative_to(ROOT), f"{directory}: checkout dependency {path}")
    # A different installation could satisfy an include or a source path
    # without using the checkout. Verify the actual extraction in both modes.
    expected = set((library / "src").glob("*.cpp"))
    expected.update((library / "include").rglob("*.h"))
    expected.add(library / "examples/consumer/src/main.cpp")
    missing = expected - paths
    require(not missing, f"{directory}: missing extracted inputs {sorted(missing)}")


def host(args):
    document = read_json(INVENTORY)
    check_inventory(document, *inputs())
    switch = "ON" if args.all else "OFF"
    passed = build(ROOT, args.directory, "-DLAN925X_BUILD_TESTS=ON", "-DLAN925X_BUILD_EXAMPLES=ON",
                   f"-DLAN925X_ENABLE_ALL={switch}", f"-DLAN925X_CLI_MAINTENANCE={switch}",
                   sanitize=args.sanitize, generator=args.generator)
    with (args.directory / "coverage.csv").open("w", newline="", encoding="utf-8") as output:
        counts = reconcile(document, passed, output, all_features=args.all)
    for part, count in counts.items():
        print(part, count.total(), dict(count))
    if not args.sanitize:
        audit_archive(args.directory / "libLAN925x.a")


def packages(args):
    work = args.directory
    require(not work.is_relative_to(ROOT), "Use a new folder outside the checkout")
    work.mkdir(parents=True)
    # Copy just the external translation unit. Its disabled build gets
    # neither an include path nor a link dependency on the library.
    client = work / "client.cpp"
    shutil.copyfile(ROOT / "tests/standalone_client.cpp", client)
    compiler = ["g++", "-std=c++17", "-O3", "-DNDEBUG", *FLAGS.split()]
    suffix = ".exe" if sys.platform == "win32" else ""
    omitted = work / ("omitted" + suffix)
    run(*compiler, client, "-o", omitted, cwd=work)
    run(omitted, cwd=work)
    for tool, python in [("platformio", sys.executable), ("esp-idf", args.idf_python)]:
        library = work / tool
        run(python, ROOT / "scripts/check_package.py", tool, library, cwd=work)
        include = library / "include"
        definitions = []
        if args.all:
            cmake = (library / "CMakeLists.txt").read_text(encoding="utf-8")
            features = re.findall(r"^option\((LAN925X_ENABLE_[A-Z0-9_]+) ", cmake, re.MULTILINE)
            definitions = [f"-D{feature}=1" for feature in features if feature != "LAN925X_ENABLE_ALL"]
        for header in sorted(include.rglob("*.h")):
            unit = work / "header.cpp"
            unit.write_text(f"#include <{header.relative_to(include).as_posix()}>\n", encoding="utf-8")
            run(*compiler, *definitions, "-I", include, "-fsyntax-only", unit, cwd=work)
        for mode in ("OFF", "ON"):
            directory = work / f"{tool}-{mode}"
            settings = (f"-DUSE_SOURCES={mode}", f"-DLAN925X_ENABLE_ALL={'ON' if args.all else 'OFF'}")
            passed = build(library / "examples/consumer", directory, *settings,
                           generator=args.generator, definitions=definitions if mode == "ON" else ())
            require("consumer" in passed, f"{directory}: missing consumer")
            check_isolation(directory, library, args.generator)
            if mode == "OFF":
                archive = directory / "lan925x/libLAN925x.a"
                audit_archive(archive)
                enabled = directory / ("enabled" + suffix)
                client_flags = ["-DWITH_ESC"] + (["-DWITH_OPTIONAL_ESC"] if args.all else [])
                run(*compiler, *definitions, *client_flags, "-I", include, client, archive, "-o", enabled, cwd=work)
                run(enabled, cwd=work)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(required=True)
    native = modes.add_parser("host", help="Run the full checkout and reconcile actual CTest results")
    native.add_argument("--all", action="store_true", help="Enable library options and CLI maintenance")
    native.add_argument("--sanitize", action="store_true", help="Use Debug and trapping UBSan")
    native.set_defaults(check=host)
    export = modes.add_parser("packages", help="Pack both formats and test external firmware builds")
    export.add_argument("--idf-python", type=Path, default=sys.executable)
    export.add_argument("--all", action="store_true", help="Enable every library option in both consumer modes")
    export.set_defaults(check=packages)
    for command in (native, export):
        command.add_argument("directory", type=Path)
        command.add_argument("--generator", choices=("Ninja", "MinGW Makefiles"), default="Ninja")
    args = parser.parse_args()
    args.directory = args.directory.resolve()
    args.check(args)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"Standalone check failed: {error}")
