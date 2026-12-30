"""Import bounded, independently timed campaign equipment exports."""

from itertools import chain
import re

import campaign as c
import campaign_bundle as cb
from campaign_options import expects_stop


US = 1_000_000  # picoseconds
MAX_EXPORT = 8_000_000
MAX_TOTAL = 32_000_000
MAX_STAMP = 2**63 - 1
REFERENCE = re.compile(r"[ -~]{1,160}")
ADAPTER = dict(scope="scope-or-logic", supervisor="power-or-supervisor",
               peer="ethercat-peer", **{"external-host": "external-host"})
PEER = {"master", "receiver", "producer", "published_indices", "fmmu", "al_status_code"}
SUPERVISOR = {"fault_us", "retired_us", "last_edge_us", "sdk_retired", "supervisor_release",
              "isolated_before_scan", "outputs_inhibited", "release_failures", "current_peak_ua",
              "rail_mv", "analog_mv", "core_mv", "magnetics_mv", "uncertainty_mv",
              "option_setup.peak_current_ua", "option_setup.supply_limit_ua"}
HOST = {"mosi", "frames", "frames_tx", "frames_rx", "payload_hex", "miso_hex", "data_hex", "addresses",
        "address_phases", "index_words", "be_levels", "data_words", "access_ns", "host_release_ns",
        "strobe_ns", "handshake", "wait", "wait_bytes", "ready_to_sample_ns", "address_to_data_ns"}


def channel(field, roles):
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
    return "supervisor" if field in SUPERVISOR else "scope"


def unit(field):
    suffix = field.rsplit("_", 1)[-1]
    return {"ps": "ps", "ns": "ns", "us": "us", "hz": "Hz", "mv": "mV", "ua": "uA",
            "ohms": "ohm", "pf": "pF", "mbps": "Mbit/s", "cm": "cm", "pct": "%",
            "hex": "hex"}.get(suffix, "worksheet")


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
    if trial["case"] != 65 and trial["action"] == "External" and p["adapter"].startswith("external-"):
        roles.add("external-host")
    roles = {role: dict(adapter=ADAPTER.get(role, "worksheet-export"), fields={}) for role in sorted(roles)}
    # Read the worksheet shape only. Values always come from the source exports.
    for key, value in c.observation(p, trial).items():
        fields = [f"{key}.{member}" for member in value] if key == "option_setup" else [key]
        for field in fields:
            roles[channel(field, roles)]["fields"][field] = unit(field)
    limits = p["limits"]
    actions = sorted(set(trial["permissions"]) - {"observe"})
    return dict(result, roles=roles, actions=actions, target_commands=bool(trial["send"]),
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
            raw = stream.read(MAX_EXPORT + 1)
        total += len(raw)
        c.require(len(raw) <= MAX_EXPORT and total <= MAX_TOTAL, "oversized equipment export")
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
    c.require(all(stamp(v) and valid[0] <= v + offset <= valid[1] for v in markers.values())
              and markers["armed"] <= markers["start"] < markers["end"],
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


def lifecycle(path, read, supervisor, limits, actions, p, trial, admission, request, observation):
    source, timing, markers = supervisor
    c.keys(timing, ("setup_ps", "abort_ps", "restored_ps", "stop_available", "stimuli",
                    "isolated", "retired", "owner_released", "before", "after"), "missing supervisor lifecycle")
    setup, abort, restored = (timing[k] for k in ("setup_ps", "abort_ps", "restored_ps"))
    armed, start, end = (markers[k] for k in ("armed", "start", "end"))
    c.require(stamp(setup) and 0 <= start - setup <= limits["setup"] and setup <= armed
              and 0 < end - start <= limits["capture"] and stamp(restored)
              and 0 <= restored - end <= limits["restore"] and timing["stop_available"] is True,
              "equipment setup, capture, stop or restoration budget")
    stopped = trial["action"] in ("Cut", "Fault") or (trial["case"] >= 75 and expects_stop(trial))
    if stopped:
        # Worksheet microseconds are rounded down from the common trigger.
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
    previous = start
    for item in stimuli:
        c.keys(item, ("action", "at_ps"), "invalid equipment stimulus")
        c.require(item["action"] in actions and stamp(item["at_ps"]) and previous <= item["at_ps"] <= end,
                  "unapproved or unordered equipment stimulus")
        previous = item["at_ps"]
    return {key: timing[key] for key in ("isolated", "retired", "owner_released", "before", "after")}


def evidence(directory, bundle, trial, admission, request):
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
        markers = checked_clock(row, settings["instruments"][role], plan["limits_ps"])
        original = row["original_sha256"]
        if original is not None:
            c.require(type(original) is str and cb.HEX.fullmatch(original)
                      and cb.sha256(read(role + ".raw", binary=True)).hexdigest() == original,
                      "changed original equipment record")
        clocks.append((markers, row["uncertainty_ps"]))
        checked_samples(row["samples"], schema["fields"], row["markers_ps"], observation)
        if role == "supervisor":
            supervisor = (row["origin"], row["lifecycle"], markers)
    for key in ("armed", "start", "end"):
        # Require one time consistent with every calibrated interval.
        c.require(max(markers[key]-error for markers, error in clocks) <=
                  min(markers[key]+error for markers, error in clocks), "ambiguous equipment correlation or excessive skew")
    restore = lifecycle(directory, read, supervisor, plan["limits_ps"], plan["actions"], p,
                        trial, admission, request, observation)
    _, _, markers = supervisor
    span = markers["end"] - markers["start"]
    c.require("elapsed_us" not in observation or observation["elapsed_us"] * US <= span + plan["limits_ps"]["skew"],
              "acquired operation exceeds the correlated capture")
    elapsed = (span + 1000 * US - 1) // (1000 * US)
    result = dict(event="result", tag=tag, elapsed_ms=elapsed, observation=observation)
    if p["source"] == "serial":
        result["transcript"] = (c.read(directory / f"serial-transcript-{number}.json")
                                if request.get("transport") == "serial"
                                else read("console.json") if request["commands"] else [])
    result["equipment"] = c.digest(hashes)
    return result, dict(event="restore", tag=tag, **restore)


def import_trial(directory, bundle, number, cases):
    c.require("excluded" not in contract(bundle, number), "equipment trial is excluded")
    trial = bundle["requests"][number-1]
    records = list(cb.checked_records(directory / "private.jsonl"))
    c.require(len(records) >= 2, "missing equipment admission or issued request")
    admission, request = records[-2:]
    c.require(admission["event"] == "admit" and request["event"] == "request"
              and request["tag"]["request"] == number and request.get("acquisition") == "equipment",
              "equipment import needs the current request issued with --equipment")
    result, restored = evidence(directory, bundle, trial, admission, request)
    report = c.evaluate(bundle, chain(records, (result, restored)), cases=cases, capture_directory=directory,
                        issued=lambda n: c.read(directory / f"request-{n}.json"))
    row = report["rows"][number-1]
    c.require(row["status"] in ("compared", "simulated"), "equipment comparison or restoration failed")
    c.write(directory / f"equipment-records-{number}.json", [result, restored], durable=True)
