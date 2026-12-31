"""Offline compatibility trial preparation and evidence replay for lan925x_hil."""
import json
import os
from pathlib import Path
import re
import sys

from campaign_trials import trials, synthetic, compare, probe_vector, startup_vector, digest, encode
from campaign_capture import blank, transcript
from campaign_options import (OPTIONS_APPROVALS, OPTIONS_EQUIPMENT, VARIANTS, admission_sample,
                              check_admission, check_intervals, check_profile, compare_option, definition,
                              MEASUREMENTS, fixed_vector, needs_fresh_boot, option_sample, option_trials,
                              sample_option)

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


def decode(text):
    def unique(pairs):
        obj = dict(pairs)
        require(len(obj) == len(pairs), "duplicate evidence key")
        return obj

    value = json.loads(text, object_pairs_hook=unique)
    encode(value)  # Reject non-finite numbers, including overflow.
    return value


def read(path):
    # Six exact-word trials each freeze four full-image comparisons
    # plus a single original profile. Retain the smaller request bound.
    limit = 28_000_000 if path.name == "frozen.json" else 4_000_000
    require(path.stat().st_size <= limit, "oversized campaign input")
    return decode(path.read_text(encoding="utf-8"))


def write(path, value, *, durable=False):
    with path.open("x", encoding="utf-8") as out:
        json.dump(value, out, indent=2, allow_nan=False)
        out.write("\n")
        if durable:
            out.flush()
            os.fsync(out.fileno())


PINS = dict(sck=12, mosi=11, miso=13, cs=10, irq=8, sync=9)
EQUIPMENT = ("scope", "reader", "peer", "load", "counter", "pulse", "pins", "partner",
             "isolated_irq", "fault_injector")
APPROVALS = ("observe", "scratch", "upper", "handoff", "irq", "irq_clock", "clock",
             "clock_write", "bench", "timer", "pins", "link", "eeprom", "load", "reset")
LIMITS = dict(rail_min_mv=3150, rail_max_mv=3450, rail_error_mv=5, startup_us=100000,
              reset_min_us=200, uncertainty_ps=100, margin_ps=1000, clock_error_ppm=1000,
              probe_pf=10, call_us=2000, irq_us=1000, jitter_ns=200, cable_ns=20,
              probe_ns=5, timer_error_us=120, period_us=2000, deadline_us=1500,
              recovery_us=200000, samples=8, bus_load_pct=20, cpu_load_pct=50,
              min_bytes_s=30000, wait_ms=15000, low_max_mv=400, high_min_mv=2500,
              cs_setup_ps=5000, cs_hold_ps=5000, cs_idle_ps=50000)
SAFETY = ("permission", "isolated_supply", "loads_inhibited", "ground_verified",
          "independent_recovery", "jumpers_verified", "exclusive_host", "strap_bias",
          "mux_reviewed", "test_levels", "reserved_levels", "jtag_levels", "calibrated",
          "stable_clock", "voltage_compatible", "supervisor_armed")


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
    image[4] = 100  # 1 us timed pulse. Zero selects the separate acknowledgement trial.
    image[6] = 1
    image[14] = image_crc(image)
    return dict(source="model", run="rehearsal", profile="example", board="synthetic-A",
                order=f"LAN{part}", marking="synthetic", errata="reviewed", adapter="s3-spi2",
                recovery="isolated supervisor", calibration="synthetic-01", partner="test-peer",
                assembly="synthetic assembly", schematic="synthetic drawing", build_word=0,
                idle_levels=dict(cs=1, sck=0, jtag=0, reserved=0, test=0),
                service_pads=dict(run=True, run_active_high=True, gpio0=True, gpio1=False,
                                  isolated_sync_input=True),
                build="synthetic-build", firmware=86, part=part, design=4660, silicon=22136,
                package="Tqfp80" if part == 9254 else "Qfn64", pdi=128, mode=0, hz=hz,
                ceiling_hz=41000000, external=True, address_bytes=1, chip_mode=0,
                straps=0 if part == 9252 else 192, image=image.hex(), debugger=False,
                pins=PINS.copy(), occupied=[0, 3, 19, 20, 43, 44, 45, 46],
                directions=dict(sck="out", mosi="out", miso="in", cs="out", irq="in", sync="in"),
                irq_drive="open-drain-low", sync_active_high=True, rail_mv=3300, magnetics_mv=3300,
                safety=dict.fromkeys(SAFETY, True), limits=LIMITS.copy(),
                equipment=list(EQUIPMENT), approvals=list(APPROVALS))


def keys(value, expected, message):
    require(type(value) is dict and set(value) == set(expected), message)


def optional_profile(name):
    return sample_option(sample_profile, name, image_crc)


def admit(p):
    optional = type(p) is dict and "option" in p
    if optional:
        require(type(p["option"]) is dict and type(p["option"].get("variant")) is str,
                "optional variant")
    reference = optional_profile(p["option"]["variant"]) if optional else sample_profile()
    declared = type(p) is dict and "fixture_declaration_sha256" in p
    if declared:
        require(p.get("source") == "serial" and type(p["fixture_declaration_sha256"]) is str
                and re.fullmatch("[0-9a-f]{64}", p["fixture_declaration_sha256"]), "fixture declaration digest")
        reference["fixture_declaration_sha256"] = ""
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
        if optional:
            require(all(not value.strip().lower().startswith("synthetic")
                        for value in p.values() if isinstance(value, str)),
                    "synthetic optional fixture identity")
        require(all(p[k] != reference[k] for k in ("board", "assembly", "schematic", "build",
                    "profile", "run", "marking", "calibration", "recovery")), "synthetic declaration")
        require(p["order"] != f"LAN{p['part']}" and p["errata"] != reference["errata"]
                and ("partner" not in p["equipment"] or p["partner"] != reference["partner"]),
                "incomplete part, errata or partner identity")
    keys(p["idle_levels"], reference["idle_levels"], "idle levels")
    require(all(type(v) is int and v in (0, 1) for v in p["idle_levels"].values())
            and p["idle_levels"]["cs"] == reference["idle_levels"]["cs"]
            and p["idle_levels"]["sck"] == reference["idle_levels"]["sck"]
            and p["idle_levels"]["test"] == 0
            and p["build_word"] == 0 and p["adapter"] == reference["adapter"], "invalid idle levels, adapter or ESC build")
    keys(p["service_pads"], reference["service_pads"], "service routing")
    require(all(type(v) is bool for v in p["service_pads"].values())
            and not p["service_pads"]["gpio1"], "GPIO1 must be excluded for the refusal")
    first = p["part"] == 9252
    packages = {9252: ("Qfn64", "Tqfp64"), 9253: ("Qfn64",), 9254: ("Tqfp80",)}
    require(p["package"] in packages[p["part"]] and 0 <= p["design"] < 65535
            and 0 <= p["silicon"] < 65535 and 0 < p["firmware"] < 2**32, "silicon identity")
    if optional:
        check_profile(p, reference, image_crc)
    else:
        require(p["pdi"] == 128 and p["external"] and p["mode"] == 0
                and p["hz"] in (20000000, 40000000) and p["hz"] <= p["ceiling_hz"] <= 80000000,
                "compatibility profile")
        require(re.fullmatch("[0-9a-f]+", p["image"]) and len(p["image"]) % 4 == 0, "image hex")
        image = bytes.fromhex(p["image"])
        large = p["address_bytes"] == 2
        require((large and 4096 <= len(image) <= 524288 or
                 p["address_bytes"] == 1 and 128 <= len(image) <= 2048)
                and image[0] == 128 and not image[1] & 129 and not image[2] & (255 if first else 248)
                and not (image[10] | image[11]) & (127 if first else 63)
                and not any(image[12:14]) and not image[15] and image[14] == image_crc(image),
                "external EEPROM layout or CRC")
        require(0 <= p["chip_mode"] <= 3 and not (first and p["chip_mode"] == 1), "CHIP_MODE")
        size = (4 if large else 0) if first else (232 if large else 192)
        require(0 <= p["straps"] <= (63 if first else 32767) and
                p["straps"] & (7 if first else 239) == size | p["chip_mode"], "strap conflict")
        # In two-port mode on 53/54 one pad supplies both sampled bits.
        require(first or p["chip_mode"] >= 2 or (p["straps"] >> 8) & 1 == p["chip_mode"],
                "100FD_A contradicts CHIP_MODE0")
        keys(p["pins"], PINS, "pin map")
        pins = list(p["pins"].values())
        require(all(type(i) is int and 0 <= i <= 48 and i not in range(22, 26)
                    for i in pins + p["occupied"]) and len(set(pins)) == len(pins)
                and len(set(p["occupied"])) == len(p["occupied"])
                and not set(pins).intersection(p["occupied"] + [0, 3, 19, 20, *range(26, 38), 43, 44, 45, 46])
                and (not p["debugger"] or not set(pins).intersection(range(39, 43)))
                and p["directions"] == reference["directions"] and p["irq_drive"] == "open-drain-low",
                "conflicting or unsupported pins")
    keys(p["safety"], SAFETY, "safety declaration")
    require(all(v is (not declared or k != "permission") for k, v in p["safety"].items()),
            "admission refused")
    for key, choices in (("equipment", EQUIPMENT + (OPTIONS_EQUIPMENT if optional else ())),
                         ("approvals", APPROVALS + (OPTIONS_APPROVALS if optional else ()))):
        values = p[key]
        require(all(v in choices for v in values) and len(values) == len(set(values)), key)
    require("observe" in p["approvals"] and "scope" in p["equipment"], "admission unavailable")
    limits = p["limits"]
    keys(limits, LIMITS, "missing or unknown limits")
    require(all(type(v) is int and 0 < v <= 10**9 for v in limits.values()), "invalid limits")
    require(limits["rail_min_mv"] + limits["rail_error_mv"] <= p["rail_mv"]
            <= limits["rail_max_mv"] - limits["rail_error_mv"]
            and p["rail_mv"] in (1800, 3300) and limits["probe_pf"] <= 30
            and 2250 <= p["magnetics_mv"] <= 3600
            and 9 * p["rail_mv"] <= 10 * limits["rail_min_mv"]
            and 10 * limits["rail_max_mv"] <= 11 * p["rail_mv"]
            and 1620 <= limits["rail_min_mv"] < limits["rail_max_mv"] <= 3600
            and limits["reset_min_us"] >= 200
            and limits["call_us"] <= 2000 and limits["recovery_us"] <= limits["wait_ms"] * 1000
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
    if optional:
        check_intervals(p)


def freeze(p, cases=None):
    admit(p)
    cases = plan()["cases"] if cases is None else cases
    optional = "option" in p
    admitted_case = definition(p)[0] if optional else None
    selected = [c for c in cases if c["id"] in (65, admitted_case)] if optional else [
        c for c in cases if c["prepare"] == 86]
    selected_ids = {c["id"] for c in selected}
    groups = {c["id"]: dict(output=c["output"], dependencies=[i for i in c["depends_on"] if i in selected_ids],
                            inventory=[row[1:] for row in c["inventory"] if row[0] == f"LAN{p['part']}"])
              for c in selected}
    requests = [next(trials(p)), *option_trials(p)] if optional else list(trials(p))
    require({t["case"] for t in requests} | (set() if optional else {74}) == groups.keys(),
            "missing campaign case")
    if optional:
        # Case 65's rail and idle checks remain applicable, with the selected
        # transport's exact independent signal names and package declaration.
        requests[0]["instructions"][1] = ("Compare the independently identified board, image, straps, "
                                             "pin directions, idle levels and rail/reset records.")
        requests[0]["expected"].update(idle_cs=p["idle_levels"]["cs"], idle_sck=p["idle_levels"]["sck"],
                                       pin_map_ref=p["option"]["pin_map_ref"], medium_ref=p["option"]["medium_ref"])
        require("reader" in p["equipment"], "independent image reader unavailable")
    require(len({t["name"] for t in requests}) == len(requests), "duplicate trial")
    unavailable = set()
    for number, trial in enumerate(requests, 1):
        case = trial["case"]
        # Preserve unresolved silicon exclusions even with missing equipment.
        if not (optional and trial.get("blocked")):
            if any(dep in unavailable for dep in groups[case]["dependencies"]):
                trial["blocked"] = "dependency"
            elif not set(trial["permissions"]) <= set(p["approvals"]):
                trial["blocked"] = "not-authorized" if optional else "denied"
            elif not set(trial["equipment"]) <= set(p["equipment"]):
                trial["blocked"] = "not-fitted" if optional else "unavailable"
        if trial.get("blocked") and not trial["optional"]:
            unavailable.add(case)
        trial["request"] = number
        trial["restore_bytes"] = restore_channels(trial)
        trial["preflight"] = preflight(trial)
        if not trial.get("blocked"):
            trial["send"] = commands(p, trial)
    vectors = dict(probe_mosi=probe_vector(p), startup=startup_vector(p)) if not optional else {
        t["name"]: fixed_vector(t, option_sample(p, t))
        for t in requests[1:] if not t.get("blocked")}
    body = dict(profile=p, cases=groups, requests=requests, vectors=vectors,
                outside=[c["id"] for c in cases if c["id"] not in selected_ids])
    return dict(**body, seal=digest(body))


def preflight(trial):
    """Independent conditions that must be recorded before issuing the selector."""
    action = trial["action"]
    checks = ["limits_approved", "inputs_calibrated", "capture_armed", "owner_exclusive"]
    if "peer" in trial["equipment"]:
        checks.append("peer_script_ready")
    if trial["name"] == "direct-manager":
        checks += ["sm0_buffered_receive", "fmmu0_mapping_verified", "peer_handoff_complete"]
    elif "scratch" in trial["permissions"]:
        checks += ["managers_disabled", "scratch_reserved"]
    if "reset" in trial["permissions"]:
        checks.append("reset_scope_isolated")
    if action in ("Launch", "Extension"):
        checks += ["frames_reviewed", "engine_idle", "controller_closed"]
    if action in ("Monitor", "Timer"):
        checks += ["irq_gate_safe", "timer_stopped", "no_pending_causes"]
    if action == "IrqClock":
        checks.append("irq_disconnected")
    if action == "Pin":
        checks += ["benign_load", "automatic_led", "gpo_low"]
    if action in ("Latch", "Pulse"):
        checks.append("route_verified")
    if action in ("ClockWrite", "Start", "Extension"):
        checks.append("clock_outputs_isolated")
    if action == "Link":
        checks.append("mi_assigned")
    if action == "Eeprom":
        checks.append("ownership_verified")
    case = trial["case"]
    if case >= 75:
        checks += ["image_from_independent_reader", "directions_measured", "current_limit_set"]
        if "bench" in trial["permissions"]:
            checks += ["frames_reviewed", "isolated_raw_access"]
        if case == 75:
            checks += ["companion_link_verified", "cable_identified", "link_and_detection_verified"]
        if case == 76:
            checks += ["sacrificial_media", "separate_approval", "backup_restore_verified",
                       "exact_word_approved", "assignment_protection_busy_verified"]
        if case == 79:
            checks += ["direct_baseline_verified", "reset_dummy_counts_verified"]
        if case == 77:
            checks += ["wake_route_free", "packet_controls_reviewed", "clock_consumers_isolated"]
            if trial["expected"].get("stage") == "sleep-access":
                checks += ["host_disconnected", "controller_closed"]
            elif "cause" in trial["expected"]:
                checks += ["stale_flags_cleared", "other_sources_masked", "receivers_quiescent"]
        if trial["expected"].get("option") == "waitack" or trial["expected"].get("wait") not in (None, "fixed"):
            checks += ["wait_idle_measured", "wait_drive_measured", "wait_margin_measured"]
        if case in (80, 81, 82, 83):
            checks += ["initial_interface_verified", "supervisor_retirement_available"]
        if case == 81:
            checks += ["strobes_inactive_during_boot", "other_hosts_disconnected"]
        if case == 82:
            checks.append("lower_clock_verified" if trial["expected"]["hz"] > 5000000 else "low_clock_selected")
            if trial["action"] == "External":
                checks.append("host_disconnected")
        if case == 83:
            checks += ["emulation_straps_verified", "known_boot_recovery_available"]
            if trial["expected"]["selector"] == 0:
                checks.append("csr_tail_at_most_2us_verified")
        if case in (84, 85):
            checks += ["host_disconnected", "output_loads_isolated"]
        if case == 85:
            checks += ["isolation_verified", "never_drive_pins_verified"]
            if "scan" in trial["permissions"]:
                checks.append("scan_separately_permitted")
                checks.append("test_mode_isolated" if trial["name"] == "board-scan" else "scan_disconnected")
    return dict.fromkeys(checks, True)


def restore_channels(t):
    """Lengths of the operator/peer's saved, non-consuming state, in bytes."""
    action, name = t["action"], t["name"]
    fields = dict(idle_levels=5)
    if "option_restore" in t:
        fields.update(t["option_restore"])
    if action in ("Fifo", "Cut"):
        address, size, _ = t["args"]
        fields.update(scratch=size + int(address % 4096 != 0) + int((address + size) % 4096 != 0))
    elif action in ("Load", "Fault", "Reset"):
        fields.update(scratch=t["args"][0] + 2 if action == "Load" else 64, peer_map=8)
    elif name in ("reference", "user-ram", "upper-alias"):
        fields.update(scratch={"reference": 1, "user-ram": 4, "upper-alias": 3}[name])
    elif t["case"] == 69:
        fields.update(sm0_settings=7, fmmu0=16, peer_ownership=1, al_status_code=4)
    elif name.endswith("-expiry"):
        fields.update(divider_and_counts=6, refresh_manager=7)
    elif action in ("Monitor", "Timer", "IrqClock"):
        fields.update(irq_cfg_and_enable=8, gpt_cfg=4, irq_connection=1)
        if action == "Monitor":
            fields.update(al_mask=4)
    elif t["case"] == 71:
        fields.update(clock_owner_activation=2, cycle_times=8, latch_controls=2, routes=1)
        if action in ("ClockWrite", "Start", "Extension"):
            fields.update(peer_clock_settings=24)
    elif action == "Pin":
        fields.update(led_override=1, gpio_outputs=2, direction_and_drains=2)
    elif action in ("Link", "WrongPort"):
        fields.update(mi_owner=1, links=2)
    elif action == "Eeprom":
        fields.update(eeprom_assignment=2)
    return fields


def saved_state(p, trial):
    state = {k: "00" * n for k, n in trial["restore_bytes"].items()}
    if "eeprom_image" in state:
        state["eeprom_image"] = p["image"]
    if "loaded_words" in state:
        state["loaded_words"] = p["image"][:32]
    state["idle_levels"] = bytes(p["idle_levels"][k] for k in sorted(p["idle_levels"])).hex()
    return state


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


def observation(p, trial):
    if trial["case"] == 65 and "option" in p:
        result = synthetic(p, trial)
        result["option_setup"] = admission_sample(p)
        return result
    return option_sample(p, trial) if trial["case"] >= 75 else synthetic(p, trial)


def compare_capture(p, trial, data):
    if trial["case"] == 65 and "option" in p:
        data = data.copy()
        check_admission(p, data.pop("option_setup", None))
    if trial["case"] == 65 and "fixture_declaration_sha256" in p:
        # Declared interlocks describe the setup. The observation records
        # permission obtained separately through the attended gate.
        expected = trial["expected"]
        trial = dict(trial, expected=dict(expected, safety=dict(expected["safety"], permission=True)))
    if trial["case"] >= 75:
        return compare_option(p, trial, data)
    return compare(p, trial, data)


def model_records(bundle):
    p = bundle["profile"]
    require(p["source"] == "model", "synthetic input requires model profile")
    for trial in bundle["requests"]:
        if trial.get("blocked"):
            continue
        tag = dict(**identity(bundle, trial), boot=10000 + trial["request"], generation=0)
        greeting = f"campaign {tag['seal']} {p['firmware']} {tag['boot']} 0" if trial["send"] else ""
        saved = saved_state(p, trial)
        recovery = (dict(previous_boot=tag["boot"] - 1, reset_us=1200)
                    if needs_fresh_boot(trial) else {})
        yield dict(event="admit", tag=tag, setup=observation(p, bundle["requests"][0]),
                   saved=saved, preflight=trial["preflight"].copy(), greeting=greeting, **recovery)
        yield request_for(trial, tag)
        yield dict(event="result", tag=tag, elapsed_ms=7000, observation=observation(p, trial))
        yield dict(event="restore", tag=tag, isolated=True, before=saved.copy(), after=saved.copy(),
                   retired=True, owner_released=True)


def forms(bundle):
    for t in bundle["requests"]:
        if t.get("blocked"):
            continue
        tag = dict(**identity(bundle, t), boot=None, generation=0)
        p = bundle["profile"]
        saved = blank(saved_state(p, t))
        recovery = dict(previous_boot=None, reset_us=None) if needs_fresh_boot(t) else {}
        yield dict(event="admit", tag=tag, setup=blank(observation(p, bundle["requests"][0])),
                   saved=saved, preflight=blank(t["preflight"]), greeting=None, **recovery)
        yield dict(event="request", tag=tag, commands=t["send"])
        result = dict(event="result", tag=tag, elapsed_ms=None, observation=blank(observation(p, t)))
        if p["source"] == "serial":
            result["transcript"] = []
        yield result
        yield dict(event="restore", tag=tag, isolated=None, before=saved, after=saved,
                   retired=None, owner_released=None)


def evaluate(bundle, records, *, issue=False, issued=None, cases=None, capture_directory=None):
    p = bundle["profile"]
    require(encode(freeze(p, cases)) == encode(bundle), "changed profile, trial or limit")
    records = iter(records)
    boots = set()
    rows = []
    failed = None
    blocked = set()
    interrupted = None
    line = 0
    last = None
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

            def take(event, *fields, optional=()):
                nonlocal line
                record = next(records, None)
                line += 1
                evidence.append(record)
                extra = tuple(k for k in optional if isinstance(record, dict) and k in record)
                keys(record, ("event", "tag", *fields, *extra), f"missing or malformed {event}")
                require(record["event"] == event, f"out of order {event}")
                return record

            recovery_fields = ("previous_boot", "reset_us") if needs_fresh_boot(trial) else ()
            admission = take("admit", "setup", "preflight", "saved", "greeting", *recovery_fields)
            tag = admission["tag"]
            require(type(tag) is dict and type(tag.get("boot")) is int
                    and 0 < tag["boot"] < 2**64 and tag["boot"] not in boots, "stale boot")
            require(encode(tag) == encode(dict(**identity(bundle, trial), boot=tag["boot"], generation=0)),
                    "wrong admission identity")
            boots.add(tag["boot"])
            compare_capture(p, bundle["requests"][0], admission["setup"])
            require(encode(admission["preflight"]) == encode(trial["preflight"]), "unconfirmed trial setup")
            saved = admission["saved"]
            keys(saved, trial["restore_bytes"], "missing restoration channel")
            require(saved["idle_levels"] == saved_state(p, trial)["idle_levels"] and
                    all(type(saved[k]) is str and len(saved[k]) == 2 * size and
                        re.fullmatch("[0-9a-f]+", saved[k]) for k, size in trial["restore_bytes"].items()),
                    "invalid saved setup")
            for channel in ("eeprom_image", "loaded_words"):
                if channel in saved:
                    require(saved[channel] == saved_state(p, trial)[channel], "backup does not match image")
            greeting = f"campaign {tag['seal']} {p['firmware']} {tag['boot']} 0" if trial["send"] else ""
            require(admission["greeting"] == greeting, "wrong target greeting")
            if recovery_fields:
                require(last is not None and type(admission["previous_boot"]) is int and
                        admission["previous_boot"] == last[0]["boot"] and
                        type(admission["reset_us"]) is int and
                        0 < admission["reset_us"] <= p["limits"]["recovery_us"] and
                        last[1].get("retired_us", 0) <= admission["reset_us"],
                        "independent reset or retirement missing before recovery request")
            elif "option" in p and last and last[1].get("retired_us", 0):
                raise ValueError("missing new boot after interruption")
            expected = request_for(trial, tag)
            # Only an exact prefix ending in a fresh admission can issue.
            # A cut after the request is always an uncertain effect.
            sentinel = object()
            request = next(records, sentinel)
            if issue and request is sentinel:
                return expected
            if request is sentinel:
                request = None
            evidence.append(request)
            line += 1
            if (p["source"] == "serial" and trial["send"] and isinstance(request, dict)
                    and request.get("transport") == "serial"):
                require(capture_directory is not None, "missing serial capture directory")
                expected["transport"] = "serial"
            if isinstance(request, dict) and request.get("acquisition") == "equipment":
                expected["acquisition"] = "equipment"
            if isinstance(request, dict) and request.get("workflow") == "operator":
                require(p["source"] == "serial" and request.get("acquisition") == "equipment"
                        and bool(trial["send"]) == (request.get("transport") == "serial"),
                        "missing guided acquisition or transport")
                expected["workflow"] = "operator"
            require(encode(request) == encode(expected), "wrong command")
            if p["source"] == "serial":
                require(issued is not None, "missing request ledger")
                require(encode(issued(trial["request"])) == encode(request), "unissued or changed request")
            elif capture_directory is not None:
                # Ordinary model rehearsals have no issuance ledger. An explicit
                # equipment request must match it even if the exports disappear.
                ledger = capture_directory / f"request-{trial['request']}.json"
                if "acquisition" in request or ledger.exists():
                    require(ledger.is_file() and encode(read(ledger)) == encode(request),
                            "unissued or changed model request")
            fields = ["transcript"] if p["source"] == "serial" else []
            result = take("result", "elapsed_ms", "observation", *fields, optional=("equipment", "measurement"))
            require(encode(result["tag"]) == encode(tag) and type(result["elapsed_ms"]) is int
                    and 0 < result["elapsed_ms"] <= p["limits"]["wait_ms"], "lost or late result")
            row["metrics"] = compare_capture(p, trial, result["observation"])
            data = result["observation"]
            if "option" in p:
                if case >= 75:
                    setup = admission["setup"]["option_setup"]
                    require(data["current_peak_ua"] <= setup["supply_limit_ua"],
                            "exceeded admitted supply limit")
                    if "pull_ohms" in data:
                        require(data["pull_ohms"] == setup["wait_electrical"]["pull_ohms"],
                                "WAIT_ACK pull changed after admission")
                if case == 80 and data["restored_scratch_hex"]:
                    require(data["restored_scratch_hex"] == saved["scratch"][2:-2],
                            "lane readback differs from saved scratch")
                if recovery_fields:
                    require(all(data[key] == admission[key] for key in recovery_fields),
                            "unverified optional recovery")
            elif interrupted:
                previous, cut = interrupted
                recovery = data["validated_us"] - cut["fault_us"]
                require(trial["name"] == previous["name"] + "-revalidate"
                        and data["interrupted_boot"] == previous["boot"]
                        and data["reset_us"] == cut["transitions_us"][-1]
                        and data["validated_us"] >= data["ready_us"]
                        and data["validated_us"] - data["reset_us"] >= sum(data["call_us"])
                        and recovery <= p["limits"]["recovery_us"], "unverified recovery")
                row["metrics"].update(recovery_us=recovery, interrupted_request=previous["request"],
                                      duration_us=data["validated_us"] - data["reset_us"])
                interrupted = None
            elif trial["action"] in ("Cut", "Fault"):
                interrupted = (tag, data)
            require(row["metrics"].get("duration_us", 0) <= result["elapsed_ms"] * 1000,
                    "result precedes measurement")
            if p["source"] == "serial":
                transcript(p, trial, tag, result["observation"], result["transcript"])
                if capture_directory is not None:
                    from campaign_transport import check_capture
                    check_capture(capture_directory, request, result["transcript"], p["limits"]["wait_ms"])
            if trial["action"] == "Load":
                require(not row["metrics"]["misses"] and
                        row["metrics"]["bytes_s"] >= p["limits"]["min_bytes_s"], "load limit")
            restored = take("restore", "isolated", "before", "after", "retired", "owner_released")
            equipment = capture_directory is not None and (capture_directory / f"equipment-{trial['request']}").exists()
            if request.get("acquisition") == "equipment" or equipment or "equipment" in result:
                require(equipment and request.get("acquisition") == "equipment", "missing equipment binding or exports")
                from campaign_equipment import evidence as equipment_evidence
                try:
                    captured = equipment_evidence(capture_directory, bundle, trial, admission, request,
                                                  duration_us=row["metrics"].get("duration_us", 0))
                except OSError as error:
                    raise ValueError("unavailable equipment input") from error
                require(encode(captured) == encode((result, restored)), "changed equipment observation or restoration")
                if request.get("workflow") == "operator":
                    measured = capture_directory / f"operator-measurement-{trial['request']}.json"
                    require(read(measured) == dict(request=digest(request), measurement=result["measurement"]),
                            "missing or changed operator measurement")
            else:
                require("measurement" not in result, "unexpected operator measurement")
            require(encode(restored["tag"]) == encode(tag) and restored["isolated"] is True
                    and restored["retired"] is True and restored["owner_released"] is True
                    and saved == restored["before"] == restored["after"], "restoration failed")
            row["status"] = "simulated" if p["source"] == "model" else "compared"
            last = (tag, data)
        except (ValueError, KeyError, TypeError, IndexError, ArithmeticError, AttributeError, OSError):
            failed = trial["request"]
            blocked.add(case)
            row["status"] = "failed"
        row["evidence"] = digest(evidence)
        row["end_line"] = line
    require(not issue, "no fresh admission or prior trial incomplete")
    if failed is None:
        require(interrupted is None, "missing fresh validation")
        require("option" not in p or not last or not last[1].get("retired_us", 0),
                "missing optional fresh validation")
        sentinel = object()
        require(next(records, sentinel) is sentinel, "duplicate or unexpected result")
    groups = {int(i): v for i, v in bundle["cases"].items()}
    required = groups[74]["dependencies"] if 74 in groups else groups.keys()
    baseline = "blocked" if blocked.intersection(required) else "compared"
    if failed:
        baseline = "stopped"
    if p["source"] == "model" and baseline == "compared":
        baseline = "simulated"
    proof = {}
    for i, group in groups.items():
        scope = [r for r in rows if r["case"] == i]
        statuses = sorted({r["status"] for r in scope})
        proof[str(i)] = dict(output=group["output"], results=statuses if i != 74 else [baseline],
                             exclusions=[r["request"] for r in scope
                                         if bundle["requests"][r["request"] - 1].get("blocked")],
                             inventory_entries=len(group["inventory"]))
    option_summary = {"variant": p["option"]["variant"]} if "option" in p else {}
    return dict(**option_summary, source=p["source"], physical_credit=False, profile_ref=digest(p), seal=bundle["seal"],
                part=p["part"], design=p["design"], silicon=p["silicon"], pdi=p["pdi"],
                build_ref=digest(p["build"]), image_ref=digest(p["image"]), proof=proof,
                hz=p["hz"], limits=p["limits"], first_failure=failed,
                baseline=baseline, cases={str(i): c["output"] for i, c in bundle["cases"].items()},
                outside_scope=bundle["outside"], consumer_qualification="none",
                open_conflicts=(["signal-quality"] if option_summary else
                                ["upper-alias", "launch-only", "extension-3", "extension-4", "eeprom-0"]),
                rows=rows)


def import_records(path):
    # EEPROM maintenance has four copies of the admitted image. At 512 KiB
    # each, their hex payload alone exceeds four million characters.
    limit = 5_000_000
    with path.open(encoding="utf-8") as stream:
        while line := stream.readline(limit + 1):
            require(len(line) <= limit and line.endswith("\n"), "truncated record")
            yield decode(line)


def authorization_template(bundle):
    from campaign_bundle import fixture_ref
    return dict(operator=None, bundle=None, profile_seal=bundle["seal"], fixture_ref=fixture_ref(bundle["profile"]),
                firmware_sha256=None, prerequisites={})


def write_preparation(directory, bundle):
    from campaign_firmware import board_header, option_flags
    from campaign_bundle import baseline_flags
    require(not (directory / "private.jsonl").exists() and not (directory / "frozen.json").exists(),
            "use a fresh workspace")
    write(directory / "frozen.json", bundle)
    with (directory / "BoardConfig.h").open("x", encoding="utf-8") as output:
        output.write(board_header(bundle))
    p = bundle["profile"]
    flags = option_flags(p) if "option" in p else baseline_flags(bundle)
    with (directory / "build-flags.txt").open("x", encoding="utf-8") as output:
        output.writelines(flag + "\n" for flag in flags)
    if p["source"] == "serial":
        write(directory / "authorization-template.json", authorization_template(bundle))
    with (directory / "worksheet.jsonl").open("x", encoding="utf-8") as out:
        for record in forms(bundle):
            out.write(encode(record) + "\n")


def campaign(mode, directory, variant=None, *, cases=None, equipment=False):
    require(directory is not None, "campaign needs --workspace")
    directory = directory.resolve()
    profile = directory / "profile.json"
    frozen = directory / "frozen.json"
    raw = directory / "private.jsonl"
    if mode == "sample":
        directory.mkdir(parents=True, exist_ok=True)
        write(profile, optional_profile(variant) if variant else sample_profile())
        return
    bundle = freeze(read(profile), cases)
    if mode == "prepare":
        require("fixture_declaration_sha256" not in bundle["profile"], "prepare with campaign_fixture.py")
        write_preparation(directory, bundle)
        return
    require(encode(read(frozen)) == encode(bundle), "changed campaign inputs")
    # Check the final request as well. A replay has no following issue
    # step to detect an unissued or changed last command.
    def issued(number):
        return read(directory / f"request-{number}.json")

    if mode == "issue":
        require(bundle["profile"]["source"] == "model", "serial issuance requires the attended bundle gate")
        require(not (directory / "summary.json").exists(), "campaign closed")
        request = evaluate(bundle, import_records(raw), issue=True, issued=issued, cases=cases,
                           capture_directory=directory)
        if equipment:
            request["acquisition"] = "equipment"
        path = directory / f"request-{request['tag']['request']}.json"
        write(path, request)
        print(encode(request))
        return
    if mode == "simulate":
        require(bundle["profile"]["source"] == "model", "fixture simulation refused")
        with raw.open("x", encoding="utf-8") as out:
            for record in model_records(bundle):
                out.write(encode(record) + "\n")
    if bundle["profile"]["source"] == "serial":
        from campaign_bundle import attended_result
        summary, _ = attended_result(directory, bundle, None, cases, offline=True)
    else:
        summary = evaluate(bundle, import_records(raw), issued=issued, cases=cases, capture_directory=directory)
    write(directory / "summary.json", summary)
    require(summary["first_failure"] is None, "campaign stopped, inspect private evidence")
    print(summary.get("variant", "compatibility"), summary["baseline"], len(summary["rows"]),
          "trials, offline comparison only")
