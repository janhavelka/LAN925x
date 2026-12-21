#!/usr/bin/env python3
"""Keep a checked-in, SDK-independent version header in sync with library.json."""

import argparse
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include/LAN925x/Version.h"
NUMBER = r"(?:0|[1-9][0-9]*)"
IDENTIFIER = rf"(?:{NUMBER}|[0-9]*[A-Za-z-][0-9A-Za-z-]*)"
SEMVER = re.compile(
    rf"({NUMBER})\.({NUMBER})\.({NUMBER})"
    rf"(?:-{IDENTIFIER}(?:\.{IDENTIFIER})*)?"
    r"(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?"
)


def render(version):
    match = SEMVER.fullmatch(version) if isinstance(version, str) else None
    if not match or any(int(part) > 0xFFFFFFFF for part in match.groups()):
        raise ValueError("Expected a semantic version with 32-bit numeric components")
    major, minor, patch = match.groups()
    return f'''/// @file Version.h
/// Package metadata generated from library.json by scripts/generate_version.py.
#pragma once

#include <cstdint>

namespace lan925x {{

inline constexpr std::uint32_t VERSION_MAJOR = {major}; ///< Major version.
inline constexpr std::uint32_t VERSION_MINOR = {minor}; ///< Minor version.
inline constexpr std::uint32_t VERSION_PATCH = {patch}; ///< Patch version.
/// Full package version including any prerelease and build identifiers.
inline constexpr char VERSION[] = "{version}";

}} // namespace lan925x
'''.encode("ascii")


def check_header(version):
    if not HEADER.is_file() or HEADER.read_bytes() != render(version):
        raise ValueError("Stale Version.h. Run python3 scripts/generate_version.py")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify without modifying files")
    args = parser.parse_args()
    try:
        version = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))["version"]
        if args.check:
            check_header(version)
        else:
            HEADER.write_bytes(render(version))
    except (OSError, KeyError, ValueError) as error:
        sys.exit(f"Version error: {error}")
