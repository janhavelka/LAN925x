#!/usr/bin/env python3
"""Validate the source-derived chip inventory without requiring PDF caches."""

import argparse
from collections import Counter
import copy
import json
from pathlib import Path
import re
import sys

from check_promptset import BASELINE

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
    "LAN9252": {"system": 19, "core": 121 - 3 + 12, "phy": 22, "mmd": 25, "hbi": 8, "function": 55},
    "LAN9253": {"system": 19, "core": 121 - 3 + 12, "phy": 22, "mmd": 39 + 6, "hbi": 8, "function": 78},
    "LAN9254": {"system": 19, "core": 121 - 3 + 12, "phy": 22, "mmd": 39 + 6, "hbi": 8, "function": 82},
}
# Reviewed citation counts include continuation pages and footnotes. Keep
# these in step with source reviews so dropping just one page is detectable.
PAGE_COUNTS = {"LAN9252": 1044, "LAN9253": 1206, "LAN9254": 1230}
SPACES = {"system", "core", "ram", "phy", "mmd", "pin"}
SELECTOR_GROUPS = {"SystemRegister": ("S", "system"), "EscRegister": ("E", "core"),
                   "PhyRegister": ("P", "phy")}
# A passing passive read cannot stand in for the forbidden write. Keep
# the required vector names independent of the inventory's test links.
REFUSAL_TESTS = {
    ("core", address): {"field_access", "stack_access"}
    for address in ("0x0020", "0x0021", "0x0030", "0x0031", "0x0040", "0x0F00")
}
REFUSAL_TESTS["pin", "phy:18[4:0]"] = {"mii_management"}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def check_fields(variant, space, width, context):
    fields = variant["fields"]
    require(isinstance(fields, list) and all(
        isinstance(f, list) and len(f) == 4 and all(isinstance(s, str) and s.strip() for s in f)
        for f in fields), f"{context}: invalid field metadata")
    if not fields:
        require(variant["pdi_read"] == variant["pdi_write"] == "no", f"{context}: missing fields")
        return
    if space == "ram":
        require(width == 1 and all(f[0] == "-" for f in fields), f"{context}: invalid RAM layout")
        return
    # Read/write and mode-specific layouts can overlap. Their union must
    # still account for every bit, including reserved and disputed bits.
    require(width <= 8, f"{context}: invalid register width")
    covered = set()
    for bits, *_ in fields:
        require(re.fullmatch(r"\d+(?::\d+)?", bits), f"{context}: invalid field {bits}")
        ends = bits.split(":")
        high, low = int(ends[0]), int(ends[-1])
        require(low <= high < 8 * width, f"{context}: out-of-range field {bits}")
        covered.update(range(low, high + 1))
    require(len(covered) == 8 * width, f"{context}: incomplete field coverage")


def selectors_from_header(header):
    """Resolve each selector to all its inventory rows, including split banks."""
    result = {}
    edge = re.search(r"const auto edge = esc\.bank\((\d+), (\d+)\)", header)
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
            base = int(address[1], 0)
            # FMMUs, SMs and FIFO aliases are single repeated rows. ESC
            # port/channel banks and the two latch edges have separate rows.
            bank = re.search(r"esc\.bank\((\d+), (\d+)\)", expression)
            if "edge.field" in expression:
                require(edge, "Missing latch bank declaration")
                bank = edge
            count, stride = map(int, bank.groups()) if bank else (1, 0)
            # User RAM is a single repeated inventory row in the RAM space.
            if space == "core" and base == 0x0F80:
                require((count, stride) == (128, 1), "Incorrect User RAM byte bank")
                cases[name] = {("ram", "0x0F80")}
            else:
                cases[name] = {(space, f"0x{base + i * stride:04X}") for i in range(count)}
        require(names == set(cases), f"Selector cases differ from {enum}")
        result.update({f"{enum}::{name}": key for name, key in cases.items()})
    return result


def fixture_cases(header):
    # Read the executable registrations, never derive expected coverage from the API.
    cases = re.findall(r'^\s*\{CaseId::(\w+),\s*"([a-z0-9-]+)",', header, re.M)
    names = {name for _, name in cases}
    ids = {identifier for identifier, _ in cases}
    require(cases and len(names) == len(ids) == len(cases), "Missing or duplicate fixture cases")
    require(ids == set(re.findall(r"^\s*case CaseId::(\w+):", header, re.M)),
            "Fixture registrations and dispatch differ")
    return names


def silicon_excluded(variant):
    fields = variant.get("fields")
    return (variant["pdi_read"] == variant["pdi_write"] == "no" or
            bool(fields and all(field[1] == "Reserved" for field in fields)))


def bench_cases_for(document, row):
    if "bench_cases" in row:
        return row["bench_cases"]
    return document["bench_cases_by_prompt"].get(str(row["owner_prompt"]), [])


def check_inventory(document, prompts, sources, expected_selectors, registered):
    require(document["schema_version"] == 1, "Unsupported inventory schema")
    require(document["editions"] == {p: sources[p]["edition"] for p in PARTS},
            "Inventory editions must match the pinned PDF manifest")
    require(document["field_columns"] == ["bits", "name", "PDI type", "reset default"],
            "Unexpected field columns")

    def valid_bench_cases(cases):
        return isinstance(cases, list) and bool(cases) and all(
            type(case) is int and 65 <= case <= 85 and case in prompts for case in cases
        ) and len(cases) == len(set(cases))

    defaults = document["bench_cases_by_prompt"]
    prompt_keys = {str(number) for number in prompts}
    require(isinstance(defaults, dict) and all(
        prompt in prompt_keys and valid_bench_cases(cases)
        for prompt, cases in defaults.items()
    ), "Invalid bench cases by owning prompt")
    seen = set()
    linked = set()
    occupied = {part: set() for part in PARTS}
    counts = {part: Counter() for part in PARTS}
    citations = Counter()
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
        if key in REFUSAL_TESTS:
            missing = REFUSAL_TESTS[key].difference(row["test_names"])
            require(row["disposition"] == "refusal", f"{key}: missing refusal")
            require(not missing, f"{key}: missing refusal evidence {sorted(missing)}")
        if row["disposition"] in {"operation", "observation", "refusal"}:
            require(set(row["test_names"]) - {"register_catalog", "chip_model", "startup_recipe", "fixture_cases",
                                               "console_wire", "console_transcript", "fixture_runner"},
                    f"{key}: missing driver test")
        if row["disposition"] in {"board", "peer"}:
            require("bench_cases" in row, f"{key}: missing board or peer bench measurement")
        require(("case_names" in row) != ("no_case" in row),
                f"{key}: provide fixture cases or a safety/equipment reason")
        if "case_names" in row:
            names = row["case_names"]
            require(isinstance(names, list) and names and len(names) == len(set(names)),
                    f"{key}: invalid or repeated fixture cases")
            for name in names:
                require(name in registered, f"{key}: missing fixture case {name}")
            require("fixture_cases" in row["test_names"], f"{key}: missing fixture test")
            linked.update(names)
        else:
            reason = row["no_case"]
            require(isinstance(reason, str) and reason.strip(),
                    f"{key}: missing safety/equipment reason")
        selectors = row.get("selectors", [])
        require(isinstance(selectors, list) and len(selectors) == len(set(selectors)),
                f"{key}: invalid or repeated selector")
        for selector in selectors:
            require(selector in selector_rows, f"{key}: unknown selector {selector}")
            selector_rows[selector].add(key)
        require(isinstance(row["variants"], dict) and row["variants"]
                and set(row["variants"]) <= set(PARTS), f"{key}: invalid parts")
        for part, variant in row["variants"].items():
            context = f"{part} {key}"
            for field in ("pdi_read", "pdi_write"):
                require(variant[field] in RIGHTS, f"{context}: invalid {field}")
            require(isinstance(variant["reset_default"], str) and variant["reset_default"].strip(),
                    f"{context}: missing reset default")
            for field in ("source_pages", "table_pages") if "table" in variant else ("source_pages",):
                pages = variant[field]
                require(isinstance(pages, list) and pages and len(set(pages)) == len(pages) and all(
                    type(page) is int and 1 <= page <= sources[part]["pages"] for page in pages),
                    f"{context}: missing or invalid {field}")
                citations[part] += len(pages)
            if space == "pin":
                table = "hbi" if address.startswith("HBI-indexed:") else "function"
            else:
                table = "core" if space == "ram" else space
            require(variant.get("table", "function") == table, f"{context}: wrong register table")
            counts[part][table] += 1
            if table == "function":
                continue
            width, count, stride = (variant[field] for field in
                                    ("width_bytes", "count", "stride_bytes"))
            require(all(type(n) is int and n > 0 for n in (width, count, stride)),
                    f"{context}: invalid width, count or stride")
            if table == "hbi":
                require(re.fullmatch(r"HBI-indexed:0x[01][048C]", address)
                        and (width, count, stride) == (4, 1, 4), f"{context}: invalid indexed HBI window")
                continue
            check_fields(variant, space, width, context)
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
                if space == "system":
                    shared = part != "LAN9252" and 0x0050 <= base <= 0x01F8
                    direct = f"0x{base + 0x3000:04X}" if shared else None
                    require(variant.get("direct_address") == direct, f"{context}: wrong direct alias")
                require(stride >= width and base + (count - 1) * stride + width <= 0x10000,
                        f"{context}: invalid byte span")
                addresses = [(space, base + i * stride + byte)
                             for i in range(count) for byte in range(width)]
            require(not occupied[part].intersection(addresses), f"{context}: overlapping register bank")
            occupied[part].update(addresses)
        if "bench_cases" in row or (row["disposition"] != "excluded" and
                                     any(not silicon_excluded(v) for v in row["variants"].values())):
            require(valid_bench_cases(bench_cases_for(document, row)),
                    f"{key}: missing or invalid bench measurement")
    require(linked == registered, f"Unlinked fixture cases: {registered - linked}")
    for part in PARTS:
        require(counts[part] == MAP_COUNTS[part],
                f"{part}: table counts {dict(counts[part])} differ from {MAP_COUNTS[part]}")
        require(citations[part] == PAGE_COUNTS[part],
                f"{part}: expected {PAGE_COUNTS[part]} page citations, found {citations[part]}")
    for selector, keys in expected_selectors.items():
        require(keys == selector_rows[selector],
                f"Incorrect selector {selector} at {keys ^ selector_rows[selector]}")
    return len(seen)


def inputs():
    plan = read_json(ROOT / "docs/prompts/SEQUENCE.json")
    prompts = set(BASELINE) | {p["id"] for p in plan["prompts"] + plan["hil_cases"]}
    sources = {s["id"]: s for s in read_json(ROOT / "docs/reference/sources.json")["sources"]}
    selectors = selectors_from_header((ROOT / "include/LAN925x/Registers.h").read_text(encoding="utf-8"))
    header = (ROOT / "examples/common/FixtureCases.h").read_text(encoding="utf-8")
    return prompts, sources, selectors, fixture_cases(header)


def check(path=INVENTORY):
    return check_inventory(read_json(path), *inputs())


def mutation_checks(document, arguments):
    def row(candidate, space, address):
        return next(r for r in candidate["rows"] if (r["space"], r["address"]) == (space, address))

    def variant(candidate, address, space="system"):
        return row(candidate, space, address)["variants"]["LAN9253"]

    mutations = {
        "missing row": lambda d: d["rows"].pop(),
        "unknown prompt": lambda d: d["rows"][0].update(owner_prompt=9999),
        "duplicate address": lambda d: row(d, "system", "0x0054").update(address="0x0050"),
        "missing source page": lambda d: variant(d, "0x0050").pop("source_pages"),
        "missing continuation page": lambda d: variant(d, "0x0074")["source_pages"].remove(378),
        "missing selector": lambda d: row(d, "system", "0x0064").pop("selectors"),
        "missing bank selector": lambda d: row(d, "core", "0x0302").pop("selectors"),
        "duplicate direct alias": lambda d: variant(d, "0x0054").update(direct_address="0x3050"),
        "empty fields": lambda d: variant(d, "0x0074").update(fields=[]),
        "missing field": lambda d: variant(d, "0x0074")["fields"].pop(),
        "invalid HBI span": lambda d: variant(d, "HBI-indexed:0x00", "pin").update(width_bytes=0),
        "missing fixture link": lambda d: row(d, "system", "0x009C").pop("case_names"),
        "missing bench measurement": lambda d: row(d, "pin", "peer:DIO").pop("bench_cases"),
        "missing software bench mapping": lambda d: d["bench_cases_by_prompt"].pop("61"),
        "missing optional driver test": lambda d: row(d, "pin", "PDI:0x05").update(test_names=[]),
        "metadata and fixture only": lambda d: row(d, "system", "0x009C")["test_names"].remove("host_timers"),
        "untested refusal": lambda d: row(d, "core", "0x0020").update(test_names=[]),
        "read without refusal": lambda d: row(d, "core", "0x0040")["test_names"].remove("stack_access"),
        "refusal without read": lambda d: row(d, "core", "0x0F00")["test_names"].remove("field_access"),
        "wrong PHY suite": lambda d: row(d, "pin", "phy:18[4:0]").update(test_names=["phy_observations"]),
        "lost refusal": lambda d: row(d, "core", "0x0031").update(disposition="observation"),
        "unknown case": lambda d: row(d, "core", "0x0120").update(case_names=["sweep"]),
        "missing equipment reason": lambda d: row(d, "system", "0x0000").update(no_case=""),
        "conflicting case and reason": lambda d: row(d, "ram", "0x0F80").update(no_case="unsafe"),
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
