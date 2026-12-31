"""Case 75–85 declarations and offline instrument comparisons."""
from itertools import product
from math import ceil

from campaign_trials import check_level, digest, pattern, require, shape, trial, startup_vector

PARTS = (9252, 9253, 9254)
LANES = {"dual-data": "DualData", "dual-io": "DualIo", "quad-data": "QuadData",
         "quad-io": "QuadIo", "sqi": "QuadIo"}
TOPOLOGIES = {"copper": (0, 2), "mii": (3, 3), "fiber": (0, 2),
              "transformerless": (0, 2)}
OPTIONS_EQUIPMENT = ("cable", "current", "packet", "programmer", "scan", "terminator")
OPTIONS_APPROVALS = ("phy-test", "power", "eeprom-change", "eeprom-reload",
                     "lane-change", "bus-fault", "emulation", "scan")
OPTION_LIMITS = dict(current_max_ua=180000, sleep_max_ua=120000, wake_max_us=100000,
                     link_max_us=2000000, cable_error_cm=100, release_max_ns=9,
                     wait_max_ns=2000, input_setup_ns=5, input_hold_ns=5,
                     interaccess_ns=1000, clock25_error_ppm=1000)


def variants():
    """An option requiring different firmware, wiring or image has its own profile."""
    for part in PARTS:
        yield f"phy-{part}", 75, part, 128, ""
        yield f"word-{part}", 76, part, 128, ""
        yield f"wake-{part}-irq", 77, part, 128, "irq"
        if part != 9252:
            for route in ("errled", "waitack", "sync0", "sync1"):
                yield f"wake-{part}-{route}", 77, part, 128, route
            for mhz in (10, 12):
                yield f"direct-{part}-{mhz}", 78, part, 130, str(mhz)
            for name in ("setcfg", "long", "higher", "pause", "waitack"):
                yield f"rates-{part}-{name}", 79, part, 130, name
        for pdi in ((128,) if part == 9252 else (128, 130)):
            for name in LANES:
                yield f"lanes-{part}-{pdi:02x}-{name}", 80, part, pdi, name
        for pdi in range(0x88, 0x98 if part == 9254 else 0x96):
            if (part != 9254 and pdi in (0x8e, 0x8f)) or (part == 9252 and pdi >= 0x90):
                continue
            for wait in ("fixed", "open-drain", "push-pull") if part != 9252 else ("fixed",):
                yield f"hbi-{part}-{pdi:02x}-{wait}", 81, part, pdi, wait
        if part != 9252:
            for mode, late, high in product(range(4), range(2), range(2)):
                yield f"beckhoff-{part}-{mode}{late}{high}-5", 82, part, 5, f"{mode}{late}{high}"
                yield f"beckhoff-{part}-{mode}{late}{high}", 82, part, 5, f"{mode}{late}{high}"
            for selector, pdi in enumerate((128, 0x95 if part == 9253 else 0x97, 0x91, 0x93, 130, 5)):
                yield f"emulation-{part}-{selector}", 83, part, pdi, str(selector)
        yield f"digital-{part}", 84, part, 4, ""
        for name in TOPOLOGIES:
            if (name == "fiber" and part != 9252) or (name == "transformerless" and part == 9252):
                continue
            yield f"board-{part}-{name}", 85, part, 128, name


VARIANTS = {name: (case, part, pdi, selection) for name, case, part, pdi, selection in variants()}


def definition(p):
    require(p["option"]["variant"] in VARIANTS, "unknown optional variant")
    return VARIANTS[p["option"]["variant"]]


def interface(case, selection, pdi):
    if case == 80:
        return "s3-lanes"
    if case == 78 and selection == "12":
        return "external-spi"
    if 0x88 <= pdi <= 0x97:
        return "s3-hbi" if (pdi & 6) == 2 else "external-hbi"
    if case == 82 and selection[1] == "1":
        return "external-beckhoff"  # SDK has no admitted delayed-sample adapter.
    if case in (84, 85):
        return "equipment"
    return "s3-spi2"


def digital_pads(part):
    """DIGIO[0:3] followed by OUTVALID in the case 84 acquisition order."""
    return [49, 52, 53, 62, 63] if part == 9254 else [36, 39, 40, 49, 50]


def pin_roles(case, selection, pdi):
    adapter = interface(case, selection, pdi)
    if adapter == "equipment":
        if case == 84:
            # EEPROM word 3 bit 1 selects the whole DIGIO[3:2] pair.
            return {**{f"io{i}": "in" if i < 2 else "out" for i in range(4)},
                    "outvalid": "out"}
        return {"reset": "in", "refclk": "out",
                **({"signal-detect-a": "in", "signal-detect-b": "in"} if selection == "fiber" else {}),
                **({"mii-rx": "in", "mii-tx": "out", "mii-rxclk": "in"}
                   if selection == "mii" else {})}
    if adapter.endswith("hbi"):
        width = 16 if pdi & 1 else 8
        address = (pdi & 6) >> 1
        roles = {f"ad{i}": "bidir" for i in range(width)}
        roles.update(cs="out", rd="out", wr="out")
        if address == 0 and width == 8:
            # One latch carries the high address bits and END (plus FIFO on
            # compatibility PDIs) at the same time as the low data pins.
            roles.update({f"ad{i}": "out" for i in range(8, 15 if pdi >= 0x90 else 12)})
        if address <= 1:
            roles["ale-low"] = "out"
        if address == 1:
            roles["ale-high"] = "out"
        if address == 2:
            roles.update({f"a{i}": "out" for i in range(0 if width == 8 else 1, 5)})
        if address == 3:
            roles.update({f"a{i}": "out" for i in range(0 if width == 8 else 1, 16)})
            roles["end-sel"] = "out"
        if pdi >= 0x90 and width == 16 and address != 2:
            roles.update(be0="out", be1="out")
        if case == 81 and selection != "fixed":
            roles["wait"] = "in"
        return roles
    roles = dict(sck="out", mosi="out", miso="in", cs="out")
    if case == 80:
        roles.update(mosi="bidir", miso="bidir", sio2="bidir", sio3="bidir")
    if case == 79 and selection == "waitack":
        roles["wait"] = "in"
    if case == 77:
        roles[selection] = "in"
    return roles


def image_config(case, selection):
    if case == 82:
        mode, late, high = map(int, selection)
        return mode | (late << 5) | (high << 4)
    if case == 79 and selection == "waitack":
        return 1
    if case == 81:
        # RD/WR polarity and address latches use their reset defaults.
        return {"fixed": 0, "push-pull": 2, "open-drain": 1}[selection]
    return 0


def sample_option(base, name, crc):
    require(name in VARIANTS, "unknown optional variant")
    case, part, pdi, selection = VARIANTS[name]
    p = base(part, 20000000)
    hz = (int(selection) * 1000000 if case == 78 else
          5000000 if case == 82 and name.endswith("-5") else
          13333333 if case == 79 and selection == "higher" else
          10000000 if pdi in (130, 5) else 20000000 if pdi == 128 else 0)
    if case in (84, 85):
        hz = 0
    adapter = interface(case, selection, pdi)
    mode = int(selection[0]) if case == 82 else 0
    image = bytearray.fromhex(p["image"])
    image[:8] = bytes([pdi, 0, image_config(case, selection), 0, 0, 0, 0, 0])
    if case == 84:
        image[1] = 1  # Device Emulation lets the peer change AL state in digital I/O.
        image[6] = 2
    image[14] = crc(image)
    chip = TOPOLOGIES[selection][0] if case == 85 else 0
    straps = (int(selection) << 5) | ((int(selection) & 1) << 3) | 4 if case == 83 else (0 if part == 9252 else 192)
    roles = pin_roles(case, selection, pdi)
    fixed = dict(sck=12, mosi=11, miso=13, cs=10, irq=8, sio2=14, sio3=9, wait=15)
    free = iter((1, 2, 4, 5, 6, 7, 16, 17, 18, 21, 38, 39, 40, 41, 42, 47, 48, 8, 9, 10, 11, 12, 13, 14, 15))
    if adapter.endswith("hbi"):
        fixed = {}
    pins = {k: fixed[k] if k in fixed else next(free) for k in roles} if adapter.startswith("s3-") else {
        k: i + 1 for i, k in enumerate(roles)}
    p.update(profile=name, firmware=87000 + list(VARIANTS).index(name), pdi=pdi, hz=hz,
             ceiling_hz=hz, mode=mode, chip_mode=chip, straps=straps | chip,
             external=case != 83, address_bytes=0 if case == 83 else 1, adapter=adapter,
             image=image.hex(), directions=roles, pins=pins)
    p["idle_levels"].update(cs=0 if case == 82 and selection[2] == "1" else 1,
                            sck=1 if mode in (2, 3) else 0)
    p["option"] = dict(variant=name, limits=OPTION_LIMITS.copy(),
                       word=48 if case == 76 else 0, replacement=0x5aa5 if case == 76 else 0,
                       protected_words=32 if case == 76 else 0,
                       pin_map_ref="synthetic-pin-map", medium_ref="synthetic-medium")
    p["equipment"] += list(OPTIONS_EQUIPMENT)
    p["approvals"] += list(OPTIONS_APPROVALS)
    return p


def check_profile(p, reference, crc):
    case, part, pdi, selection = definition(p)
    opt = p["option"]
    require(type(opt) is dict and opt.keys() == reference["option"].keys(), "option declarations")
    require((p["part"], p["pdi"], p["adapter"], p["mode"], p["external"], p["chip_mode"]) ==
            (part, pdi, reference["adapter"], reference["mode"], case != 83, reference["chip_mode"]),
            "crossed optional profile")
    require(p["hz"] == reference["hz"] and p["hz"] <= p["ceiling_hz"] <= max(p["hz"], 12000000),
            "unreviewed clock option")
    require(p["idle_levels"] == reference["idle_levels"] and p["irq_drive"] == reference["irq_drive"],
            "option idle levels or IRQ drive")
    require(p["directions"] == reference["directions"] and p["pins"].keys() == p["directions"].keys(),
            "pin direction or routing")
    pins = list(p["pins"].values())
    require(all(type(i) is int and i > 0 for i in pins) and len(set(pins)) == len(pins), "duplicate pin")
    require(all(type(i) is int and 0 <= i <= 48 and i not in range(22, 26) for i in p["occupied"])
            and len(p["occupied"]) == len(set(p["occupied"])), "invalid occupied pins")
    if p["adapter"].startswith("s3-"):
        forbidden = [*p["occupied"], 0, 3, 19, 20, *range(22, 38), 43, 44, 45, 46]
        require(not set(pins).intersection(forbidden) and max(pins) <= 48
                and (not p["debugger"] or not set(pins).intersection(range(39, 43))), "unsafe host pins")
    for key in ("pin_map_ref", "medium_ref"):
        require(type(opt[key]) is str and opt[key].strip().lower() not in ("", "unknown", "none", "tbd", "?") and
                (p["source"] == "model" or not opt[key].strip().lower().startswith("synthetic")),
                "missing independent reference")
    limits = opt["limits"]
    require(type(limits) is dict and limits.keys() == OPTION_LIMITS.keys()
            and all(type(v) is int and 0 < v <= OPTION_LIMITS[k] for k, v in limits.items()),
            "missing or excessive equipment limits")
    require(limits["interaccess_ns"] >= 1000 and limits["input_setup_ns"] >= 5
            and limits["input_hold_ns"] >= 5 and limits["sleep_max_ua"] <= limits["current_max_ua"],
            "inadequate timing or current limits")
    image = bytes.fromhex(p["image"])
    address_bytes = p["address_bytes"]
    require(len(p["image"]) == 2 * len(image) and p["image"] == image.hex() and len(image) % 2 == 0
            and len(image) >= 128 and image[0] == pdi and image[1] & 129 == int(case == 84)
            and image[2] == image_config(case, selection) and image[14] == crc(image)
            and not image[15] and not any(image[12:14])
            and not (image[10] | image[11]) & (127 if part == 9252 else 63)
            and (case != 84 or int.from_bytes(image[6:8], "little") == 2), "invalid optional image")
    if 0x88 <= pdi <= 0x97:
        require(not any(image[6:8]), "unreviewed HBI byte enables, post or delay")
    elif pdi != 4:
        require(not any(image[6:8]), "undeclared GPIO directions or drives")
    if case == 85 and selection == "fiber":
        require(not image[11] & 0x80, "MI link detection must stay disabled on fiber")
    if case == 77:
        # Before PME takes the pad its EEPROM function can drive it (both p. 52).
        # DS00003421B pp. 269, 313, 317 and DS00003422B pp. 290, 334, 338.
        # image_config already requires WAIT_ACK disabled for these profiles.
        outputs = {"errled": image[11] & 0x40, "sync0": image[3] & 4, "sync1": image[3] & 0x40}
        require(not outputs.get(selection), "EEPROM enables an output on the selected PME pad")
    require(0 <= p["straps"] <= (63 if part == 9252 else 32767) and
            (part == 9252 or p["chip_mode"] >= 2 or (p["straps"] >> 8) & 1 == p["chip_mode"]),
            "inconsistent strap bits")
    require((case == 83 and address_bytes == 0 and p["straps"] == reference["straps"]) or
            (case != 83 and address_bytes in (1, 2) and
             (128 <= len(image) <= 2048 if address_bytes == 1 else 4096 <= len(image) <= 524288)
             and p["straps"] & (7 if part == 9252 else 239) ==
                 reference["straps"] | ((4 if part == 9252 else 40) if address_bytes == 2 else 0)),
            "wrong EEPROM straps or capacity")
    require(all(type(opt[k]) is int for k in ("word", "replacement", "protected_words")), "EEPROM fields")
    if case == 76:
        word, floor, replacement = opt["word"], opt["protected_words"], opt["replacement"]
        require(32 <= floor <= word < len(image) // 2 and 0 <= replacement <= 0xffff
                and replacement != int.from_bytes(image[word*2:word*2+2], "little"), "unsafe exact word")
    else:
        require(not any(opt[k] for k in ("word", "replacement", "protected_words")), "unrelated mutation")


def admission_sample(p):
    waits = "wait" in p["pins"]
    select = definition(p)[3]
    high = select == "push-pull"
    idle, asserted = (20, p["rail_mv"]) if high else (p["rail_mv"], 20)
    return dict(reader_hex=p["image"], pin_directions=p["directions"].copy(),
                pin_channels=p["pins"].copy(), peak_current_ua=150000, supply_limit_ua=180000,
                wait_electrical=dict(drive="push-pull" if high else "open-drain", active_high=high,
                                     pull_ohms=4700, reset_mv=idle, idle_mv=idle,
                                     asserted_mv=asserted, released_mv=idle, margin_ns=20) if waits else {})


def check_admission(p, data):
    expected = admission_sample(p)
    shape(data, expected)
    for k in ("reader_hex", "pin_directions", "pin_channels"):
        require(data[k] == expected[k], "independent image or pin evidence")
    limits = p["option"]["limits"]
    require(0 < data["peak_current_ua"] <= data["supply_limit_ua"] <= limits["current_max_ua"],
            "unsafe supply limit")
    if "wait" in p["pins"]:
        wait = data["wait_electrical"]
        active_high = expected["wait_electrical"]["active_high"]
        for key in ("reset_mv", "idle_mv", "released_mv", "asserted_mv"):
            check_level(wait[key], active_high == (key == "asserted_mv"), p["limits"])
        require(wait["drive"] == expected["wait_electrical"]["drive"] and wait["active_high"] == active_high
                and 1000 <= wait["pull_ohms"] <= 10000
                and wait["margin_ns"] - 2 * p["limits"]["uncertainty_ps"] / 1000 >= limits["input_setup_ns"],
                "unsafe or unmeasured WAIT_ACK input")


def option_trials(p):
    case, part, pdi, selection = definition(p)
    adapter = p["adapter"]

    def add(name, step, expected, *, operation=0, a=0, b=0, equipment=(), permissions=(),
            optional=False, blocked=None, restore=()):
        if case in (78, 79):
            if operation == 8:
                step += (" Decode the FASTREAD readback at 1100. Measure CS duration including stops, "
                         "the preceding write-to-read idle gap and the last length edge to first data sample in ps.")
                if selection == "waitack":
                    step += " Time WAIT assertion and ACK from that same length edge."
            elif expected["stage"] == "stuck":
                step += (" After 'cut armed', hold WAIT low from the last length edge of the first "
                         "FASTREAD at 1100 through CS release. Expect one dummy byte and no data clocks. "
                         "Time assertion from that edge. Enter -1 for ACK, zero for both core waits "
                         "and measure release after CS rises.")
            elif expected["stage"] == "interrupt-transfer":
                step += " Capture the first scratch save at 1100. Delay its reply beyond the deadline. " \
                        "Confirm the complete frame retired with no following write. Enter zero for both waits."
            elif expected["stage"] == "interrupt-write":
                step += (" Capture the sole DWORD write frame at 1100 after the peer saves the range. "
                         "Delay its reply beyond the deadline. Record possible commitment, verify through the "
                         "peer and restore externally after retirement. Enter zero for both read waits.")
            else:
                step += " Decode the first successful BYTE_TEST before any SETCFG. Enter zero for both core waits."
        action = "Option" if operation and adapter.startswith("s3-") else "External"
        item = trial(case, name, action, step, expected, args=(operation, a, b),
                     equipment=["reader", *equipment], permissions=permissions,
                     optional=optional, blocked=blocked)
        item["option_restore"] = dict(restore)
        item["instructions"][0] = ("Match the independent image, pins, adapter, current limit and idle levels. "
                                   "Save all listed restore channels and arm calibrated capture.")
        return item

    scope = dict(equipment=("partner", "cable"), permissions=("phy-test", "link"),
                 restore=(("phy", 8), ("mi_owner", 1)))
    if case == 75:
        actions = {3: "force-10-half", 4: "force-10-full", 5: "force-100-half", 6: "force-100-full",
                   7: "near-10", 8: "near-100", 9: "connector-10", 10: "connector-100",
                   11: "tdr-tx", 12: "tdr-rx", 13: "matched-length"}
        for port in (0, 1):
            for op, name in actions.items():
                conditions = ("open", "short") if op in (11, 12) else ("matched",) if op == 13 else ("partner",)
                for cable in conditions:
                    yield add(f"phy-{port}-{name}-{cable}",
                              f"Isolate PHY {port}, attach the declared {cable} cable and keep the companion linked. "
                              f"Run {name} once. Record the raw diagnostic, partner and companion before, during and after. "
                              "Use the physical return plug for connector loopback. Keep the link down for TDR and "
                              "loopback entry. Trace any autonomous control writes with detection disabled. "
                              "Restore the original PHY control externally for a forced mode.",
                              dict(phy=port, action=op, cable=cable), operation=2, a=port, b=op, **scope)
            for blocked, op in (("link-up", 11), ("mi-detection", 5)):
                yield add(f"phy-{port}-refuse-{blocked}",
                          f"Establish the {blocked} refusal condition independently before requesting the operation. "
                          "Trace the core's PHY control writes separately from any PDI write. Confirm no test launch.",
                          dict(phy=port, action=op, cable="partner", refusal=blocked),
                          operation=2, a=port | (2 if blocked == "link-up" else 0), b=op, **scope)
        yield add("signal-quality", "Use good and attenuated links only after vendor confirmation of PHY_TSTWRITE.",
                  {}, optional=True, blocked="unsupported" if part == 9252 else "unknown", **scope)
    elif case == 76:
        opt = p["option"]
        # Do not admit a mutation if the cold recovery procedure is unavailable.
        scope = dict(equipment=("programmer",),
                     permissions=("eeprom", "eeprom-change", "eeprom-reload", "reset", "power"),
                     restore=(("eeprom_image", len(p["image"])//2), ("assignment", 2)))
        for name, operation in (("unowned", 3), ("protected", 3), ("busy", 3), ("write-once", 3),
                                ("reload-once", 4), ("cold-restore", 1)):
            readback = (" Decode one READ, one WRITE and 1 to 16 verification READs. Record 000 clears "
                        "separately. Match the final word-line count to the additional READs only."
                        if name == "write-once" else "")
            yield add("eeprom-" + name,
                      f"Use only the separately approved sacrificial image and word {opt['word']}. "
                      f"Execute {name}. Acquire full independent original/readback/restored dumps. "
                      "For reload, capture completion and the first fresh validation; for cold-restore "
                      "verify the backup byte for byte before removing and restoring power. "
                      "Hold the operation at its before-state for refusal controls. A lost reply prohibits repetition."
                      + readback,
                      dict(stage=name, word=opt["word"], word_count=len(p["image"])//4),
                      operation=operation, a=int(operation == 3 and name != "write-once"), **scope)
    elif case == 77:
        causes = ("cs", "magic", "filter", "near-match", "masked", "energy",
                  "link-up", "link-down", "simultaneous", "manual", "broadcast", "address")
        for port, state, (index, cause) in product((0, 1), range(4), enumerate(causes)):
            if (state == 3) != (cause == "manual") or (state == 0 and cause == "cs"):
                continue
            yield add(f"wake-{port}-d{state}-{cause}",
                      f"Prepare D{state} and separately observe PHY {port} through {selection}. "
                      f"Inject only {cause}; for simultaneous apply both ports on the same trigger. "
                      "Use the supplied Ethernet bytes without FCS (let the generator append FCS). "
                      "Start with cleared PHY flags. Mask the other port except for the simultaneous trial. "
                      "In D3 verify both PHY "
                      "power-down writes. Time CS/manual wake at the first ignored BYTE_TEST. "
                      "Do not use a polling read to detect wake. Observe PME and clocks independently "
                      "until the explicit recovery access, then verify the new startup.",
                      dict(port=port, state=state, cause=cause, route=selection),
                      operation=5, a=port, b=state * 16 + index,
                      equipment=("current", "packet", "partner", "counter"),
                      permissions=("power", "reset", "irq" if selection == "irq" else "pins") +
                                  (("link",) if cause in ("link-up", "link-down") else ()),
                      restore=(("pmt_irq", 12), ("phy_wake", 24), ("phy_control", 4)))
        for state, register in product(range(1, 4), ("byte-test", "hw-cfg", "pmt-ctrl", "reset-ctl")):
            yield add(f"wake-d{state}-access-{register}",
                      f"Use the isolated external SPI fixture with the host disconnected. Select D{state} "
                      "with both PHYs powered down for D3. Confirm sleep and clock gating, then send only "
                      f"the reviewed {register} frame. Record the four MISO bytes and whether the part "
                      "answered and woke on CS. Retire and reset independently before a fresh startup.",
                      dict(stage="sleep-access", mode=state, register=register),
                      equipment=("current", "counter", "pins"), permissions=("power", "reset", "bench"))
        for port in (0, 1):
            yield add(f"wake-extended-defaults-{port}",
                      "Start with a cold, isolated PHY. Read the MMD defaults before enabling the "
                      "link or modifying the PHY masks. On 53/54 read and clear the wake error counter once.",
                      dict(phy_defaults=True, port=port), operation=6, a=port, b=int(part != 9252),
                      equipment=("partner",), permissions=("power", "reset"))
    elif case == 78:
        for name, op in (("wire", 1), ("startup-blocking", 1), ("startup-stepped", 1), ("user-ram", 7),
                         ("process-ram", 8), ("manager", 9), ("interrupt", 10), ("clock", 11),
                         ("interrupt-transfer", 12), ("retire-revalidate", 1),
                         ("interrupt-write", 12), ("write-retire-revalidate", 1)):
            method = {
                "manager": "Map logical 2000 to SM0 at 1000 for 16 buffered receive bytes. "
                           "Complete the peer write before handoff and compare its bytes and release.",
                "interrupt": "Apply the isolated interrupt source and compare INT_STS and INT_EN with the trace.",
                "clock": "Capture both 64-bit system reads with a peer timestamp for each.",
                "user-ram": "Save User RAM byte 1, check A5 and verify the restored byte.",
                "process-ram": "Reserve 1100 through 110F and both guards. Compare peer payload and restore.",
            }.get(name, "")
            yield add("direct-" + name,
                      f"Repeat the compatibility {name} method in the direct map at {p['hz']} Hz. "
                      "Decode the independent wire trace. For a cut, isolate and independently retire before reset. " + method,
                      dict(stage=name, address=0x1100 if op in (8, 12) else 0),
                      operation=op, a=2 if name == "interrupt-write" else int(name == "startup-stepped"),
                      equipment=("peer", "pulse") + (("fault_injector",) if op == 12 else ()),
                      permissions=("scratch", "handoff", "irq", "clock", "reset") +
                                  (("bus-fault",) if op == 12 else ()),
                      restore=(("scratch", 18), ("manager", 23)))
    elif case == 79:
        for stage in {"setcfg": ("transfer", "reset-defaults"), "long": ("transfer",),
                      "higher": ("transfer",), "pause": ("transfer",),
                      "waitack": ("transfer", "stuck", "retire-revalidate")}[selection]:
            yield add(f"rate-{selection}-{stage}",
                      f"Enable only {selection}. Capture {stage} and decode data, dummy and idle periods. "
                      "Measure WAIT drive, polarity and pull resistance with reset held and released before use.",
                      dict(option=selection, stage=stage), operation=12 if stage == "stuck" else
                      1 if stage != "transfer" else 8, a=int(selection == "long" or stage == "stuck"),
                      b=int(stage == "reset-defaults"), equipment=("peer", "fault_injector"),
                      permissions=("scratch", "reset", "bus-fault"), restore=(("scratch", 130),))
    elif case == 80:
        for stage, op in (("entry", 13), ("transfer-restore", 13), ("exit", 13),
                          ("ambiguous", 14), ("reset-fallback", 1)):
            yield add(f"lane-{selection}-{stage}",
                      f"Capture {selection} {stage} on all four lines. Compare direction, phase ordering and "
                      "turnaround. Restore scratch before leaving this mode. If entry/exit is uncertain, "
                      "inhibit the bus until independent reset restores serial SPI.",
                      dict(format=selection, stage=stage), operation=op, a=int(selection == "sqi"),
                      equipment=("pins", "peer", "fault_injector"),
                      permissions=("lane-change", "scratch", "reset", "bus-fault"),
                      restore=(("scratch", 6),))
    elif case == 81:
        for stage, op in (("first-write", 15), ("first-read", 16), ("startup", 1),
                          ("register", 7), ("ram", 8), ("byte-enables", 7), ("posted-read", 7),
                          ("cut-dword", 12), ("retire-revalidate", 1)):
            unsupported = (stage == "posted-read" and pdi < 0x90 or
                           stage == "byte-enables" and (pdi < 0x90 or not pdi & 1))
            yield add("hbi-" + stage, f"Use PDI {pdi:02x} and {selection} timing. Capture {stage} "
                      "with address and data phases, strobe timing and both output enables. "
                      "Keep every other host isolated and restore the scratch bytes. "
                      "The first-write control must leave both strobes inactive. For cut-dword interrupt "
                      "after the first data unit of the scratch save and require independent reset. "
                      "For indexed 16-bit cycles decode byte enables in the index, not on external pins.",
                      dict(stage=stage, width=16 if pdi & 1 else 8, wait=selection), operation=op,
                      a=int(stage in ("byte-enables", "cut-dword")),
                      equipment=("peer", "fault_injector"), permissions=("scratch", "reset", "bus-fault"),
                      optional=unsupported, blocked="unsupported" if unsupported else None,
                      restore=(("scratch", 18),))
    elif case == 82:
        for stage, op in (("startup", 1), ("register", 7), ("ram", 8), ("event", 10),
                          ("missing-final-ff", 17), ("wrong-interface", 18), ("no-wait-byte", 0)):
            yield add("beckhoff-" + stage, f"Confirm the external 05h image and mode/sample/CS bits. "
                      f"Capture {stage}. For the isolated malformed frame confirm error count 0 at 030D "
                      "before it, then read 030D/030E once after retirement. "
                      "For the external no-wait control clock 83 26 28, hold CS active with SCK idle "
                      "for at least 240 ns, then clock 00 00 00 FF and compare BYTE_TEST. "
                      "Use no Microchip frame to discover the PDI.",
                      dict(stage=stage, hz=p["hz"], mode=int(selection[0]), late=bool(int(selection[1])),
                           select_high=bool(int(selection[2]))), operation=op, equipment=("peer", "fault_injector"),
                      permissions=("scratch", "bus-fault") + (("bench",) if op == 17 or not op else ()) +
                                  (("irq",) if stage == "event" else ()),
                      restore=(("scratch", 18),))
    elif case == 83:
        stages = ("initial", "network-read", "network-write", "reload", "missing-answer", "error-answer",
                  "reset-mid-load", "retire-revalidate", "external-straps", "host-stopped")
        for index, stage in enumerate(stages):
            fault = stage in ("missing-answer", "error-answer", "reset-mid-load", "retire-revalidate")
            permissions = ("emulation", "reset") + (("bus-fault",) if fault else ())
            yield add("emulation-" + stage, f"Use selector {selection} with the declared image and peer. "
                      f"Capture {stage} from the first request to the last completed answer or fault. "
                      "For a network read, write, reload or answer fault, let the fresh boot load both "
                      "halves first. At 'peer ready', request word 16 or the two reload fragments. "
                      "For the write supply A5 5A. For a read compare eight bytes beginning at word 16. "
                      "Record every 0502 acknowledgement and all eight DATA bytes for each reload half. "
                      "Compare all answer bytes and the loaded image through the independent peer. "
                      "On reset-mid-load assert external reset after the second request and before its answer. "
                      "On host-stopped record the actual network outcome with no PDI edges.",
                      dict(stage=stage, selector=int(selection)), operation=0 if stage == "host-stopped" else 19,
                      a=index,
                      equipment=("peer", "fault_injector"), permissions=permissions,
                      restore=(("loaded_words", 16),))
            if stage == "missing-answer":
                yield add("emulation-no-answer-retire-revalidate", "Verify bus retirement, reset independently "
                          "and serve the complete image on a fresh boot before the next request.",
                          dict(stage="retire-revalidate", selector=int(selection)), operation=19, a=7,
                          equipment=("peer", "fault_injector"), permissions=permissions,
                          restore=(("loaded_words", 16),))
    elif case == 84:
        for stage in ("walking-in", "walking-out", "update", "watchdog", "reset", "link-loss", "inactive"):
            yield add("digital-" + stage, f"Peer and isolated pin fixture only. Decode EEPROM words 0–7, "
                      "use DIGIO[1:0] as inputs and DIGIO[3:2] as outputs. "
                      f"Capture {stage} and OUTVALID. For output walking write 0, 4, 8, 0 to 0F00. "
                      "For input walking apply 0, 1, 2, 0 to the isolated inputs and compare peer reads. "
                      "Stop updates for watchdog expiry. After reset and link loss confirm inactive outputs, "
                      "then repeat both walks and measure the update, sampling and OUTVALID edges again. "
                      "Never enable the host driver. End with inactive outputs.",
                      dict(stage=stage), equipment=("peer", "pins", "pulse"),
                      permissions=("pins", "reset") + (("link",) if stage == "link-loss" else ()))
    else:
        ports = TOPOLOGIES[selection][1]
        for stage in ("boot", *(f"link-{i}" for i in range(ports)), "reset", "power-loss", "scan", "scan-boot"):
            scan = stage.startswith("scan")
            yield add("board-" + stage, f"Compare {selection} topology connector and package labels. "
                      f"Capture {stage}, the reference clock, direction and every companion link. "
                      "Identify each ECAT port by its routed PHY. On MII verify the MII_RXCLK input, "
                      "the MII_CLK25 output and the unconnected PHY TX_CLK. "
                      "On fiber capture both signal-detect channels, FXLOSEN and FXSDEN with MI link "
                      "detection disabled. Use separately permitted JTAG only for scan and disconnect "
                      "before normal boot. Never drive device outputs or reserved pins. "
                      "For reset and power loss record each companion link before, during and after.",
                      dict(stage=stage, topology=selection, ports=ports), optional=scan,
                      equipment=("partner", "counter", "pins") + (("scan",) if scan else ()),
                      permissions=("link", "reset") + (("scan",) if scan else ()) +
                                  (("power",) if stage == "power-loss" else ()))

def ram_bytes(t):
    return 128 if t["expected"].get("option") == "long" else 16


def direct_frame(address, length):
    """Aligned incrementing FASTREAD. All admitted rates use one initial dummy."""
    header = [0x0b, 0x40 | (address >> 8), address & 255, length % 128 | (128 if length >= 128 else 0)]
    if length >= 128:
        header.append(length // 128)
    return bytes(header + [0] * (1 + length)).hex()


def observed_startup(p):
    fields = startup_vector(p)
    if p["pdi"] == 5:
        fields[2][3] = 0x33
    if 0x88 <= p["pdi"] <= 0x97:
        # Parallel startup always reads 0150 and 0152, even where
        # LAN9252 has no documented extended bits to compare.
        if p["part"] == 9252:
            fields.insert(2, [0x150, 1, 0, 0xfc])
        else:
            fields[2][3] = 255
        fields.insert(3, [0x152, 2, 0, 0 if p["part"] == 9252 else 7])
    if not p["external"]:
        for field in fields:
            if field[0] == 0x502:
                field[2:4] = [32, 0xB820]
    return [[a, n, v & mask] for a, n, v, mask in fields]


def phy_bmcr(action):
    return {3: 0, 4: 0x100, 5: 0x2000, 6: 0x2100, 7: 0x4100,
            8: 0x6100, 9: 0x100, 10: 0x2100, 11: 0x2100, 12: 0x2100}.get(action, 0x3100)


def wake_stimulus(cause):
    mac = bytes.fromhex("020000000087")
    header = mac + bytes.fromhex("0200000000880842")
    if cause in ("magic", "near-match", "masked", "simultaneous"):
        payload = bytearray(b"\xff" * 6 + mac * 16)
        if cause == "near-match":
            payload[-1] ^= 1
        return (header + payload).hex()
    if cause == "broadcast":
        header = b"\xff" * 6 + header[6:]
    return (header + bytes(range(46))).hex() if cause in ("filter", "broadcast", "address") else ""


def hbi_phases(pdi, addresses, width):
    """Address pins for little-endian BYTE_TEST, including index pair 1."""
    kind, unit = pdi & 6, width // 8
    if kind == 4 and addresses:
        # Index 0 signature, HBI_CFG, index 1 pointer, then data 1.
        pins = [*range(0, 2, unit), 0x1c, *range(8, 12, unit)]
        pins.extend(12 + i * unit for i in range(len(addresses)))
        return [[a] for a in pins]
    if kind == 6:
        return [[a] for a in addresses]
    encoded = [a // unit for a in addresses]
    return [[a >> 8, a & 255] if kind == 2 else [a] for a in encoded]


def vectors(p, t):
    """Independent expected bytes and bounded channels for the normalized import."""
    case, part, pdi, selection = definition(p)
    option, exp = p["option"], t["expected"]
    stage = exp.get("stage")
    if case == 75:
        action = exp["action"]
        fault = {"open": 1, "short": 2}.get(exp["cable"], 0)
        return dict(partner=p["partner"], target_link=[1, int(action == 13), 1],
                    partner_link=[1, int(action == 13), 1], companion_link=[1, 1, 1], companion_errors=[5, 5, 5],
                    core_control_writes=[], pdi_test_launches=int("refusal" not in exp),
                    control=[0x3100, phy_bmcr(action), 0x3100], mi_detection=[0, 0, 0],
                    test_us=2600, link_restore_us=30000,
                    tdr_raw=(fault << 9) | (0x10a if fault else 0), cable_cm=1000 if fault or action == 13 else 0,
                    decoded_cm=1000 if fault or action == 13 else 0, matched_raw=10 if action == 13 else 0,
                    frames_tx=16 if 7 <= action <= 10 else 0, frames_rx=16 if 7 <= action <= 10 else 0)
    if case == 76:
        before = bytes.fromhex(p["image"])
        at = option["word"] * 2
        after = before[:at] + option["replacement"].to_bytes(2, "little") + before[at+2:]
        return dict(original_hex=before.hex(), equipment_backup_hex=before.hex(),
                    readback_hex=(after if stage == "write-once" else before).hex(), restored_hex=before.hex(),
                    assigned=int(stage != "unowned"), writable=int(stage != "protected"),
                    idle=int(stage != "busy"), addressed_word=option["word"] if stage == "write-once" else -1,
                    commands=[1, 2, 1] if stage == "write-once" else [4] if stage == "reload-once" else [],
                    startup=observed_startup(p) if stage in ("reload-once", "cold-restore") else [],
                    validation_begins_us=30000 if stage in ("reload-once", "cold-restore") else 0)
    if case == 77:
        if stage == "sleep-access":
            address = {"byte-test": 0x64, "hw-cfg": 0x74, "pmt-ctrl": 0x84, "reset-ctl": 0x1f8}[exp["register"]]
            return dict(mosi=f"03{address:04x}000000" + ("00" if part == 9252 else "ff"),
                        miso_hex="00000000", response="silent", cs_wake=True, other_stimuli=0,
                        pre_access_ua=90000, wake_time_us=1500, host_edges=0, frames=1,
                        reset_confirmed=True, startup=observed_startup(p))
        if exp.get("phy_defaults"):
            defaults = [[dev, index, value, mask] for dev in (3, 7, 30)
                        for index, value, mask in ((5, 0x0088, 0x00ff), (6, 0x4000, 0xe000))]
            defaults.append([30, 8, 0x8000, 0xc000])
            if part != 9252:
                defaults.extend([[3, 20, 0, 0x007e], [7, 60, 0, 2], [7, 61, 0, 0x007e], [3, 22, 0, 0xffff]])
            return dict(mmd_defaults=defaults, mmd=[item[:3] for item in defaults])
        state, cause, port = exp["state"], exp["cause"], exp["port"]
        wakes = cause not in ("near-match", "masked")
        bits = {"magic": 1 << 8, "filter": 1 << 8, "broadcast": 1 << 8, "address": 1 << 8, "energy": 1 << 7,
                "link-up": 1 << 9, "link-down": 1 << 4, "simultaneous": 1 << 8}
        status = bits.get(cause, 0)
        return dict(packet_hex=wake_stimulus(cause), gate_us=1000,
                    currents_ua=[145000, 90000 if state else 143000, 145000],
                    clock_counts=[25000, 0 if state == 3 and part != 9252 else 25000, 25000],
                    state_codes=[0, state, 0], pin_edges=int(bool(status)),
                    phy_power_down=[state == 3, state == 3], other_sources_masked=True,
                    powered_irq=selection == "irq" and state != 3,
                    phy_flags=[status if port == 0 or cause == "simultaneous" else 0,
                               status if port == 1 or cause == "simultaneous" else 0],
                    classified="ambiguous" if cause == "simultaneous" else cause if wakes else "none",
                    entry_us=100, stimulus_us=1000, wake_edge_us=1500 if wakes else -1,
                    first_access_us=22000, recovery_us=24000, old_token_uses=0,
                    startup=observed_startup(p))
    if case in (78, 79):
        # A system BYTE_TEST cannot trigger WAIT (section 9.3.1). The stuck
        # control stops the initial scratch save before the first data clock.
        ram = t["args"][0] == 8
        address = 0x1100 if ram or stage == "stuck" else 0x3064
        if ram:
            size = ram_bytes(t)
            mosi, payload = direct_frame(address, size), pattern(address, size).hex()
        elif stage == "stuck":
            mosi, payload = "0b51001000", ""
        elif stage == "interrupt-transfer":
            mosi, payload = direct_frame(0x1100, 16), ""
            address = 0x1100
        elif stage == "interrupt-write":
            address = 0x1100
            payload = pattern(address, 16).hex()
            mosi = "02d100" + payload
        else:
            mosi, payload = "033064000000ff", "21436587"
        if case == 79 and selection == "setcfg" and stage == "transfer":
            cfg = bytes([1, 1, 0, 0, 1] + [0, 0, 1, 0, 0, 2, 0, 0, 1, 0, 0, 4] +
                        [0] * 17 + [3] + [0] * 5).hex()
        else:
            cfg = ""
        checks = dict(mosi=mosi, payload_hex=payload, peer_hex=payload, setcfg_hex=cfg,
                      write_hex="02d100" + payload if ram else "",
                      following_wait_ps=[ceil(32 * 10**12 / p["hz"]) + 2 * p["limits"]["uncertainty_ps"]]
                                        * (ram_bytes(t) // 4 - 1) if ram else [],
                      internal_wait_ps=ceil(9 * 10**12 / p["hz"]) + 2 * p["limits"]["uncertainty_ps"] if ram else 0,
                      write_to_read_ns=2500 if ram else 0,
                      extra_clock_edges=0, fallback_frames=0)
        if case == 79:
            checks.update(reset_counts_verified=stage == "reset-defaults",
                          config_writes=int(bool(cfg)))
        if case == 78:
            checks.update(startup=observed_startup(p), region=address,
                          user_ram=[[1, 0x10, 0xa5, 0x10]] if stage == "user-ram" else [],
                          sm0=[0x1000, 16, 0] if stage == "manager" else [],
                          peer_sm0=[0x1000, 16, 0] if stage == "manager" else [],
                          peer_image_hex=pattern(0x1000, 16).hex() if stage == "manager" else "",
                          released_once=stage == "manager",
                          irq_causes=[1, 0] if stage == "interrupt" else [],
                          clock_pairs_ns=[[100000, 100000], [1100000, 1100000]] if stage == "clock" else [])
        if selection == "waitack" and (ram or stage == "stuck"):
            checks.update(active_low=True, drive="open-drain", pull_ohms=4700, wait_at_reset_mv=p["rail_mv"],
                          wait_asserted_mv=30, wait_released_mv=p["rail_mv"],
                          wait_assert_ns=10, wait_ack_ns=800 if stage != "stuck" else -1)
        return checks
    if case == 80:
        command = {"dual-data": 0x3b, "dual-io": 0xbb, "quad-data": 0x6b,
                   "quad-io": 0xeb, "sqi": 0x0b}[selection]
        width = 2 if selection.startswith("dual") else 4
        ambiguous = stage == "ambiguous"
        fallback = stage == "reset-fallback"
        payload = pattern(0x1100, 4).hex() if not (ambiguous or fallback) else ""
        dummy = {"dual-data": 1, "dual-io": 2, "quad-data": 1, "quad-io": 4, "sqi": 3}[selection]
        prefix = (f"{command:02x}" + ("5100" if pdi == 130 else "0000") +
                  ("" if part == 9252 else "04") + "00" * dummy)
        write = {"dual-data": 0x32, "dual-io": 0xb2, "quad-data": 0x62, "quad-io": 0xe2, "sqi": 2}[selection]
        return dict(command=command, lane_widths=[4 if selection == "sqi" else 1,
                    width if selection.endswith("-io") or selection == "sqi" else 1, width],
                    pin_order=list(range(width)), read_prefix_hex=prefix if payload else "",
                    write_hex=f"{write:02x}" + ("d100" if pdi == 130 else "0020") + payload if payload else "",
                    line_setup_ns=[20]*width, line_hold_ns=[20]*width, line_turnaround_ns=[30]*width,
                    payload_hex=payload, peer_hex=payload,
                    mode_path=(["spi", "unknown"] if ambiguous else ["reset", "spi"] if fallback
                               else ["spi", selection, "spi"]),
                    transitions_hex=(["38"] if ambiguous else [] if fallback else ["38", "ff"])
                    if selection == "sqi" else [],
                    fallback_frames=0, contention_ns=0, turnaround_ns=30, dummy_clocks=6 if selection == "sqi" else 8,
                    restored_scratch_hex="" if ambiguous else "00000000",
                    startup=observed_startup(p) if fallback else [])
    if case == 81:
        width = exp["width"]
        addr = 0x3064 if pdi >= 0x90 else 0x64
        unit = width // 8
        values = [0x21, 0x43, 0x65, 0x87] if width == 8 else [0x4321, 0x8765]
        no_cycles = stage == "first-write"
        cut = stage == "cut-dword"
        addresses = [] if no_cycles else [addr + i * unit for i in range(len(values))]
        waited = not no_cycles and selection != "fixed" and pdi >= 0x90
        enables = stage == "byte-enables" and width == 16
        indexed = pdi & 6 == 4
        return dict(addresses=addresses, data_words=[] if no_cycles else values[:len(addresses)],
                    address_phases=hbi_phases(pdi, addresses, width),
                    cut_address=(0x1100 if pdi >= 0x90 else 0) if cut else -1,
                    cut_bytes=unit if cut else 0, parallel_reset_required=cut,
                    handshake=([1, 0] if selection == "push-pull" else [0, 1]) if waited else [],
                    bootstrap_strobe_ns=720 if addresses and pdi >= 0x90 else 0,
                    bootstrap_index_write_ns=600 if addresses and indexed and pdi >= 0x90 else 0,
                    ack_ns=260 if waited else 0, wait_release_ns=5 if waited else 0,
                    access_ns=275 if waited else 25 if addresses else 0,
                    first_is_read=not no_cycles, contention_ns=0, strobe_ns=720 if addresses else 0,
                    setup_ns=30 if addresses else 0, recovery_ns=40 if addresses else 0,
                    release_ns=5 if addresses else 0, host_release_ns=5 if addresses else 0,
                    be_levels=[2, 1] if enables and not indexed else [],
                    index_words=[0x10f80, 0x0f81] if enables and indexed else [],
                    user_ram=([[0, 0x20, 0xa5, 0x20], [1, 0x10, 0xa5, 0x10]] if stage == "byte-enables"
                              else [[1, 0x10, 0xa5, 0x10]] if stage in ("register", "posted-read") else []),
                    scratch_hex=pattern(0x1100, 16).hex() if stage == "ram" else "",
                    posted_gap_ns=650 if stage == "posted-read" else 0, pdi=pdi,
                    loaded=observed_startup(p) if stage in ("startup", "retire-revalidate") else [])
    if case == 82:
        wrong = stage == "wrong-interface"
        missing = stage == "missing-final-ff"
        no_wait = stage == "no-wait-byte"
        mosi = "832628000000ff" if no_wait else "83262cff000000" + ("" if missing else "ff")
        return dict(mosi="" if wrong else mosi,
                    event_hex="" if wrong else "010000" if stage == "event" else "000000",
                    irq_causes=[1, 0] if stage == "event" else [],
                    data_hex="" if wrong else "214365" if missing else "21436587",
                    interaccess_ns=2000 if not wrong else 0, ready_to_sample_ns=15 if not wrong else 0,
                    address_to_data_ns=400 if no_wait else 0,
                    wait_bytes=int(not wrong and not no_wait), error_count_before=0, error_count=int(missing),
                    error_code=0x50 if missing else 0,
                    peer_hex="21436587" if not wrong else "", startup=observed_startup(p) if stage == "startup" else [],
                    user_ram=[[1, 0x10, 0xa5, 0x10]] if stage == "register" else [],
                    scratch_hex=pattern(0x1100, 16).hex() if stage == "ram" else "")
    if case == 83:
        good_load = stage in ("initial", "reload", "retire-revalidate")
        answer = p["image"][:32] if good_load else (p["image"][64:80] if stage == "network-read"
                                                  else "a55a" if stage == "network-write" else "")
        requests = {"initial": [4, 4], "reload": [4, 4], "retire-revalidate": [4, 4],
                    "network-read": [1], "network-write": [2], "reset-mid-load": [4, 4],
                    "error-answer": [1], "missing-answer": [1], "host-stopped": [1]}.get(stage, [])
        runtime = stage in ("network-read", "network-write", "reload", "missing-answer", "error-answer")
        acknowledgements = {"missing-answer": [], "host-stopped": [], "error-answer": [0x900],
                            "reset-mid-load": [0x400]}.get(stage, [cmd << 8 for cmd in requests])
        return dict(bootstrap_commands=[4, 4] if runtime else [],
                    bootstrap_addresses=[0, 4] if runtime else [],
                    peer_bootstrap_hex=p["image"][:32] if runtime else "",
                    acknowledgements=acknowledgements, bootstrap_ack=[0x400, 0x400] if runtime else [],
                    bootstrap_end_us=100 if runtime else 0, bootstrap_access_us=110 if runtime else 0,
                    bootstrap_image_hex=p["image"][:32] if runtime else "",
                    commands=requests, word_addresses=([0, 4] if len(requests) == 2 else [16] if requests else []),
                    payload_hex=answer, peer_hex=answer, error=0x0800 if stage == "error-answer" else 0,
                    payload_end_us=300 if stage == "reload" else 100 if good_load else 0,
                    next_access_us=310 if stage == "reload" else 110 if good_load else 0,
                    second_request_us=900 if stage == "reset-mid-load" else 0,
                    reset_during_load_us=1000 if stage == "reset-mid-load" else 0,
                    loaded=observed_startup(p) if good_load else [],
                    network_while_stopped=stage == "host-stopped",
                    host_edges_after_stop=0, bootstrap_pdi=pdi, loaded_pdi=pdi)
    if case == 84:
        inputs = [i for i in range(4) if not int.from_bytes(bytes.fromhex(p["image"])[6:8], "little") & 1 << (i // 2)]
        outputs = [i for i in range(4) if i not in inputs]
        walk = ([0, *(1 << i for i in (inputs if stage == "walking-in" else outputs)), 0]
                if stage in ("walking-in", "walking-out") else [])
        pads = digital_pads(part)
        repeat = stage in ("reset", "link-loss")
        return dict(config_hex=p["image"][:32], device_emulation=True, package_pins=pads,
                    inactive_during_fault=repeat, peer_after_reset_or_link=[[0,1,2,0],[0,4,8,0]] if repeat else [],
                    pads_after_reset_or_link=[[0,1,2,0],[0,4,8,0]] if repeat else [],
                    peer_address=0x0F00 if stage == "walking-out" else
                    0x1000 if stage == "walking-in" else 0, peer_patterns=walk, pad_patterns=walk,
                    input_mask=sum(1 << i for i in inputs), output_mask=sum(1 << i for i in outputs),
                    input_event="frame", output_event="frame-end", outvalid_active_high=True,
                    update_us=15 if stage == "update" or repeat else 0,
                    input_sample_us=10 if stage == "walking-in" or repeat else 0,
                    watchdog_us=100000 if stage == "watchdog" else 0,
                    outvalid_edges=int(stage in ("update", "watchdog") or repeat), output_final=0, host_edges=0,
                    restore_drives=0)
    ports = exp["ports"]
    lost = int(stage[-1]) if stage.startswith("link-") else -1
    up = [int(i != lost and stage not in ("reset", "power-loss")) for i in range(ports)]
    return dict(connections=list(range(ports)), initial_links=[1]*ports,
                phy_route=["mii", "b", "a"] if selection == "mii" else ["a", "b"],
                observed_links=up, final_links=[1]*ports, forwarded=up.copy(),
                frequency_hz=25000000, signal_detect=up.copy() if selection == "fiber" else [],
                fx_strap_mv=[20, p["rail_mv"], p["rail_mv"]] if selection == "fiber" else [],
                mi_detection=bytes.fromhex(p["image"])[11] >> 7, isolation_ohms=1000000,
                jtag_id={9252: 0x00101445, 9253: 0x002D1445, 9254: 0x002E1445}[part] if stage == "scan" else 0,
                scan_disconnected=stage != "scan", normal_pdi=pdi, reader_hex=p["image"], host_edges=0,
                reset_hold_us=2000 if stage == "reset" else 0, link_restore_us=30000,
                powered_down=stage == "power-loss", isolated_before_scan=stage == "scan")


def expects_stop(t):
    stage = t["expected"].get("stage")
    return stage in ("interrupt-transfer", "interrupt-write", "stuck", "ambiguous", "cut-dword",
                     "reset-mid-load", "missing-answer")


def expected_terminal(t):
    exp = t["expected"]
    if expects_stop(t):
        return "interrupted"
    if exp.get("refusal") or exp.get("stage") in ("unowned", "protected", "busy", "first-write",
                                                 "wrong-interface", "external-straps"):
        return "refused"
    return "completed"


def needs_fresh_boot(t):
    return t["case"] >= 75 and t["name"].endswith(
        ("-retire-revalidate", "-reset-fallback", "-reset-defaults"))


def silent_control(t):
    return t["case"] in (84, 85) or t["expected"].get("stage") in (
        "first-write", "wrong-interface", "external-straps", "host-stopped")


def lane_clocks(data):
    command, address, payload = data["lane_widths"]
    prefix = len(data["read_prefix_hex"]) // 2
    if not prefix:
        return 8  # At least the entry command or first command after reset.
    return 8 // command + (prefix - 1) * 8 // address + 32 // payload


def option_sample(p, t):
    values = vectors(p, t)
    terminal = expected_terminal(t)
    case = t["case"]
    active_ps = max(2000000, len(values.get("mosi", "")) * 4 * 10**12 // max(1, p["hz"]))
    if silent_control(t):
        active_ps = 0
    elif case == 80:
        active_ps += ceil(lane_clocks(values) * 10**12 / p["hz"])
    elif case == 81:
        active_ps = len(values["addresses"]) * values["strobe_ns"] * 1000
    elif case == 82:
        active_ps += 2_500_000
    if case in (78, 79):
        # Include CS setup and hold plus slack for the two timestamp errors.
        active_ps += 2_100_000 if p["adapter"] == "s3-spi2" else 100_000
        if t["expected"]["stage"] == "stuck":
            active_ps += 1_000_000  # GPIO guard after the dummy byte.
    if case == 79 and t["args"][0] == 8 and t["expected"]["option"] in ("pause", "waitack"):
        # Model two ticks per DWORD and the GPIO guard when the pulse was missed.
        stop_ns = 3000 if t["expected"]["option"] == "waitack" else 2000
        values["internal_wait_ps"] += stop_ns * 1000
        values["following_wait_ps"] = [v + stop_ns * 1000 for v in values["following_wait_ps"]]
        active_ps += ram_bytes(t) // 4 * stop_ns * 1000
    # Keep the instrument's identification with its samples, independently of
    # the operator's outer record tag. Crossed traces can have identical bytes.
    capture = {k: p[k] for k in ("source", "run", "profile", "board", "assembly", "part", "design",
                                 "silicon", "adapter", "build", "firmware", "pdi", "hz")}
    capture.update(profile_ref=digest(p), variant=p["option"]["variant"], pin_map_ref=p["option"]["pin_map_ref"],
                   medium_ref=p["option"]["medium_ref"], request=t["request"])
    data = dict(t["expected"], capture=capture, terminal=terminal, elapsed_us=200000,
                fault_us=1000 if terminal == "interrupted" else 0,
                retired_us=1100 if terminal == "interrupted" else 0,
                last_edge_us=1050 if terminal == "interrupted" else 0, retries=0, release_failures=0,
                unexpected_effects=0, effect_state="possible" if terminal == "interrupted" else
                "complete" if t["name"] in ("eeprom-write-once", "eeprom-reload-once") else "none",
                active_ps=active_ps, setup_ns=20 if active_ps else 0, hold_ns=20 if active_ps else 0,
                current_peak_ua=150000,
                pad_contention_ps=0, outputs_inhibited=True)
    data.update(values)
    if p["hz"] and active_ps:
        data.update(measured_hz=p["hz"], shortest_half_ps=10**12 // (2 * p["hz"]),
                    receiver_margin_ps=5000, cs_setup_ps=1000000, cs_hold_ps=1000000,
                    cs_idle_ps=1000000)
    if needs_fresh_boot(t):
        data.update(previous_boot=10000 + t["request"] - 1, reset_us=1200, validated_us=32000)
    if case == 75 and t["expected"].get("refusal"):
        data.update(control=[0x3100]*3, target_link=[1]*3, partner_link=[1]*3,
                    mi_detection=[int(t["expected"]["refusal"] == "mi-detection")]*3,
                    tdr_raw=0, cable_cm=0, decoded_cm=0)
    return data


# Other fields in the normalized capture are discrete independent vectors.
# These bounds accept actual measurements with calibrated uncertainty.
MEASUREMENTS = {
    "setup_ns", "hold_ns", "active_ps", "elapsed_us", "current_peak_ua", "retired_us", "last_edge_us",
    "fault_us", "gate_us", "currents_ua", "clock_counts", "entry_us", "stimulus_us", "first_access_us",
    "wake_edge_us", "test_us", "link_restore_us", "reset_hold_us", "address_to_data_ns",
    "recovery_us", "cable_cm", "decoded_cm", "internal_wait_ps", "write_to_read_ns", "turnaround_ns",
    "strobe_ns", "release_ns", "recovery_ns", "posted_gap_ns", "wait_ack_ns", "wait_assert_ns",
    "pull_ohms", "wait_at_reset_mv", "wait_asserted_mv", "wait_released_mv", "validation_begins_us",
    "ready_to_sample_ns", "interaccess_ns", "payload_end_us", "next_access_us", "update_us",
    "input_sample_us", "watchdog_us", "frequency_hz", "isolation_ohms", "previous_boot", "reset_us",
    "validated_us", "user_ram", "clock_pairs_ns", "companion_errors", "tdr_raw", "matched_raw", "mmd",
    "fx_strap_mv", "line_setup_ns", "line_hold_ns", "line_turnaround_ns", "restored_scratch_hex",
    "ack_ns", "wait_release_ns", "access_ns", "host_release_ns", "bootstrap_end_us", "bootstrap_access_us",
    "following_wait_ps", "core_control_writes", "second_request_us", "reset_during_load_us",
    "bootstrap_strobe_ns", "bootstrap_index_write_ns", "measured_hz", "shortest_half_ps",
    "receiver_margin_ps", "cs_setup_ps", "cs_hold_ps", "cs_idle_ps",
    "network_while_stopped", "miso_hex", "response", "cs_wake", "pre_access_ua", "wake_time_us",
}


def fixed_vector(t, sample):
    return {k: v for k, v in sample.items() if k not in MEASUREMENTS
            and not (k == "commands" and t["name"] == "eeprom-write-once")}


def verify_read_repeats(commands):
    require(type(commands) is list and 3 <= len(commands) <= 18 and all(type(cmd) is int for cmd in commands)
            and commands[:2] == [1, 2] and all(cmd == 1 for cmd in commands[2:]),
            "expected one pre-read, one WRITE and 1 to 16 verification READs")
    return len(commands) - 3


def continuous_bounds(p, clocks):
    """First and last whole ps a capture may show for this many SCK clocks without a stop.

    Admission and the comparison share these bounds. An empty range has first > last.
    """
    limits = p["limits"]
    fastest = min(p["ceiling_hz"] * 10**6, p["hz"] * (10**6 + limits["clock_error_ppm"]))  # uHz
    slowest = p["hz"] * (10**6 - limits["clock_error_ppm"])
    # Section 9.3.2.3 requires 610 ns.
    first = max(610000, -(-clocks * 10**18 // fastest))
    error = 2 * limits["uncertainty_ps"]
    return first + error, clocks * 10**18 // slowest - error


def continuous_intervals(t):
    """Clocks in each FASTREAD interval that this request captures without a clock stop."""
    if t["case"] not in (78, 79) or t["args"][0] != 8 or t["expected"].get("option") in ("pause", "waitack"):
        return {}
    return {"first sample": 9, **({"following DWORD": 32} if ram_bytes(t) > 4 else {})}


def check_intervals(p):
    """Refuse a declared uncertainty that no capture of a continuous interval could pass."""
    uncertainty = p["limits"]["uncertainty_ps"]
    for t in option_trials(p):
        for name, clocks in continuous_intervals(t).items():
            first, last = continuous_bounds(p, clocks)
            largest = uncertainty + (last - first) // 4
            require(first <= last, f"{t['name']}: no {name} interval ({clocks} clocks at {p['hz']} Hz, "
                    f"{p['limits']['clock_error_ppm']} ppm) can pass with uncertainty_ps {uncertainty}; " +
                    (f"the largest that works is {largest}" if largest > 0 else "no uncertainty works"))


def check_direct_frame(p, t, data, selection, ns):
    # Use ps for the measured nine-clock interval. At 12 MHz the entire
    # allowed range above 750 ns at 1000 ppm is less than one ns wide.
    sample = data["internal_wait_ps"] / 1000
    idle = data["write_to_read_ns"]
    active = data["active_ps"] / 1000
    tolerance = p["limits"]["clock_error_ppm"] / 10**6
    shortest = 10**9 / min(p["ceiling_hz"], p["hz"] * (1 + tolerance))
    clocks = len(data["mosi"]) * 4
    s3 = p["adapter"] == "s3-spi2"
    # Port::beginFrame and endFrame each add one us with CS active.
    # From the first rising edge to the last there are clocks - 1 periods.
    guard = 1000 if s3 else 0
    setup = max(guard, p["limits"]["cs_setup_ps"] / 1000)
    hold = max(guard, p["limits"]["cs_hold_ps"] / 1000)
    minimum = setup + (clocks - 1) * shortest + 5.5 + hold
    require(data["setup_ns"] + data["hold_ns"] <= active and
            idle + active <= data["elapsed_us"] * 1000, "direct timing exceeds capture")
    if t["args"][0] != 8:
        require(sample == idle == 0 and not data["following_wait_ps"], "no readback interval on this frame")
        if data["stage"] == "stuck":
            minimum += 1000  # WAIT sampling guard after the dummy byte.
        require(active - ns >= minimum, "direct wire schedule")
        return

    # Section 9.3.2.3. The preceding write ends on a full DWORD. On S3,
    # endFrame also waits one us with CS high, then waitDirect waits two
    # observed ticks (at least one full us) after retirement.
    gap = max(2000 if s3 else 490, p["limits"]["cs_idle_ps"] / 1000)
    require(sample - ns >= 610 and idle - ns >= gap, "FASTREAD or posted DWORD write margin")
    minimum += sample - 9 * shortest
    following = data["following_wait_ps"]
    require(len(following) == ram_bytes(t) // 4 - 1, "missing DWORD interval")
    continuous = continuous_intervals(t)
    for interval in following:
        duration = interval / 1000
        if continuous:
            first, last = continuous_bounds(p, continuous["following DWORD"])
            require(first <= interval, "early following DWORD")
            require(interval <= last, "unexpected clock stop")
        else:
            require(duration - ns >= max(610, 32 * shortest), "early following DWORD")
            require(duration - ns >= 32 * shortest + 1000, "missing following clock stop")
        minimum += duration - 32 * shortest
    if not continuous:
        # Two observed microsecond ticks guarantee at least one full tick.
        # The WAIT_ACK adapter also waits one microsecond before sampling GPIO.
        require(sample - ns >= 9 * shortest + 1000, "missing first clock stop")
        if selection == "waitack":
            latest_ack = data["wait_ack_ns"] + ns
            require(latest_ack < sample, "read sampled before ACK")
            # Port::transfer guards the GPIO after the eight dummy clocks.
            # If WAIT already ended, exchangeSegments must also wait two ticks.
            if data["wait_ack_ns"] - ns < 8 * shortest + 1000:
                require(sample - ns >= 9 * shortest + 2000, "missing timed guard after missed WAIT")
    else:
        first, last = continuous_bounds(p, continuous["first sample"])
        require(first <= data["internal_wait_ps"] <= last, "first sample inconsistent with continuous SCK")
    require(active - ns >= minimum, "missing direct frame or held-CS time")


def compare_option(p, t, data):
    sample = option_sample(p, t)
    shape(data, sample)
    require(all(data[k] == v for k, v in fixed_vector(t, sample).items()),
            "optional vector, operation effect, cleanup or refusal mismatch")
    case, _, pdi, selection = definition(p)
    limits = p["option"]["limits"]
    ns = 2 * p["limits"]["uncertainty_ps"] / 1000
    require(0 < data["elapsed_us"] <= p["limits"]["wait_ms"] * 1000 and
            0 < data["current_peak_ua"] <= limits["current_max_ua"], "operation duration or current limit")
    if silent_control(t):
        require(data["active_ps"] == data["setup_ns"] == data["hold_ns"] == 0,
                "host activity on a silent control")
    else:
        require(data["setup_ns"] - ns >= limits["input_setup_ns"] and
                data["hold_ns"] - ns >= limits["input_hold_ns"] and
                (data["setup_ns"] + data["hold_ns"]) * 1000 <= data["active_ps"] <= data["elapsed_us"] * 1000000,
                "pin timing or missing activity")
        if p["hz"]:
            clock = data["measured_hz"]
            budget = p["limits"]
            error = 2 * budget["uncertainty_ps"]
            require(0 < clock <= p["ceiling_hz"] and
                    abs(clock - p["hz"]) * 10**6 <= budget["clock_error_ppm"] * p["hz"] and
                    5500 + error <= data["shortest_half_ps"] <= 10**12 / (2 * clock) + error and
                    budget["margin_ps"] + error <= data["receiver_margin_ps"] <= 10**12 / clock and
                    all(budget[key] + error <= data[key] <= data["elapsed_us"] * 10**6
                        for key in ("cs_setup_ps", "cs_hold_ps", "cs_idle_ps")),
                    "SPI frequency, edge, receiver or CS margin")
    if expects_stop(t):
        require(0 < data["fault_us"] <= data["last_edge_us"] <= data["retired_us"] < data["elapsed_us"]
                and data["retired_us"] - data["fault_us"] <= p["limits"]["recovery_us"],
                "unconfirmed retirement")
    else:
        require(not any(data[k] for k in ("fault_us", "last_edge_us", "retired_us")), "unexpected interruption")
    stage = t["expected"].get("stage")
    if needs_fresh_boot(t):
        require(0 < data["previous_boot"] < 2**64 and
                0 < data["reset_us"] < data["validated_us"] <= data["elapsed_us"] and
                data["validated_us"] - data["reset_us"] <= p["limits"]["recovery_us"],
                "invalid reset or startup window")
    if "user_ram" in data:
        require([row[0] for row in data["user_ram"] if len(row) == 4] ==
                [row[0] for row in sample["user_ram"]] and
                len(data["user_ram"]) == len(sample["user_ram"]) and
                all(0 <= before == after <= 255 and value == 0xa5
                    for _, before, value, after in data["user_ram"]), "User RAM readback or restoration")
    if case == 75:
        if data["cable"] in ("open", "short", "matched"):
            require(0 < data["cable_cm"] <= 15000 and 0 <= data["decoded_cm"] <= 15000 and
                    abs(data["decoded_cm"] - data["cable_cm"]) <= limits["cable_error_cm"], "TDR cable comparison")
        else:
            require(data["cable_cm"] == data["decoded_cm"] == 0, "unexpected cable result")
        writes = data["core_control_writes"]
        require(not writes or (data["mi_detection"][1] and len(writes) <= 32 and
                all(type(word) is int and 0 <= word <= 0xffff for word in writes)),
                "unexpected autonomous PHY write")
        require(0 < data["test_us"] <= data["link_restore_us"] <= data["elapsed_us"] and
                data["link_restore_us"] <= limits["link_max_us"], "PHY test or link restoration time")
        counters = data["companion_errors"]
        require(len(counters) == 3 and 0 <= counters[0] <= 0xff and counters == [counters[0]] * 3 and
                0 <= data["matched_raw"] <= (15 if data["action"] == 13 else 0) and
                0 <= data["tdr_raw"] <= 0xffff and (data["tdr_raw"] & 0x8700) == (sample["tdr_raw"] & 0x8700) and
                (sample["tdr_raw"] != 0 or data["tdr_raw"] == 0), "PHY raw diagnostics or companion errors")
    if case == 76:
        if stage == "write-once":
            verify_read_repeats(data["commands"])
        require(0 < data["validation_begins_us"] < data["elapsed_us"]
                if stage in ("reload-once", "cold-restore") else data["validation_begins_us"] == 0,
                "wrong startup window")
    if case == 77 and stage == "sleep-access":
        raw = data["miso_hex"]
        require(len(raw) == 8 and bytes.fromhex(raw).hex() == raw and
                0 < data["pre_access_ua"] <= min(limits["sleep_max_ua"], data["current_peak_ua"]),
                "missing sleep register capture")
        observed = int.from_bytes(bytes.fromhex(raw), "little")
        if data["response"] == "silent":
            require(observed in (0, 0xffffffff), "driven data on silent frame")
        else:
            require(data["response"] == "answered" and observed < 0xffffffff and
                    (data["register"] != "byte-test" or observed == 0x87654321),
                    "invalid sleep response")
        require(0 < data["wake_time_us"] <= min(limits["wake_max_us"], data["elapsed_us"])
                if data["cs_wake"] else data["wake_time_us"] == -1, "invalid CS wake observation")
    if case == 77 and "mmd" in data:
        require(len(data["mmd"]) == len(sample["mmd_defaults"]) and
                all(len(row) == 3 and row[:2] == [device, index] and 0 <= row[2] <= 0xffff and
                    row[2] & mask == value
                    for row, (device, index, value, mask) in zip(data["mmd"], sample["mmd_defaults"])),
                "extended PHY defaults or repeat read")
    if case == 77 and "state" in data:
        currents = data["currents_ua"]
        require(len(currents) == 3 and all(0 < i <= data["current_peak_ua"] for i in currents)
                and (not data["state"] or 0 < currents[1] <= limits["sleep_max_ua"])
                and 0 < data["entry_us"] < data["stimulus_us"] < data["recovery_us"] < data["elapsed_us"],
                "sleep entry or current")
        counts = data["clock_counts"]
        gate = data["gate_us"]
        require(len(counts) == 3 and 0 < gate <= data["elapsed_us"] and
                all(value == 0 if target == 0 else
                    abs(value * 1000000 - gate * 25000000) * 1000000
                    <= gate * 25000000 * limits["clock25_error_ppm"]
                    for value, target in zip(counts, sample["clock_counts"])), "CLK_25")
        access, edge = data["first_access_us"], data["wake_edge_us"]
        require(data["stimulus_us"] < access <= data["recovery_us"], "missing fresh post-wake access")
        if sample["wake_edge_us"] < 0:
            require(edge == -1, "uncommanded wake")
        else:
            require(data["stimulus_us"] < edge <= access and
                    edge - data["stimulus_us"] <= limits["wake_max_us"], "late wake")
    if case in (78, 79):
        check_direct_frame(p, t, data, selection, ns)
        if stage == "clock":
            pairs = data["clock_pairs_ns"]
            require(len(pairs) == 2 and all(len(pair) == 2 and
                        0 <= min(pair) <= max(pair) < 2**64 and
                        abs(pair[0] - pair[1]) <= 1000 * p["limits"]["timer_error_us"] for pair in pairs)
                    and 1_000_000 <= pairs[1][0] - pairs[0][0] <= data["elapsed_us"] * 1000,
                    "direct clock capture or peer correlation")
        elif case == 78:
            require(data["clock_pairs_ns"] == [], "unexpected clock capture")
        if "pull_ohms" in data:
            # Table 9-4 limits SCK to WAIT assertion (tSCK_WAIT) to 15 ns.
            for key in ("wait_at_reset_mv", "wait_asserted_mv", "wait_released_mv"):
                check_level(data[key], key != "wait_asserted_mv", p["limits"])
            require(1000 <= data["pull_ohms"] <= 10000 and
                    0 <= data["wait_assert_ns"] <= 15 - ns and
                    (data["wait_ack_ns"] == -1 if stage == "stuck" else
                     data["wait_assert_ns"] + ns < data["wait_ack_ns"] <= limits["wait_max_ns"] - ns),
                    "unmeasured or invalid WAIT_ACK")
    if case == 80:
        require(data["active_ps"] >= lane_clocks(data) * 10**12 / p["hz"], "incomplete lane clocks")
        for key, lower in (("line_setup_ns", "input_setup_ns"), ("line_hold_ns", "input_hold_ns"),
                           ("line_turnaround_ns", "input_setup_ns")):
            require(len(data[key]) == len(data["pin_order"]) and
                    all(limits[lower] <= n - ns and n <= data["elapsed_us"] * 1000 for n in data[key]),
                    "missing or short lane margin")
        require(data["turnaround_ns"] == min(data["line_turnaround_ns"]), "lane turnaround")
        restored = data["restored_scratch_hex"]
        require(len(restored) == len(sample["restored_scratch_hex"]) and bytes.fromhex(restored).hex() == restored,
                "missing lane scratch restoration")
    if case == 81 and not data["addresses"]:
        require(all(data[k] == 0 for k in ("strobe_ns", "recovery_ns", "release_ns", "host_release_ns",
                                            "ack_ns", "wait_release_ns", "access_ns", "posted_gap_ns",
                                            "bootstrap_strobe_ns", "bootstrap_index_write_ns")),
                "strobe on refused HBI access")
    if case == 81 and data["addresses"]:
        # Discovery uses fixed waits even with a wired WAIT pin. The
        # first indexed data read follows a posted index write. Include
        # delayed ACK until the loaded timing word has been checked.
        wide = data["width"] == 16
        indexed = pdi & 6 == 4
        first = (600 if wide else 460) if indexed else (340 if wide else 260)
        for key, minimum in (("bootstrap_strobe_ns", first if pdi >= 0x90 else 0),
                             ("bootstrap_index_write_ns", (560 if wide else 400) if indexed and pdi >= 0x90 else 0)):
            require(minimum + ns <= data[key] <= data["active_ps"] / 1000 if minimum else data[key] == 0,
                    "unverified HBI bootstrap timing")
        need = (320 if data["width"] == 16 else 240) if pdi >= 0x90 and selection == "fixed" else 32
        require(data["strobe_ns"] - ns >= need and data["setup_ns"] - ns >= 10 and
                data["recovery_ns"] - ns >= 13 and 0 <= data["release_ns"] <= limits["release_max_ns"] - ns
                and 0 <= data["host_release_ns"] <= limits["release_max_ns"] - ns
                and 0 < data["access_ns"] <= data["strobe_ns"] - ns
                and data["active_ps"] >= len(data["addresses"]) * data["strobe_ns"] * 1000
                and data["strobe_ns"] + data["recovery_ns"] <= data["elapsed_us"] * 1000
                and ((580 if data["width"] == 16 else 440) + ns <= data["posted_gap_ns"] <= data["elapsed_us"] * 1000
                     if stage == "posted-read" else data["posted_gap_ns"] == 0), "HBI strobes or turnaround")
        if data["handshake"]:
            require(10 + ns <= data["ack_ns"] <= limits["wait_max_ns"] - ns and
                    data["access_ns"] - data["ack_ns"] >= 5 + ns and
                    0 <= data["wait_release_ns"] <= limits["release_max_ns"] - ns, "HBI WAIT timing")
        else:
            require(data["ack_ns"] == data["wait_release_ns"] == 0, "unexpected HBI handshake")
    if case == 82 and stage == "wrong-interface":
        require(data["ready_to_sample_ns"] == data["interaccess_ns"] == data["address_to_data_ns"] == 0,
                "unexpected Beckhoff activity")
    elif case == 82:
        require(data["active_ps"] >= len(data["mosi"]) * 4 * 10**12 / p["hz"] +
                data["address_to_data_ns"] * 1000 and
                limits["input_setup_ns"] + ns <= data["ready_to_sample_ns"] <= data["active_ps"] / 1000 and
                data["interaccess_ns"] >= limits["interaccess_ns"] + ns and
                data["interaccess_ns"] * 1000 + data["active_ps"] <= data["elapsed_us"] * 10**6 and
                (data["address_to_data_ns"] - ns >= 240 if stage == "no-wait-byte"
                 else data["address_to_data_ns"] == 0), "Beckhoff data or CS margin")
    if case == 83:
        for active, start, stop in ((data["bootstrap_commands"], "bootstrap_end_us", "bootstrap_access_us"),
                                    (data["loaded"], "payload_end_us", "next_access_us")):
            require(0 < data[start] < data[stop] <= data["elapsed_us"]
                    and data[stop] - data[start] >= (3 if pdi != 128 else 5)
                    if active else data[start] == data[stop] == 0, "emulation transition timing")
        if stage == "reload":
            require(data["bootstrap_access_us"] < data["payload_end_us"], "reload overlaps bootstrap")
        if stage == "reset-mid-load":
            require(0 < data["second_request_us"] < data["reset_during_load_us"] == data["fault_us"],
                    "missing reset during second fragment")
        else:
            require(data["second_request_us"] == data["reset_during_load_us"] == 0, "unexpected load reset")
        require(stage == "host-stopped" or not data["network_while_stopped"], "unexpected stopped host")
    if case == 84:
        for key in ("update_us", "input_sample_us", "watchdog_us"):
            require(0 < data[key] <= min(limits["wake_max_us"], data["elapsed_us"]) if sample[key] else data[key] == 0,
                    "digital event timing")
    if case == 85:
        require(abs(data["frequency_hz"] - 25000000) <= 25 * limits["clock25_error_ppm"]
                and data["isolation_ohms"] >= 1000000
                and 0 < data["link_restore_us"] <= min(limits["link_max_us"], data["elapsed_us"])
                and (p["limits"]["reset_min_us"] <= data["reset_hold_us"] <= data["elapsed_us"]
                     if stage == "reset" else data["reset_hold_us"] == 0),
                "board reference clock, reset, link or isolation")
        straps = data["fx_strap_mv"]
        if selection == "fiber":
            # DS00001909A tables 11-9/10. Use the signal-detect straps and
            # leave more margin than the typical 1 V selection threshold.
            require(len(straps) == 3 and 0 <= straps[0] <= min(800, p["limits"]["low_max_mv"]) and
                    all(max(1200, p["limits"]["high_min_mv"]) <= mv <= p["rail_mv"] for mv in straps[1:]),
                    "fiber signal-detect straps")
        else:
            require(straps == [], "unexpected fiber strap capture")
    metrics = dict(duration_us=data["elapsed_us"], current_peak_ua=data["current_peak_ua"], terminal=data["terminal"])
    if "measured_hz" in data:
        metrics.update(measured_hz=data["measured_hz"])
    if case == 79 and stage == "transfer":
        metrics.update(option=selection, tested_hz=p["hz"], frame_ps=data["active_ps"],
                       first_margin_ps=data["internal_wait_ps"] - 610000 - 2 * p["limits"]["uncertainty_ps"],
                       following_margin_ps=min(data["following_wait_ps"]) - 610000 - 2 * p["limits"]["uncertainty_ps"])
    if case == 83 and stage == "host-stopped":
        metrics.update(network_while_stopped=data["network_while_stopped"])
    return metrics
