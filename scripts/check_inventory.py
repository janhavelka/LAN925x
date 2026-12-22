#!/usr/bin/env python3
"""Validate the source-derived chip inventory without requiring PDF caches."""

import argparse
from collections import Counter
import copy
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
INVENTORY = ROOT / "docs/reference/chip-inventory.json"
PARTS = ("LAN9252", "LAN9253", "LAN9254")
DISPOSITIONS = {"operation", "observation", "refusal", "peer", "board", "excluded"}
RIGHTS = {"yes", "no", "conditional", "field-dependent", "unknown", "n/a",
          "configuration", "refused"}
# Independently counted address-bearing lines in the PDF maps. Core includes
# three containers; each of four port banks expands from one line to four
# entries. MMD 53/54 print SQI indices 23–29 as one line.
MAP_COUNTS = {
    "LAN9252": {"system": 19, "core": 121 - 3 + 12, "phy": 22, "mmd": 25, "hbi": 8, "function": 52},
    "LAN9253": {"system": 19, "core": 121 - 3 + 12, "phy": 22, "mmd": 39 + 6, "hbi": 8, "function": 73},
    "LAN9254": {"system": 19, "core": 121 - 3 + 12, "phy": 22, "mmd": 39 + 6, "hbi": 8, "function": 77},
}
SPACES = {"system", "core", "ram", "phy", "mmd", "pin"}
SELECTOR_GROUPS = {"SystemRegister": ("S", "system"), "EscRegister": ("E", "core"),
                   "PhyRegister": ("P", "phy")}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def selectors_from_header(header):
    """Read the real public enum names and each switch case's base address."""
    result = {}
    for enum, (prefix, space) in SELECTOR_GROUPS.items():
        declaration = re.search(r"enum class " + enum + r"\b[^\{]*\{([^}]+)\}", header)
        require(declaration, f"Missing enum {enum}")
        body = re.sub(r"//[^\n]*", "", declaration[1])
        names = {item.strip().split("=")[0].strip() for item in body.split(",") if item.strip()}
        cases = {}
        for case in re.finditer(r"case " + prefix + r"::(\w+):([^;]+);", header):
            name, expression = case.groups()
            address = re.search(r"(?:field|shared|phy)\((0x[0-9A-Fa-f]+|\d+),?\b",
                                expression)
            require(address, f"Cannot locate {enum}::{name}")
            cases[name] = (space, f"0x{int(address[1], 0):04X}")
        require(names == set(cases), f"Selector cases differ from {enum}")
        result.update({f"{enum}::{name}": key for name, key in cases.items()})
    return result


def check_inventory(document, prompts, sources, expected_selectors):
    require(document["schema_version"] == 1, "Unsupported inventory schema")
    require(document["editions"] == {p: sources[p]["edition"] for p in PARTS},
            "Inventory editions must match the pinned PDF manifest")
    require(document["field_columns"] == ["bits", "name", "PDI type", "reset default"],
            "Unexpected field columns")
    seen = set()
    occupied = {part: set() for part in PARTS}
    counts = {part: Counter() for part in PARTS}
    selector_rows = {name: set() for name in expected_selectors}
    for row in document["rows"]:
        space, address = row["space"], row["address"]
        key = (space, address)
        require(space in SPACES and isinstance(address, str) and address, f"Invalid address {key}")
        require(key not in seen, f"Duplicate address {key}")
        seen.add(key)
        for field in ("name", "effect", "reason"):
            require(isinstance(row[field], str) and row[field].strip(), f"{key}: missing {field}")
        require(type(row["owner_prompt"]) is int and row["owner_prompt"] in prompts,
                f"{key}: unknown owning prompt")
        require(row["disposition"] in DISPOSITIONS, f"{key}: invalid disposition")
        require(isinstance(row["test_names"], list) and all(
            isinstance(t, str) and t.strip() for t in row["test_names"]), f"{key}: invalid tests")
        for selector in row.get("selectors", []):
            require(selector in selector_rows, f"{key}: unknown selector {selector}")
            selector_rows[selector].add(key)
        require(row["variants"] and set(row["variants"]) <= set(PARTS), f"{key}: invalid parts")
        for part, variant in row["variants"].items():
            context = f"{part} {key}"
            for field in ("pdi_read", "pdi_write"):
                require(variant[field] in RIGHTS, f"{context}: invalid {field}")
            require(isinstance(variant["reset_default"], str) and variant["reset_default"].strip(),
                    f"{context}: missing reset default")
            for field in ("source_pages", "table_pages") if "table" in variant else ("source_pages",):
                pages = variant[field]
                require(isinstance(pages, list) and pages and all(
                    type(page) is int and 1 <= page <= sources[part]["pages"] for page in pages),
                    f"{context}: missing or invalid {field}")
            table = variant.get("table", "function")
            require(table in MAP_COUNTS[part], f"{context}: unknown register table")
            counts[part][table] += 1
            if space == "pin":
                continue
            require("table" in variant, f"{context}: missing table")
            width, count, stride = (variant[field] for field in
                                    ("width_bytes", "count", "stride_bytes"))
            require(all(type(n) is int and n > 0 for n in (width, count, stride)),
                    f"{context}: invalid width, count or stride")
            require(isinstance(variant["fields"], list) and all(
                isinstance(f, list) and len(f) == 4 and all(isinstance(s, str) and s for s in f)
                for f in variant["fields"]), f"{context}: invalid field metadata")
            if space == "mmd":
                require(re.fullmatch(r"(3|7|30):\d+", address), f"{context}: invalid MMD address")
                device, index = map(int, address.split(":"))
                require(index <= 0xFFFF and width == 2 and count == 1, f"{context}: invalid MMD width/index")
                addresses = [(space, device, index)]
            elif space == "phy":
                require(re.fullmatch(r"0x[0-9A-F]{4}", address), f"{context}: invalid PHY address")
                index = int(address, 16)
                require(index <= 31 and width == 2 and count == 1, f"{context}: invalid PHY width/index")
                addresses = [(space, index)]
            else:
                require(re.fullmatch(r"0x[0-9A-F]{4}", address), f"{context}: invalid byte address")
                base = int(address, 16)
                require(stride >= width and base + (count - 1) * stride + width <= 0x10000,
                        f"{context}: invalid byte span")
                addresses = [(space, base + i * stride + byte)
                             for i in range(count) for byte in range(width)]
            require(not occupied[part].intersection(addresses), f"{context}: overlapping register bank")
            occupied[part].update(addresses)
    for part in PARTS:
        require(counts[part] == MAP_COUNTS[part],
                f"{part}: table counts {dict(counts[part])} differ from {MAP_COUNTS[part]}")
    for selector, key in expected_selectors.items():
        require(key in selector_rows[selector], f"Missing selector {selector} at {key}")
    return len(seen)


def inputs():
    prompts = {p["id"] for p in read_json(ROOT / "docs/prompts/SEQUENCE.json")["prompts"]}
    sources = {s["id"]: s for s in read_json(ROOT / "docs/reference/sources.json")["sources"]}
    selectors = selectors_from_header((ROOT / "include/LAN925x/Registers.h").read_text(encoding="utf-8"))
    return prompts, sources, selectors


def check(path=INVENTORY):
    return check_inventory(read_json(path), *inputs())


def mutation_checks(document, arguments):
    def missing_selector(candidate):
        for row in candidate["rows"]:
            if "SystemRegister::ByteTest" in row.get("selectors", []):
                row["selectors"].remove("SystemRegister::ByteTest")
                return

    mutations = {
        "missing row": lambda d: d["rows"].pop(),
        "unknown prompt": lambda d: d["rows"][0].update(owner_prompt=9999),
        "duplicate address": lambda d: d["rows"].append(copy.deepcopy(d["rows"][0])),
        "missing source page": lambda d: next(iter(d["rows"][0]["variants"].values())).pop("source_pages"),
        "missing selector": missing_selector,
    }
    for label, mutate in mutations.items():
        candidate = copy.deepcopy(document)
        mutate(candidate)
        try:
            check_inventory(candidate, *arguments)
        except (ValueError, KeyError, TypeError):
            print(f"PASS: rejected {label}")
        else:
            raise ValueError(f"Mutation accepted: {label}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inventory", type=Path, default=INVENTORY)
    parser.add_argument("--self-test", action="store_true", help="Exercise required rejection cases")
    args = parser.parse_args()
    document, arguments = read_json(args.inventory), inputs()
    count = check_inventory(document, *arguments)
    print(f"OK: {count} chip inventory rows, {len(arguments[2])} public register selectors")
    if args.self_test:
        mutation_checks(document, arguments)


if __name__ == "__main__":
    try:
        main()
    except (OSError, KeyError, TypeError, ValueError) as error:
        sys.exit(f"Inventory check failed: {error}")
