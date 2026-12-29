"""Offline compatibility trial preparation and evidence replay for lan925x_hil."""
from hashlib import sha256
import json
from pathlib import Path
import re
import sys

from campaign_trials import trials, synthetic, compare, probe_vector, startup_vector
from campaign_capture import blank, transcript

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from check_inventory import (INVENTORY, bench_cases_for, check_inventory, inputs,
                             read_json, require, silicon_excluded)
from check_promptset import check


def plan():
    result = check(campaign=True)
    inventory = read_json(INVENTORY)
    check_inventory(inventory, *inputs())
    for case in result["cases"]:
        case["inventory"] = [
            [part, row["space"], row["address"]]
            for row in inventory["rows"] if case["id"] in bench_cases_for(inventory, row)
            for part, variant in row["variants"].items()
            if row["disposition"] != "excluded" and not silicon_excluded(variant)
        ]
    return result


def encode(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"), allow_nan=False)


def digest(value):
    return sha256(encode(value).encode()).hexdigest()


def decode(text):
    def unique(pairs):
        obj = dict(pairs)
        require(len(obj) == len(pairs), "duplicate evidence key")
        return obj

    value = json.loads(text, object_pairs_hook=unique)
    encode(value)  # Reject non-finite numbers, including overflow.
    return value


def read(path):
    require(path.stat().st_size <= 4_000_000, "oversized campaign input")
    return decode(path.read_text(encoding="utf-8"))


def write(path, value):
    with path.open("x", encoding="utf-8") as out:
        json.dump(value, out, indent=2, allow_nan=False)
        out.write("\n")


PINS = dict(sck=12, mosi=11, miso=13, cs=10, irq=8, sync=9)
EQUIPMENT = ("scope", "reader", "peer", "load", "counter", "pulse", "pins", "partner",
             "isolated_irq", "fault_injector")
APPROVALS = ("observe", "scratch", "upper", "handoff", "irq", "irq_clock", "clock",
             "clock_write", "bench", "timer", "pins", "link", "eeprom", "load", "reset")
LIMITS = dict(rail_min_mv=3150, rail_max_mv=3450, rail_error_mv=5, startup_us=100000,
              reset_min_us=100, uncertainty_ps=100, margin_ps=1000, clock_error_ppm=1000,
              probe_pf=10, call_us=2000, irq_us=1000, jitter_ns=200, cable_ns=20,
              probe_ns=5, timer_error_us=120, period_us=2000, deadline_us=1500,
              recovery_us=200000, samples=8, bus_load_pct=20, cpu_load_pct=50,
              min_bytes_s=30000, wait_ms=15000, low_max_mv=400, high_min_mv=2500,
              cs_setup_ps=5000, cs_hold_ps=5000, cs_idle_ps=50000)
SAFETY = ("permission", "isolated_supply", "loads_inhibited", "ground_verified",
          "independent_recovery", "jumpers_verified", "exclusive_host", "strap_bias",
          "mux_reviewed", "test_levels", "reserved_levels", "jtag_levels", "calibrated")


def image_crc(image):
    value = 255
    for byte in image[:14]:
        value ^= byte
        for _ in range(8):
            value = ((value << 1) ^ (7 if value & 128 else 0)) & 255
    return value


def sample_profile(part=9254, hz=40000000):
    image = bytearray(128)
    image[0] = 128
    image[3] = 4
    image[6] = 1
    image[14] = image_crc(image)
    return dict(source="model", run="rehearsal", profile="example", board="synthetic-A",
                order=f"LAN{part}", marking="synthetic", errata="reviewed", adapter="s3-spi2",
                recovery="isolated supervisor", calibration="synthetic-01", partner="test-peer",
                assembly="synthetic assembly", schematic="synthetic drawing", build_word=0,
                idle_levels=dict(cs=1, sck=0, jtag=0, reserved=0, test=0),
                build="synthetic-build", firmware=86, part=part, design=4660, silicon=22136,
                package="Tqfp80" if part == 9254 else "Qfn64", pdi=128, mode=0, hz=hz,
                ceiling_hz=41000000, external=True, address_bytes=1, chip_mode=0,
                straps=0 if part == 9252 else 192, image=image.hex(), debugger=False,
                pins=PINS.copy(), occupied=[0, 3, 19, 20, 43, 44, 45, 46],
                directions=dict(sck="out", mosi="out", miso="in", cs="out", irq="in", sync="in"),
                irq_drive="open-drain-low", sync_active_high=True, rail_mv=3300,
                safety=dict.fromkeys(SAFETY, True), limits=LIMITS.copy(),
                equipment=list(EQUIPMENT), approvals=list(APPROVALS))


def keys(value, expected, message):
    require(type(value) is dict and set(value) == set(expected), message)


def admit(p):
    reference = sample_profile()
    keys(p, reference, "unknown or missing admission field")
    for key, example in reference.items():
        value = p[key]
        require(type(value) is type(example), f"invalid {key} type")
        if type(example) is str:
            require(value.strip() and value.lower().strip() not in ("unknown", "none", "tbd", "?"),
                    f"missing {key}")
    require(p["source"] in ("serial", "model"), "source")
    require(p["part"] in (9252, 9253, 9254) and
            re.fullmatch(f"LAN{p['part']}[A-Z0-9/-]*", p["order"]), "order code")
    if p["source"] == "serial":
        require(all(p[k] != reference[k] for k in ("board", "assembly", "schematic", "build",
                    "profile", "run", "marking", "calibration", "recovery")), "synthetic declaration")
    keys(p["idle_levels"], reference["idle_levels"], "idle levels")
    require(all(type(v) is int and v in (0, 1) for v in p["idle_levels"].values())
            and p["idle_levels"]["cs"] == 1 and p["idle_levels"]["sck"] == 0
            and 0 <= p["build_word"] <= 65535, "invalid idle levels or ESC build")
    first = p["part"] == 9252
    packages = {9252: ("Qfn64", "Tqfp64"), 9253: ("Qfn64",), 9254: ("Tqfp80",)}
    require(p["package"] in packages[p["part"]] and 0 <= p["design"] < 65535
            and 0 <= p["silicon"] < 65535 and 0 < p["firmware"] < 2**32, "silicon identity")
    require(p["pdi"] == 128 and p["external"] and p["mode"] == 0
            and p["hz"] in (20000000, 40000000) and p["hz"] <= p["ceiling_hz"] <= 80000000,
            "compatibility profile")
    require(re.fullmatch("[0-9a-f]+", p["image"]) and len(p["image"]) % 4 == 0, "image hex")
    image = bytes.fromhex(p["image"])
    large = p["address_bytes"] == 2
    require((large and 4096 <= len(image) <= 524288 or
             p["address_bytes"] == 1 and 128 <= len(image) <= 2048)
            and image[0] == 128 and not image[1] & 128 and not image[2] & (255 if first else 248)
            and not (image[10] | image[11]) & (127 if first else 63)
            and not any(image[12:14]) and not image[15] and image[14] == image_crc(image),
            "external EEPROM layout or CRC")
    require(0 <= p["chip_mode"] <= 3 and not (first and p["chip_mode"] == 1), "CHIP_MODE")
    size = (4 if large else 0) if first else (232 if large else 192)
    require(0 <= p["straps"] <= (63 if first else 32767) and
            p["straps"] & (7 if first else 235) == size | p["chip_mode"], "strap conflict")
    keys(p["pins"], PINS, "pin map")
    pins = list(p["pins"].values())
    require(all(type(i) is int and 0 <= i <= 48 and i not in range(22, 26)
                for i in pins + p["occupied"]) and len(set(pins)) == len(pins)
            and not set(pins).intersection(p["occupied"] + [0, 3, 19, 20, *range(26, 38), 43, 44, 45, 46])
            and (not p["debugger"] or not set(pins).intersection(range(39, 43)))
            and p["directions"] == reference["directions"] and p["irq_drive"] == "open-drain-low",
            "conflicting or unsupported pins")
    keys(p["safety"], SAFETY, "safety declaration")
    require(all(v is True for v in p["safety"].values()), "admission refused")
    for key, choices in (("equipment", EQUIPMENT), ("approvals", APPROVALS)):
        values = p[key]
        require(all(v in choices for v in values) and len(values) == len(set(values)), key)
    require("observe" in p["approvals"] and "scope" in p["equipment"], "admission unavailable")
    limits = p["limits"]
    keys(limits, LIMITS, "missing or unknown limits")
    require(all(type(v) is int and 0 < v <= 10**9 for v in limits.values()), "invalid limits")
    require(limits["rail_min_mv"] + limits["rail_error_mv"] <= p["rail_mv"]
            <= limits["rail_max_mv"] - limits["rail_error_mv"]
            and p["rail_mv"] in (1800, 3300) and limits["probe_pf"] <= 30
            and limits["low_max_mv"] < limits["high_min_mv"] < limits["rail_min_mv"]
            and all(limits[k] >= LIMITS[k] for k in ("cs_setup_ps", "cs_hold_ps", "cs_idle_ps"))
            and limits["deadline_us"] <= limits["period_us"] <= 100000
            and limits["uncertainty_ps"] < 1000 and limits["timer_error_us"] < 1000
            and 3 <= limits["samples"] <= 256 and limits["clock_error_ppm"] <= 10000
            and limits["bus_load_pct"] <= limits["cpu_load_pct"] < 100
            and limits["period_us"] * limits["bus_load_pct"] >= 100
            and limits["period_us"] * limits["cpu_load_pct"] < limits["deadline_us"] * 100
            and 7000 <= limits["wait_ms"] <= 60000
            and limits["samples"] * limits["period_us"] < limits["wait_ms"] * 1000,
            "inconsistent limits")


def freeze(p):
    admit(p)
    cases = plan()["cases"]
    baseline = [c for c in cases if c["prepare"] == 86]
    groups = {c["id"]: dict(output=c["output"], dependencies=[i for i in c["depends_on"] if i >= 65],
                            inventory=[row[1:] for row in c["inventory"] if row[0] == f"LAN{p['part']}"])
              for c in baseline}
    requests = list(trials(p))
    require({t["case"] for t in requests} | {74} == groups.keys(), "missing baseline case")
    require(len({t["name"] for t in requests}) == len(requests), "duplicate trial")
    unavailable = set()
    for number, trial in enumerate(requests, 1):
        case = trial["case"]
        if any(dep in unavailable for dep in groups[case]["dependencies"]):
            trial["blocked"] = "dependency"
        elif not set(trial["permissions"]) <= set(p["approvals"]):
            trial["blocked"] = "denied"
        elif not set(trial["equipment"]) <= set(p["equipment"]):
            trial["blocked"] = "unavailable"
        if trial.get("blocked") and not trial["optional"]:
            unavailable.add(case)
        trial["request"] = number
        if not trial.get("blocked"):
            trial["send"] = commands(p, trial)
    body = dict(profile=p, cases=groups, requests=requests,
                vectors=dict(probe_mosi=probe_vector(p), startup=startup_vector(p)),
                outside=[c["id"] for c in cases if c["prepare"] != 86])
    return dict(**body, seal=digest(body))


def commands(p, trial):
    action = trial["action"]
    if action == "External":
        return []
    return ["campaign", f"{p['firmware']} {{boot}} {trial['request']} CONFIRM"]


def request_for(trial, tag):
    return dict(event="request", tag=tag, commands=[s.format(boot=tag["boot"]) for s in trial["send"]])


def identity(bundle, trial):
    p = bundle["profile"]
    return dict(run=p["run"], source=p["source"], profile=p["profile"], build=p["build"],
                firmware=p["firmware"], image=digest(p["image"]), seal=bundle["seal"],
                case=trial["case"], request=trial["request"], name=trial["name"])


def model_records(bundle):
    p = bundle["profile"]
    require(p["source"] == "model", "synthetic input requires model profile")
    for trial in bundle["requests"]:
        if trial.get("blocked"):
            continue
        tag = dict(**identity(bundle, trial), boot=10000 + trial["request"], generation=0)
        greeting = f"campaign {tag['seal']} {p['firmware']} {tag['boot']} 0" if trial["send"] else ""
        yield dict(event="admit", tag=tag, setup=synthetic(p, bundle["requests"][0]), greeting=greeting)
        yield request_for(trial, tag)
        yield dict(event="result", tag=tag, elapsed_ms=100, observation=synthetic(p, trial))
        yield dict(event="restore", tag=tag, isolated=True, before="aa55", after="aa55",
                   retired=True, owner_released=True)


def forms(bundle):
    for t in bundle["requests"]:
        if t.get("blocked"):
            continue
        tag = dict(**identity(bundle, t), boot=None, generation=0)
        p = bundle["profile"]
        yield dict(event="admit", tag=tag, setup=blank(synthetic(p, bundle["requests"][0])), greeting=None)
        yield dict(event="request", tag=tag, commands=t["send"])
        result = dict(event="result", tag=tag, elapsed_ms=None, observation=blank(synthetic(p, t)))
        if p["source"] == "serial":
            result["transcript"] = []
        yield result
        yield dict(event="restore", tag=tag, isolated=None, before=None, after=None,
                   retired=None, owner_released=None)


def evaluate(bundle, records, *, issue=False):
    p = bundle["profile"]
    require(encode(freeze(p)) == encode(bundle), "changed profile, trial or limit")
    records = iter(records)
    boots = set()
    rows = []
    failed = None
    blocked = set()
    line = 0
    for trial in bundle["requests"]:
        case = trial["case"]
        row = dict(case=case, trial=trial["name"], request=trial["request"], optional=trial["optional"])
        rows.append(row)
        if failed or trial.get("blocked"):
            row["status"] = "stopped" if failed else trial["blocked"]
            if not trial["optional"]:
                blocked.add(case)
            continue
        try:
            row["start_line"] = line + 1
            evidence = []

            def take(event, *fields):
                nonlocal line
                record = next(records, None)
                line += 1
                evidence.append(record)
                keys(record, ("event", "tag", *fields), f"missing or malformed {event}")
                require(record["event"] == event, f"out of order {event}")
                return record

            admission = take("admit", "setup", "greeting")
            tag = admission["tag"]
            require(type(tag) is dict and type(tag.get("boot")) is int
                    and 0 < tag["boot"] < 2**64 and tag["boot"] not in boots, "stale boot")
            require(encode(tag) == encode(dict(**identity(bundle, trial), boot=tag["boot"], generation=0)),
                    "wrong admission identity")
            boots.add(tag["boot"])
            compare(p, bundle["requests"][0], admission["setup"])
            greeting = f"campaign {tag['seal']} {p['firmware']} {tag['boot']} 0" if trial["send"] else ""
            require(admission["greeting"] == greeting, "wrong target greeting")
            expected = request_for(trial, tag)
            if issue:
                # Only an exact prefix ending in a fresh admission can issue.
                # A cut after the request is always an uncertain effect.
                sentinel = object()
                request = next(records, sentinel)
                if request is sentinel:
                    return expected
                evidence.append(request)
                line += 1
            else:
                request = take("request", "commands")
            require(encode(request) == encode(expected), "wrong command")
            fields = ["transcript"] if p["source"] == "serial" else []
            result = take("result", "elapsed_ms", "observation", *fields)
            require(encode(result["tag"]) == encode(tag) and type(result["elapsed_ms"]) is int
                    and 0 <= result["elapsed_ms"] <= p["limits"]["wait_ms"], "lost or late result")
            row["metrics"] = compare(p, trial, result["observation"])
            if p["source"] == "serial":
                transcript(p, trial, tag, result["observation"], result["transcript"])
            if trial["action"] == "Load":
                require(not row["metrics"]["misses"] and
                        row["metrics"]["bytes_s"] >= p["limits"]["min_bytes_s"], "load limit")
            restored = take("restore", "isolated", "before", "after", "retired", "owner_released")
            require(encode(restored["tag"]) == encode(tag) and restored["isolated"] is True
                    and restored["retired"] is True and restored["owner_released"] is True
                    and isinstance(restored["before"], str) and restored["before"] == restored["after"]
                    and re.fullmatch("(?:[0-9a-f]{2})+", restored["before"]), "restoration failed")
            row["status"] = "simulated" if p["source"] == "model" else "compared"
        except (ValueError, KeyError, TypeError, IndexError, ArithmeticError):
            failed = trial["request"]
            blocked.add(case)
            row["status"] = "failed"
        row["evidence"] = digest(evidence)
        row["end_line"] = line
    require(not issue, "no fresh admission or prior trial incomplete")
    if failed is None:
        require(next(records, None) is None, "duplicate or unexpected result")
    groups = {int(i): v for i, v in bundle["cases"].items()}
    baseline = "blocked" if blocked.intersection(groups[74]["dependencies"]) else "compared"
    if failed:
        baseline = "stopped"
    if p["source"] == "model" and baseline == "compared":
        baseline = "simulated"
    return dict(source=p["source"], physical_credit=False, profile_ref=digest(p), seal=bundle["seal"],
                part=p["part"], hz=p["hz"], limits=p["limits"], first_failure=failed,
                baseline=baseline, cases={str(i): c["output"] for i, c in bundle["cases"].items()},
                outside_scope=bundle["outside"], consumer_qualification="none",
                open_conflicts=["upper-alias", "launch-only", "extension-3", "extension-4", "eeprom-0"],
                rows=rows)


def import_records(path):
    with path.open(encoding="utf-8") as stream:
        while line := stream.readline(4_000_001):
            require(len(line) <= 4_000_000 and line.endswith("\n"), "truncated record")
            yield decode(line)


def campaign(mode, directory):
    require(directory is not None, "campaign needs --workspace")
    directory = directory.resolve()
    profile = directory / "profile.json"
    frozen = directory / "frozen.json"
    raw = directory / "private.jsonl"
    if mode == "sample":
        directory.mkdir(parents=True, exist_ok=True)
        write(profile, sample_profile())
        return
    bundle = freeze(read(profile))
    if mode == "prepare":
        from campaign_firmware import board_header
        require(not raw.exists() and not frozen.exists(), "use a fresh workspace")
        write(frozen, bundle)
        with (directory / "BoardConfig.h").open("x", encoding="utf-8") as output:
            output.write(board_header(bundle))
        with (directory / "worksheet.jsonl").open("x", encoding="utf-8") as out:
            for record in forms(bundle):
                out.write(encode(record) + "\n")
        return
    require(encode(read(frozen)) == encode(bundle), "changed campaign inputs")
    if mode == "issue":
        require(not (directory / "summary.json").exists(), "campaign closed")
        request = evaluate(bundle, import_records(raw), issue=True)
        path = directory / f"request-{request['tag']['request']}.json"
        write(path, request)
        print(encode(request))
        return
    if mode == "simulate":
        require(bundle["profile"]["source"] == "model", "fixture simulation refused")
        with raw.open("x", encoding="utf-8") as out:
            for record in model_records(bundle):
                out.write(encode(record) + "\n")
    summary = evaluate(bundle, import_records(raw))
    write(directory / "summary.json", summary)
    require(summary["first_failure"] is None, "campaign stopped, inspect private evidence")
    print(summary["baseline"], len(summary["rows"]), "trials, offline comparison only")
