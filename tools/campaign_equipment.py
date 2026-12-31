"""Import bounded, independently timed campaign equipment exports."""

from collections import deque
from itertools import chain
from os import fstat, scandir
import re

import campaign as c
import campaign_bundle as cb
from campaign_options import expects_stop, silent_control


US = 1_000_000  # picoseconds
MAX_EXPORT = 8_000_000
MAX_TOTAL = 32_000_000
MAX_STAMP = 2**63 - 1
REFERENCE = re.compile(r"[ -~]{1,160}")
ADAPTER = dict(scope="scope-or-logic", supervisor="power-or-supervisor",
               peer="ethercat-peer", **{"external-host": "external-host"})
PEER = {"master", "receiver", "producer", "published_indices", "published", "images_hex", "al_status_code",
        "initial_hex", "changed_hex", "restored_hex", "request", "old_address", "new_address",
        "expiry_us", "pdi_counters", "process_counters", "stopped_us", "continuing_us", "al",
        "assignment", "locked", "reference_locked", "high", "low", "comparison_magnitude_ns", "owner",
        "scratch_hex", "access", "old_writes", "replayed", "before_hex", "after_hex",
        "guards_before", "guards_after"}
SUPERVISOR = {"fault_us", "retired_us", "last_edge_us", "sdk_retired", "supervisor_release",
              "isolated_before_scan", "outputs_inhibited", "release_failures", "current_peak_ua",
              "rail_mv", "analog_mv", "core_mv", "magnetics_mv", "uncertainty_mv",
              "option_setup.peak_current_ua", "option_setup.supply_limit_ua", "power_ps", "reset_exit_ps",
              "reset_us", "rails_to_release_us", "reset_assert_us", "transitions_us", "idle_after_reset"}
HOST = {"mosi", "frames", "frames_tx", "frames_rx", "payload_hex", "miso_hex", "data_hex", "addresses",
        "address_phases", "index_words", "be_levels", "data_words", "access_ns", "host_release_ns",
        "strobe_ns", "handshake", "wait", "wait_bytes", "ready_to_sample_ns", "address_to_data_ns"}
INSTRUMENT_FIELDS = {
    "counter": {"cycles", "gate_us", "clock_counts", "frequency_hz", "interval_us", "expiries_us"},
    "isolated_irq": {"disconnected", "restored"},
    "pins": {"levels_mv", "line_setup_ns", "line_hold_ns", "pin_order", "pin_edges", "package_pins", "host_edges",
             "pad_patterns", "pads_after_reset_or_link", "output_final", "connections", "fx_strap_mv"},
    "pulse": {"reference_ns", "trigger_ns", "load_edges", "latch0_ns", "assert_us", "repeat_assert_us",
              "outvalid_edges", "input_sample_us", "clock_pairs_ns"},
    "load": {"task_load", "irq_load", "cpu_us", "competing_bus_us", "cpu_pct", "bus_pct"},
    "fault_injector": {"cut_at", "fault_us", "cause", "cut_address", "cut_bytes"},
    "cable": {"cable", "cable_cm"},
    "packet": {"packet_hex", "stimulus_us", "other_stimuli"},
    "scan": {"jtag_id", "scan_disconnected"},
    "partner": {"initial_links", "observed_links", "final_links", "forwarded", "peer_mbps",
                "peer_full_duplex", "peer_errors"},
}


def channel(field, roles, trial):
    if trial["action"] == "IrqClock" and field == "gate_us":
        return "scope"
    if trial["action"] == "Manager" and field in ("producer", "receiver"):
        peer_field = "receiver" if trial["args"][0] else "producer"
        return "peer" if field == peer_field else "scope"
    if trial["case"] == 77 and field in ("port", "cause"):
        return "partner"
    if "reader" in roles and field in {"reader_hex", "option_setup.reader_hex", "config_hex"}:
        return "reader"
    if "programmer" in roles and field in {"equipment_backup_hex", "readback_hex", "restored_hex"}:
        return "programmer"
    if "external-host" in roles and field in HOST:
        return "external-host"
    if "peer" in roles and (field in PEER or field.startswith(("peer_", "network_"))):
        return "peer"
    if "partner" in roles and field.startswith(("partner", "companion")):
        return "partner"
    if "current" in roles and field in {"currents_ua", "current_peak_ua", "pre_access_ua"}:
        return "current"
    for role, fields in INSTRUMENT_FIELDS.items():
        if role in roles and field in fields:
            return role
    return "supervisor" if field in SUPERVISOR else "scope"


def unit(field):
    suffix = field.rsplit("_", 1)[-1]
    return {"ps": "ps", "ns": "ns", "us": "us", "hz": "Hz", "mv": "mV", "ua": "uA",
            "ohms": "ohm", "pf": "pF", "mbps": "Mbit/s", "cm": "cm", "pct": "%",
            "hex": "hex"}.get(suffix, "worksheet")


def required_stimuli(trial, roles):
    # Recovery permissions alone do not mean a drive occurred. Require
    # explicit logs for external frames, injected stops and named stimuli.
    drives = {
        "probe-reset": ["reset"], "probe-loaded": ["load"], "reference": ["scratch"],
        "digital-walking-in": ["pins"], "digital-walking-out": ["pins"],
        "digital-reset": ["reset", "pins"], "digital-link-loss": ["link", "pins"],
        "board-scan": ["scan"], "board-reset": ["reset"], "board-power-loss": ["power"],
    }.get(trial["name"], [])
    if trial["action"] == "Link" or trial["name"].startswith("board-link-"):
        drives.append("link")
    if trial["action"] in ("Rollover", "Difference", "Latch", "Pulse"):
        drives.append("clock")
    if trial["action"] in ("Fifo", "UserRam", "Alias"):
        drives.append("scratch")
    if trial["case"] == 69 or (trial["action"] == "Monitor" and trial["expected"]["al"]):
        drives.append("handoff")
    if trial["case"] == 77 and "cause" in trial["expected"]:
        drives.append("wake")
    if trial["name"] == "eeprom-cold-restore":
        drives.append("power")
    if trial["action"] in ("Load", "Fault", "Reset"):
        drives.append("load")
    if "external-host" in roles and not silent_control(trial):
        drives.append("external-host")
    if trial["action"] in ("Cut", "Fault"):
        drives.append("fault-inject")
    elif expects_stop(trial):
        drives.append("bus-fault")
    return drives


# Some instruments verify a quiet control or an independent reference
# without a corresponding result field in the firmware worksheet.
QUIET_CHANNELS = {"peer": "peer_writes", "fault_injector": "injections", "load": "load_events",
                  "partner": "link_changes"}


def extra_channels(roles, trial):
    for role, schema in roles.items():
        fields = schema["fields"]
        if role == "reader" and not fields:
            fields["preflight_image_hex"] = "hex"
        elif role == "pulse" and trial["action"] == "Difference":
            fields["offset_ns"] = "ns"
        elif role == "counter" and trial["expected"].get("stage") == "sleep-access":
            fields.update(sleep_gate_us="us", sleep_cycles="cycles")
        elif not fields and role != "supervisor":
            fields[QUIET_CHANNELS[role]] = "count"


def check_extra_channels(p, trial, observation):
    for field in QUIET_CHANNELS.values():
        if field in observation:
            value = observation.pop(field)
            c.require(type(value) is int and value == 0, "unexpected activity during quiet control")
    if "preflight_image_hex" in observation:
        c.require(observation.pop("preflight_image_hex") == p["image"], "wrong independent preflight image")
    if "offset_ns" in observation:
        c.require(c.encode(observation.pop("offset_ns")) == c.encode(observation["peer_ns"]),
                  "disputed clock stimulus")
    if "sleep_gate_us" in observation:
        gate, cycles = observation.pop("sleep_gate_us"), observation.pop("sleep_cycles")
        stopped = trial["expected"]["mode"] == 3 and p["part"] != 9252
        ppm = p["option"]["limits"]["clock25_error_ppm"]
        c.require(stamp(gate) and 0 < gate <= observation["elapsed_us"] and stamp(cycles)
                  and (cycles == 0 if stopped else abs(cycles - 25 * gate) * 10**6 <= ppm * 25 * gate),
                  "invalid pre-access clock gate")


def contract(bundle, number):
    c.require(type(number) is int and 1 <= number <= len(bundle["requests"]), "unknown equipment trial")
    trial = bundle["requests"][number-1]
    p = bundle["profile"]
    result = dict(case=trial["case"], request=number, name=trial["name"])
    if trial.get("blocked"):
        return dict(result, excluded=trial["blocked"])
    roles = set(trial["equipment"]) | {"supervisor"}
    if trial["case"] == 65 and "option" in p:
        roles.add("reader")
    # A disconnected S3 can also require a separate host for one control.
    if (trial["action"] == "External" and trial["case"] != 65
            and (trial["case"] in (77, 82) or p["adapter"].startswith("external-"))):
        roles.add("external-host")
    roles = {role: dict(adapter=ADAPTER.get(role, "worksheet-export"), fields={}) for role in sorted(roles)}
    # Read the worksheet shape only. Values always come from the source exports.
    for key, value in c.observation(p, trial).items():
        fields = [f"{key}.{member}" for member in value] if key == "option_setup" else [key]
        for field in fields:
            roles[channel(field, roles, trial)]["fields"][field] = unit(field)
    extra_channels(roles, trial)
    limits = p["limits"]
    required = required_stimuli(trial, roles)
    actions = sorted((set(trial["permissions"]) - {"observe"}) | set(required))
    return dict(result, roles=roles, actions=actions, required_stimuli=required,
                target_commands=bool(trial["send"]),
                preflight=trial["preflight"], restore=trial["restore_bytes"],
                limits_ps=dict(setup=limits["startup_us"] * US, capture=limits["wait_ms"] * 1000 * US,
                               abort=limits["recovery_us"] * US, restore=limits["recovery_us"] * US,
                               skew=2 * limits["uncertainty_ps"]))


def stamp(value):
    return type(value) is int and 0 <= value <= MAX_STAMP


def reference(value):
    return isinstance(value, str) and REFERENCE.fullmatch(value) and value.strip()


def export_reader(directory):
    # Archive references bind exact bytes rather than a canonicalized copy.
    fingerprints = {}
    total = 0

    def read(name, *, binary=False):
        nonlocal total
        path = directory / name
        c.require(path.is_file() and path.resolve() == path, "missing or linked equipment export")
        with path.open("rb") as stream:
            # A fixed MAX_EXPORT request allocates 8 MB for every small file.
            size = fstat(stream.fileno()).st_size
            raw = stream.read(min(size, MAX_EXPORT) + 1)
        total += len(raw)
        c.require(0 < len(raw) <= MAX_EXPORT and total <= MAX_TOTAL, "empty or oversized equipment export")
        c.require(len(raw) == size, "equipment export changed while reading")
        fingerprints[name] = cb.sha256(raw).hexdigest()
        return raw if binary else c.decode(raw.decode("utf-8"))

    return read, fingerprints


def checked_clock(row, declared, limits):
    c.keys(declared, ("instrument", "calibration", "offset_ps", "uncertainty_ps", "valid_ps"),
           "missing instrument calibration")
    c.require(all(reference(declared[k]) for k in ("instrument", "calibration"))
              and all(c.encode(row[k]) == c.encode(declared[k]) for k in ("instrument", "calibration", "uncertainty_ps")),
              "wrong instrument or calibration")
    error = row["uncertainty_ps"]
    offset = declared["offset_ps"]
    valid = declared["valid_ps"]
    c.require(stamp(error) and 0 < error <= limits["skew"] // 2 and type(offset) is int
              and abs(offset) <= MAX_STAMP and type(valid) is list and len(valid) == 2
              and all(stamp(t) for t in valid) and valid[0] < valid[1], "invalid calibration interval or uncertainty")
    markers = row["markers_ps"]
    c.keys(markers, ("armed", "start", "end"), "missing time anchors")
    c.require(all(stamp(v) and valid[0] + error <= v + offset <= valid[1] - error for v in markers.values())
              and markers["armed"] < markers["start"] < markers["end"],
              "stale or invalid equipment timestamps")
    return {key: value + offset for key, value in markers.items()}


def checked_samples(samples, fields, markers, observation):
    c.require(type(samples) is list and len(samples) == len(fields), "missing or excessive equipment samples")
    seen = set()
    previous = markers["start"]
    for seq, row in enumerate(samples, 1):
        c.keys(row, ("seq", "at_ps", "field", "unit", "value"), "malformed equipment sample")
        time, field = row["at_ps"], row["field"]
        c.require(type(row["seq"]) is int and row["seq"] == seq and stamp(time)
                  and previous <= time <= markers["end"] and field in fields and field not in seen,
                  "duplicate, out-of-order or stale equipment sample")
        c.require(row["unit"] == fields[field], "wrong equipment sample units")
        base, _, member = field.partition(".")
        if member:
            observation.setdefault(base, {})[member] = row["value"]
        else:
            observation[base] = row["value"]
        seen.add(field)
        previous = time


def lifecycle(path, read, supervisor, plan, p, trial, admission, request, observation, *, measurement):
    source, timing, markers, calibration = supervisor
    valid, error = calibration["valid_ps"], calibration["uncertainty_ps"]
    limits, actions = plan["limits_ps"], plan["actions"]
    c.keys(timing, ("setup_ps", "abort_ps", "restored_ps", "stop_available", "stimuli",
                    "isolated", "retired", "owner_released", "before", "after"), "missing supervisor lifecycle")
    setup, abort, restored = (timing[k] for k in ("setup_ps", "abort_ps", "restored_ps"))
    armed, start, end = (markers[k] for k in ("armed", "start", "end"))
    c.require(stamp(setup) and 0 <= start - setup <= limits["setup"] and setup <= armed
              and 0 < end - start <= limits["capture"] and timing["stop_available"] is True
              and valid[0] + error <= setup, "equipment setup, capture or stop budget")
    if not measurement or restored is not None:
        c.require(stamp(restored) and 0 <= restored - end <= limits["restore"] and restored + error <= valid[1],
                  "equipment restoration budget")
    if measurement:
        c.require(timing["before"] == admission["saved"]
                  and (timing["after"] is None or timing["after"] == admission["saved"])
                  and all(timing[key] is None or timing[key] is True for key in ("isolated", "retired", "owner_released")),
                  "failed restoration at measurement")
    stopped = trial["action"] in ("Cut", "Fault") or (trial["case"] >= 75 and expects_stop(trial))
    if stopped:
        # Worksheet microseconds are rounded down from the common trigger.
        c.require(stamp(observation["fault_us"]), "invalid fault timestamp")
        fault_ps = observation["fault_us"] * US
        skew = limits["skew"]
        c.require(stamp(abort) and start <= abort <= end and end - abort <= limits["abort"]
                  and fault_ps - skew <= abort - start < fault_ps + US + skew,
                  "unconfirmed or late equipment abort")
    else:
        c.require(abort is None, "unexpected equipment abort")
    if actions:
        authority = read("authority.json")
        c.keys(authority, ("operator", "actions", "request", "admission", "approved_ps", "origin"),
               "separate equipment authority required")
        c.require(authority["actions"] == actions and authority["request"] == c.digest(request)
                  and authority["admission"] == c.digest(admission) and authority["origin"] == source
                  and reference(authority["operator"]) and stamp(authority["approved_ps"])
                  and setup <= authority["approved_ps"] < start, "unbound or late equipment authority")
        if p["source"] == "serial":
            authorization = c.read(path / "authorization.json")
            c.require(authority["operator"] == authorization["operator"], "wrong equipment authority")
    stimuli = timing["stimuli"]
    c.require(type(stimuli) is list and len(stimuli) <= 64, "oversized equipment stimulus log")
    elapsed_us = observation.get("elapsed_us")
    if elapsed_us is not None:
        c.require(stamp(elapsed_us), "invalid observation duration")
        end = min(end, start + elapsed_us * US)
    previous = start
    seen = set()
    for item in stimuli:
        c.keys(item, ("action", "at_ps"), "invalid equipment stimulus")
        key = (item["action"], item["at_ps"])
        c.require(item["action"] in actions and stamp(item["at_ps"]) and previous <= item["at_ps"] <= end
                  and key not in seen, "unapproved, duplicate or unordered equipment stimulus")
        if item["action"] in ("bus-fault", "fault-inject") and stopped:
            c.require(item["at_ps"] == abort, "injection does not match the recorded abort")
        if item["action"] == "wake":
            c.require(stamp(observation["stimulus_us"])
                      and (item["at_ps"] - start) // US == observation["stimulus_us"],
                      "wake stimulus does not match the packet trace")
        if item["action"] == "external-host" and "sleep_gate_us" in observation:
            c.require(stamp(observation["sleep_gate_us"]) and item["at_ps"] - start >= observation["sleep_gate_us"] * US,
                      "external access before the sleep clock check")
        if stopped:
            c.require(item["at_ps"] <= abort, "equipment stimulus after abort")
        seen.add(key)
        previous = item["at_ps"]
    c.require(set(plan["required_stimuli"]) <= {action for action, _ in seen}, "missing equipment stimulus")
    if trial["expected"].get("stage") == "sleep-access":
        drives = sum(action == "external-host" for action, _ in seen)
        c.require(drives == observation["frames"] == 1, "sleep access requires one external-host drive")
    return {key: timing[key] for key in ("isolated", "retired", "owner_released", "before", "after")}


def evidence(directory, bundle, trial, admission, request, *, duration_us=0, measurement=False):
    p = bundle["profile"]
    number = trial["request"]
    plan = contract(bundle, number)
    c.require("excluded" not in plan, "equipment trial is excluded")
    folder = directory / f"equipment-{number}"
    c.require(folder.is_dir() and folder.resolve() == folder, "missing private equipment exports")
    read, hashes = export_reader(folder)
    settings = read("setup.json")
    c.keys(settings, ("format", "tag", "fixture", "origin", "mode", "calibration_set", "instruments"),
           "equipment setup format")
    tag = request["tag"]
    mode = "simulated" if p["source"] == "model" else "recorded"
    c.require(type(settings["format"]) is int and settings["format"] == 1
              and c.encode(settings["tag"]) == c.encode(tag) and settings["fixture"] == c.digest(p)
              and reference(settings["origin"]) and settings["mode"] == mode
              and settings["calibration_set"] == p["calibration"], "wrong fixture, trial, calibration or evidence mode")
    c.keys(settings["instruments"], plan["roles"], "unavailable equipment channel")
    observation = {}
    clocks = []
    instruments = set()
    supervisor = None
    common = ("tag", "fixture", "origin", "mode")
    for role, schema in plan["roles"].items():
        row = read(role + ".json")
        fields = ("format", "role", "adapter", "instrument", "calibration", "uncertainty_ps",
                  "markers_ps", "samples", "original_sha256")
        c.keys(row, (*fields, *common, *(("lifecycle",) if role == "supervisor" else ())), "equipment export format")
        c.require(type(row["format"]) is int and row["format"] == 1
                  and row["role"] == role and row["adapter"] == schema["adapter"]
                  and all(c.encode(row[k]) == c.encode(settings[k]) for k in common),
                  "crossed equipment source, fixture, trial or time origin")
        declared = settings["instruments"][role]
        markers = checked_clock(row, declared, plan["limits_ps"])
        identity = row["instrument"].strip().casefold()
        c.require(identity not in instruments, "ambiguous equipment source")
        instruments.add(identity)
        original = row["original_sha256"]
        if original is not None:
            c.require(type(original) is str and cb.HEX.fullmatch(original)
                      and cb.sha256(read(role + ".raw", binary=True)).hexdigest() == original,
                      "changed original equipment record")
        clocks.append((markers, row["uncertainty_ps"]))
        checked_samples(row["samples"], schema["fields"], row["markers_ps"], observation)
        if role == "supervisor":
            supervisor = (row["origin"], row["lifecycle"], markers, declared)
            if request.get("workflow") == "operator":
                # Only previously unknown restoration fields can be filled
                # after measurement. Never replace a recorded failure.
                snapshot = f"operator-supervisor-{number}.json"
                original_read, original_hashes = export_reader(directory)
                original = original_read(snapshot)
                measured_supervisor = original_hashes[snapshot]
                if measurement:
                    c.require(measured_supervisor == hashes["supervisor.json"], "changed supervisor export")
                else:
                    for field in ("restored_ps", "isolated", "retired", "owner_released", "after"):
                        if original["lifecycle"][field] is None:
                            original["lifecycle"][field] = row["lifecycle"][field]
                    c.require(c.encode(original) == c.encode(row), "changed original supervisor observation")
    previous = -1
    for key in ("armed", "start", "end"):
        # A common instant must exist and adjacent markers must be distinguishable.
        lower = max(markers[key]-error for markers, error in clocks)
        upper = min(markers[key]+error for markers, error in clocks)
        c.require(previous < lower <= upper, "ambiguous equipment correlation or excessive skew")
        previous = upper
    restore = lifecycle(directory, read, supervisor, plan, p, trial, admission, request, observation,
                        measurement=measurement)
    check_extra_channels(p, trial, observation)
    _, _, markers, _ = supervisor
    span = markers["end"] - markers["start"]
    # Compare before rounding to the millisecond units of a result record.
    # Admission and POR traces include time before the first host command.
    if trial["case"] == 65:
        for field in ("reset_us", "rails_to_release_us"):
            c.require(stamp(observation[field]), "invalid admission timestamp")
            duration_us = max(duration_us, observation[field])
    if trial["action"] == "Probe":
        power, last = observation["power_ps"], observation["frames"][-1]["cs_high_ps"]
        c.require(observation["reset_exit_ps"] == 0 and type(power) is int and type(last) is int
                  and last - power <= span + plan["limits_ps"]["skew"],
                  "probe extends outside capture")
    if trial["action"] in ("Cut", "Fault", "Reset"):
        # Replay reports the recovery interval alone. These worksheet times
        # include the activity before the fault, relative to the trigger.
        duration_us = max(duration_us, observation["transitions_us"][-1])
    elapsed_us = observation.get("elapsed_us", 0)
    c.require(stamp(elapsed_us) and max(duration_us, elapsed_us) * US <= span + plan["limits_ps"]["skew"],
              "acquired operation exceeds the correlated capture")
    elapsed = (span + 1000 * US - 1) // (1000 * US)
    result = dict(event="result", tag=tag, elapsed_ms=elapsed, observation=observation)
    if p["source"] == "serial":
        result["transcript"] = (c.read(directory / f"serial-transcript-{number}.json")
                                if request.get("transport") == "serial"
                                else read("console.json") if request["commands"] else [])
    # Never silently drop a second channel, undeclared native original or
    # console activity on a silent control. Stop at the first extra entry.
    with scandir(folder) as entries:
        c.require(all(entry.name in hashes for entry in entries), "unexpected equipment export")
    if request.get("workflow") == "operator":
        sources = dict(hashes)
        sources["supervisor.json"] = measured_supervisor
        sources["decision"] = c.digest(c.read(directory / f"operator-decision-{number}.json"))
        result["measurement"] = c.digest(dict(result=result.copy(), sources=sources))
    result["equipment"] = c.digest(hashes)
    return result, dict(event="restore", tag=tag, **restore)


def import_trial(directory, bundle, number, cases, *, guided=False):
    c.require("excluded" not in contract(bundle, number), "equipment trial is excluded")
    trial = bundle["requests"][number-1]
    log = directory / "private.jsonl"
    records = deque(maxlen=2)
    count = 0
    for count, record in enumerate(cb.checked_records(log), 1):
        records.append(record)
    expected = 4 * sum(not t.get("blocked") for t in bundle["requests"][:number-1]) + 2
    c.require(count == expected, "missing or duplicate equipment admission or issued request")
    admission, request = records
    c.require(admission["event"] == "admit" and request["event"] == "request"
              and request["tag"]["request"] == number and request.get("acquisition") == "equipment",
              "equipment import needs the current request issued with --equipment")
    if request.get("workflow") == "operator" and not guided:
        # An early import would leave the records file and fail the only collect attempt.
        raise ValueError("guided session, --campaign operator --step status shows the next step, not equipment-import")
    result, restored = evidence(directory, bundle, trial, admission, request)
    lengths = [len(c.encode(row)) + 1 for row in (result, restored)]
    c.require(max(lengths) <= 5_000_000 and count + 2 <= cb.MAX_RECORDS
              and log.stat().st_size + sum(lengths) + 2 <= cb.MAX_FILE, "equipment records exceed replay limits")
    if bundle["profile"]["source"] == "serial":
        report, _ = cb.attended_result(directory, bundle, None, cases, pending=(result, restored), offline=True)
    else:
        report = c.evaluate(bundle, chain(cb.checked_records(log), (result, restored)),
                            cases=cases, capture_directory=directory)
    row = report["rows"][number-1]
    c.require(row["status"] in ("compared", "simulated") and row["end_line"] == count + 2,
              "equipment comparison or restoration failed")
    c.write(directory / f"equipment-records-{number}.json", [result, restored], durable=True)
    return result, restored
