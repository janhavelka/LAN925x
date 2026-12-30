"""Case 75–85 declarations and offline instrument comparisons."""
from itertools import product
from math import ceil

from campaign_trials import pattern, require, shape, trial, startup_vector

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


def pin_roles(case, selection, pdi):
    adapter = interface(case, selection, pdi)
    if adapter == "equipment":
        if case == 84:
            # EEPROM word 3 bit 1 selects the whole DIGIO[3:2] pair.
            return {**{f"io{i}": "in" if i < 2 else "out" for i in range(4)},
                    "outvalid": "out"}
        return {"reset": "in", "refclk": "out",
                **({"signal-detect-a": "in", "signal-detect-b": "in"} if selection == "fiber" else {}),
                **({"mii-rx": "in", "mii-tx": "out", "mii-rxclk": "in", "mii-txclk": "in"}
                   if selection == "mii" else {})}
    if adapter.endswith("hbi"):
        width = 16 if pdi & 1 else 8
        address = (pdi & 6) >> 1
        roles = {f"ad{i}": "bidir" for i in range(width)}
        roles.update(cs="out", rd="out", wr="out")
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
    if p["adapter"].startswith("s3-"):
        forbidden = [*p["occupied"], 0, 3, 19, 20, *range(22, 38), 43, 44, 45, 46]
        require(not set(pins).intersection(forbidden) and max(pins) <= 48
                and (not p["debugger"] or not set(pins).intersection(range(39, 43))), "unsafe host pins")
    for key in ("pin_map_ref", "medium_ref"):
        require(type(opt[key]) is str and opt[key].strip() and
                (p["source"] == "model" or opt[key] != reference["option"][key]), "missing independent reference")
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
        low, high = p["limits"]["low_max_mv"], p["limits"]["high_min_mv"]
        active_high = expected["wait_electrical"]["active_high"]

        def level(mv, high_level):
            return high <= mv <= p["rail_mv"] if high_level else 0 <= mv <= low

        require(wait["drive"] == expected["wait_electrical"]["drive"] and wait["active_high"] == active_high
                and 1000 <= wait["pull_ohms"] <= 10000
                and level(wait["asserted_mv"], active_high) and
                all(level(wait[k], not active_high) for k in ("reset_mv", "idle_mv", "released_mv"))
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

    scope = dict(equipment=("partner", "cable"), permissions=("phy-test",),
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
                              f"Run {name} once. Record the raw diagnostic, partner and companion before, during and after.",
                              dict(phy=port, action=op, cable=cable), operation=2, a=port, b=op, **scope)
            for blocked, op in (("link-up", 11), ("mi-detection", 5)):
                yield add(f"phy-{port}-refuse-{blocked}",
                          f"Establish the {blocked} refusal condition independently before requesting the operation.",
                          dict(phy=port, action=op, cable="partner", refusal=blocked),
                          operation=2, a=port | (2 if blocked == "link-up" else 0), b=op, **scope)
        yield add("signal-quality", "Use good and attenuated links only after vendor confirmation of PHY_TSTWRITE.",
                  {}, optional=True, blocked="unsupported" if part == 9252 else "unknown", **scope)
    elif case == 76:
        opt = p["option"]
        scope = dict(equipment=("programmer",), permissions=("eeprom-change", "eeprom-reload", "reset"),
                     restore=(("eeprom_image", len(p["image"])//2), ("assignment", 2)))
        for name, operation in (("unowned", 3), ("protected", 3), ("busy", 3), ("write-once", 3),
                                ("reload-once", 4), ("cold-restore", 1)):
            yield add("eeprom-" + name,
                      f"Use only the separately approved sacrificial image and word {opt['word']}. "
                      f"Execute {name}. Acquire full independent original/readback/restored dumps. "
                      "For reload, capture completion and the first fresh validation; for cold-restore "
                      "verify the backup byte for byte before removing and restoring power. "
                      "Hold the operation at its before-state for refusal controls. A lost reply prohibits repetition.",
                      dict(stage=name, word=opt["word"], word_count=len(p["image"])//4),
                      operation=operation, **scope)
    elif case == 77:
        causes = ("cs", "magic", "filter", "near-match", "masked", "energy",
                  "link-up", "link-down", "simultaneous", "manual")
        for port, state, (index, cause) in product((0, 1), range(4), enumerate(causes)):
            if (state == 3) != (cause == "manual") or (state == 0 and cause == "cs"):
                continue
            yield add(f"wake-{port}-d{state}-{cause}",
                      f"Prepare D{state} and separately observe PHY {port} through {selection}. "
                      f"Inject only {cause}; for simultaneous apply both ports on the same trigger. "
                      "Use the supplied Ethernet bytes without FCS (let the generator append FCS). "
                      "Do not use a polling read to detect wake. Observe PME and clocks independently "
                      "until the explicit recovery access, then verify the new startup.",
                      dict(port=port, state=state, cause=cause, route=selection),
                      operation=5, a=port, b=state * 16 + index,
                      equipment=("current", "packet", "partner", "counter"), permissions=("power", "reset"),
                      restore=(("pmt_irq", 12), ("phy_wake", 24), ("phy_control", 4)))
        for port in (0, 1):
            yield add(f"wake-extended-defaults-{port}",
                      "Start with a cold, isolated PHY. Read the MMD defaults before enabling the "
                      "link or modifying the PHY masks. On 53/54 read and clear the wake error counter once.",
                      dict(phy_defaults=True, port=port), operation=6, a=port, b=int(part != 9252),
                      equipment=("partner",), permissions=("power", "reset"))
    elif case == 78:
        for name, op in (("wire", 1), ("startup-blocking", 1), ("startup-stepped", 1), ("user-ram", 7),
                         ("process-ram", 8), ("manager", 9), ("interrupt", 10), ("clock", 11),
                         ("interrupt-transfer", 12), ("retire-revalidate", 1)):
            yield add("direct-" + name,
                      f"Repeat the compatibility {name} method in the direct map at {p['hz']} Hz. "
                      "Decode the independent wire trace. For a cut, isolate and independently retire before reset.",
                      dict(stage=name, address=0x1100 if name in ("process-ram", "interrupt-transfer") else 0),
                      operation=op, a=int(name == "startup-stepped"),
                      equipment=("peer", "pulse", "fault_injector") if op == 12 else ("peer", "pulse"),
                      permissions=("scratch", "handoff", "irq", "clock", "reset"),
                      restore=(("scratch", 18), ("manager", 23)))
    elif case == 79:
        for stage in {"setcfg": ("transfer", "reset-defaults"), "long": ("transfer",),
                      "higher": ("transfer",), "pause": ("transfer",),
                      "waitack": ("transfer", "stuck", "retire-revalidate")}[selection]:
            yield add(f"rate-{selection}-{stage}",
                      f"Enable only {selection}. Capture {stage} and decode data, dummy and idle periods. "
                      "Measure WAIT drive, polarity and pull resistance with reset held and released before use.",
                      dict(option=selection, stage=stage), operation=12 if stage == "stuck" else
                      1 if stage != "transfer" else 8, a=int(selection == "long"), equipment=("peer", "fault_injector"),
                      permissions=("scratch", "reset", "bus-fault"), restore=(("scratch", 130),))
    elif case == 80:
        for stage, op in (("entry", 13), ("transfer-restore", 13), ("exit", 13),
                          ("ambiguous", 14), ("reset-fallback", 1)):
            yield add(f"lane-{selection}-{stage}",
                      f"Capture {selection} {stage} on all four lines. Compare direction, phase ordering and "
                      "turnaround. Restore scratch before leaving this mode. If entry/exit is uncertain, "
                      "inhibit the bus until independent reset restores serial SPI.",
                      dict(format=selection, stage=stage), operation=op, a=int(selection == "sqi"),
                      equipment=("pins", "peer", "fault_injector"), permissions=("lane-change", "scratch", "reset"),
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
                      "The first-write control must leave both strobes inactive.",
                      dict(stage=stage, width=16 if pdi & 1 else 8, wait=selection), operation=op,
                      a=int(stage == "byte-enables"),
                      equipment=("peer", "fault_injector"), permissions=("scratch", "reset", "bus-fault"),
                      optional=unsupported, blocked="unsupported" if unsupported else None,
                      restore=(("scratch", 18),))
    elif case == 82:
        for stage, op in (("startup", 1), ("register", 7), ("ram", 8), ("event", 10),
                          ("missing-final-ff", 17), ("wrong-interface", 18), ("no-wait-byte", 0)):
            yield add("beckhoff-" + stage, f"Confirm the external 05h image and mode/sample/CS bits. "
                      f"Capture {stage}. For the isolated malformed frame confirm error count 0 at 030D "
                      "before it, then read 030D/030E once after retirement. "
                      "For the external no-wait control clock 83 26 24, hold CS active with SCK idle "
                      "for at least 240 ns, then clock 00 00 00 FF and compare BYTE_TEST. "
                      "Use no Microchip frame to discover the PDI.",
                      dict(stage=stage, mode=int(selection[0]), late=bool(int(selection[1])),
                           select_high=bool(int(selection[2]))), operation=op, equipment=("peer", "fault_injector"),
                      permissions=("scratch", "bus-fault"), restore=(("scratch", 18),))
    elif case == 83:
        stages = ("initial", "network-read", "network-write", "reload", "missing-answer", "error-answer",
                  "reset-mid-load", "retire-revalidate", "external-straps", "host-stopped")
        for index, stage in enumerate(stages):
            yield add("emulation-" + stage, f"Use selector {selection} with the declared image and peer. "
                      f"Capture {stage} from the first request to the last completed answer or fault. "
                      "For a network read, write, reload or answer fault, let the fresh boot load both "
                      "halves first. At 'peer ready', request word 16 or the two reload fragments. "
                      "Compare all answer bytes and the loaded image through the independent peer.",
                      dict(stage=stage, selector=int(selection)), operation=0 if stage == "host-stopped" else 19,
                      a=index,
                      equipment=("peer", "fault_injector"), permissions=("emulation", "reset"),
                      restore=(("loaded_words", 16),))
            if stage == "missing-answer":
                yield add("emulation-no-answer-retire-revalidate", "Verify bus retirement, reset independently "
                          "and serve the complete image on a fresh boot before the next request.",
                          dict(stage="retire-revalidate", selector=int(selection)), operation=19, a=7,
                          equipment=("peer", "fault_injector"), permissions=("emulation", "reset"),
                          restore=(("loaded_words", 16),))
    elif case == 84:
        for stage in ("walking-in", "walking-out", "update", "watchdog", "reset", "link-loss", "inactive"):
            yield add("digital-" + stage, f"Peer and isolated pin fixture only. Decode EEPROM words 0–7, "
                      "use DIGIO[1:0] as inputs and DIGIO[3:2] as outputs. "
                      f"Capture {stage} and OUTVALID. For output walking write 0, 4, 8, 0 to 0F00. "
                      "For input walking apply 0, 1, 2, 0 to the isolated inputs and compare peer reads. "
                      "Never enable the host driver. End with inactive outputs.",
                      dict(stage=stage), equipment=("peer", "pins", "pulse"), permissions=("pins", "reset"))
    else:
        ports = TOPOLOGIES[selection][1]
        for stage in ("boot", *(f"link-{i}" for i in range(ports)), "reset", "power-loss", "scan", "scan-boot"):
            scan = stage.startswith("scan")
            yield add("board-" + stage, f"Compare {selection} topology connector and package labels. "
                      f"Capture {stage}, the reference clock, direction and every companion link. "
                      "Identify each ECAT port by its routed PHY, including both MII clock inputs. "
                      "On fiber capture both signal-detect channels, FXLOSEN and FXSDEN with MI link "
                      "detection disabled. Use separately permitted JTAG only for scan and disconnect "
                      "before normal boot.",
                      dict(stage=stage, topology=selection, ports=ports), optional=scan,
                      equipment=("partner", "counter", "pins") + (("scan",) if scan else ()),
                      permissions=("link", "reset") + (("scan",) if scan else ()))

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
        fields[2][3] = 255
        if p["pdi"] >= 0x90:
            fields.insert(3, [0x152, 2, 0, 7])
    if not p["external"]:
        for field in fields:
            if field[0] == 0x502:
                field[2:4] = [32, 0xB820]
    return [[a, n, v & mask] for a, n, v, mask in fields]


def phy_bmcr(action):
    return {3: 0, 4: 0x100, 5: 0x2000, 6: 0x2100, 7: 0x4100,
            8: 0x6100, 9: 0x100, 10: 0x2100}.get(action, 0x1000)


def wake_stimulus(cause):
    mac = bytes.fromhex("020000000087")
    header = mac + bytes.fromhex("0200000000880842")
    if cause in ("magic", "near-match", "masked", "simultaneous"):
        payload = bytearray(b"\xff" * 6 + mac * 16)
        if cause == "near-match":
            payload[-1] ^= 1
        return (header + payload).hex()
    return (header + bytes(range(46))).hex() if cause == "filter" else ""


def vectors(p, t):
    """Independent expected bytes and bounded channels for the normalized import."""
    case, part, pdi, selection = definition(p)
    option, exp = p["option"], t["expected"]
    stage = exp.get("stage")
    if case == 75:
        action = exp["action"]
        fault = {"open": 1, "short": 2}.get(exp["cable"], 0)
        return dict(target_link=[1, 0, 1], companion_link=[1, 1, 1], companion_errors=[5, 5, 5],
                    control=[0x1000, phy_bmcr(action), 0x1000], mi_detection=[0, 0, 0],
                    test_us=2600, link_restore_us=30000,
                    tdr_raw=(fault << 9) | (10 if fault else 0), cable_cm=1000 if fault else 0,
                    decoded_cm=1000 if fault else 0, matched_raw=10 if action == 13 else 0,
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
        if exp.get("phy_defaults"):
            defaults = [[dev, index, value, mask] for dev in (3, 7, 30)
                        for index, value, mask in ((5, 0x0088, 0x00ff), (6, 0x4000, 0xe000))]
            defaults.append([30, 8, 0x8000, 0xc000])
            if part != 9252:
                defaults.extend([[3, 20, 0, 0x007e], [7, 60, 0, 2], [7, 61, 0, 0x007e], [3, 22, 0, 0xffff]])
            return dict(mmd_defaults=defaults, mmd=[item[:3] for item in defaults])
        state, cause, port = exp["state"], exp["cause"], exp["port"]
        wakes = cause not in ("near-match", "masked")
        bits = {"magic": 1 << 8, "filter": 1 << 8, "energy": 1 << 7,
                "link-up": 1 << 9, "link-down": 1 << 4, "simultaneous": 1 << 8}
        status = bits.get(cause, 0)
        return dict(packet_hex=wake_stimulus(cause), gate_us=1000,
                    currents_ua=[145000, 90000 if state else 143000, 145000],
                    clock_counts=[25000, 0 if state == 3 and part != 9252 else 25000, 25000],
                    state_codes=[0, state, 0], pin_edges=int(bool(status)),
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
        else:
            mosi, payload = "033064000000ff", "21436587"
        if case == 79 and selection == "setcfg" and stage == "transfer":
            cfg = bytes([1, 1, 0, 0, 1] + [0, 0, 1, 0, 0, 2, 0, 0, 1, 0, 0, 4] +
                        [0] * 17 + [3] + [0] * 5).hex()
        else:
            cfg = ""
        checks = dict(mosi=mosi, payload_hex=payload, peer_hex=payload, setcfg_hex=cfg,
                      internal_wait_ps=ceil(9 * 10**12 / p["hz"]) + 2 * p["limits"]["uncertainty_ps"] if ram else 0,
                      write_to_read_ns=2500 if ram else 0,
                      extra_clock_edges=0, fallback_frames=0)
        if case == 78:
            checks.update(startup=observed_startup(p), region=address,
                          user_ram=[[1, 0x10, 0xa5, 0x10]] if stage == "user-ram" else [],
                          sm0=[0x1000, 16, 0] if stage == "manager" else [],
                          peer_sm0=[0x1000, 16, 0] if stage == "manager" else [],
                          irq_causes=[1, 0] if stage == "interrupt" else [],
                          clock_pairs_ns=[[100000, 100000], [1100000, 1100000]] if stage == "clock" else [])
        if selection == "waitack" and (ram or stage == "stuck"):
            checks.update(active_low=True, drive="open-drain", pull_ohms=4700, wait_at_reset_mv=3300,
                          wait_asserted_mv=30, wait_released_mv=3300,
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
        return dict(command=command, lane_widths=[4 if selection == "sqi" else 1,
                    width if selection.endswith("-io") or selection == "sqi" else 1, width],
                    pin_order=list(range(width)), read_prefix_hex=prefix if payload else "",
                    payload_hex=payload, peer_hex=payload,
                    mode_path=(["spi", "unknown"] if ambiguous else ["reset", "spi"] if fallback
                               else ["spi", selection, "spi"]),
                    transitions_hex=(["38"] if ambiguous else [] if fallback else ["38", "ff"])
                    if selection == "sqi" else [],
                    fallback_frames=0, contention_ns=0, turnaround_ns=30, dummy_clocks=6 if selection == "sqi" else 8,
                    restored_scratch_hex="" if ambiguous else "10203040",
                    startup=observed_startup(p) if fallback else [])
    if case == 81:
        width = exp["width"]
        addr = 0x3064 if pdi >= 0x90 else 0x64
        unit = width // 8
        values = [0x21, 0x43, 0x65, 0x87] if width == 8 else [0x4321, 0x8765]
        no_cycles = stage == "first-write"
        cut = stage == "cut-dword"
        addresses = [] if no_cycles else [addr + i * unit for i in range(1 if cut else len(values))]
        return dict(addresses=addresses, data_words=[] if no_cycles else values[:len(addresses)],
                    handshake=[] if no_cycles or selection == "fixed" else [1, 0],
                    first_is_read=not no_cycles, contention_ns=0, strobe_ns=720 if addresses else 0,
                    setup_ns=30 if addresses else 0, recovery_ns=40 if addresses else 0,
                    release_ns=5 if addresses else 0, be_levels=[2, 1] if stage == "byte-enables" and width == 16 else [],
                    user_ram=([[0, 0x20, 0xa5, 0x20], [1, 0x10, 0xa5, 0x10]] if stage == "byte-enables"
                              else [[1, 0x10, 0xa5, 0x10]] if stage in ("register", "posted-read") else []),
                    scratch_hex=pattern(0x1100, 16).hex() if stage == "ram" else "",
                    posted_gap_ns=650 if stage == "posted-read" else 0, pdi=pdi,
                    loaded=observed_startup(p) if stage in ("startup", "retire-revalidate") else [])
    if case == 82:
        wrong = stage == "wrong-interface"
        missing = stage == "missing-final-ff"
        no_wait = stage == "no-wait-byte"
        mosi = "832624000000ff" if no_wait else "83262cff000000" + ("" if missing else "ff")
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
        answer = p["image"][:32] if good_load else (p["image"][64:68] if stage == "network-read"
                                                  else "a55a" if stage == "network-write" else "")
        requests = {"initial": [4, 4], "reload": [4, 4], "retire-revalidate": [4, 4],
                    "network-read": [1], "network-write": [2], "reset-mid-load": [4, 4],
                    "error-answer": [1], "missing-answer": [1], "host-stopped": [1]}.get(stage, [])
        runtime = stage in ("network-read", "network-write", "reload", "missing-answer", "error-answer")
        return dict(bootstrap_commands=[4, 4] if runtime else [],
                    bootstrap_image_hex=p["image"][:32] if runtime else "",
                    commands=requests, word_addresses=([0, 4] if len(requests) == 2 else [16] if requests else []),
                    payload_hex=answer, peer_hex=answer, error=0x0800 if stage == "error-answer" else 0,
                    payload_end_us=100 if good_load else 0, next_access_us=110 if good_load else 0,
                    loaded=observed_startup(p) if good_load else [],
                    host_edges_after_stop=0, bootstrap_pdi=pdi, loaded_pdi=pdi)
    if case == 84:
        inputs = [i for i in range(4) if not int.from_bytes(bytes.fromhex(p["image"])[6:8], "little") & 1 << (i // 2)]
        outputs = [i for i in range(4) if i not in inputs]
        walk = ([0, *(1 << i for i in (inputs if stage == "walking-in" else outputs)), 0]
                if stage in ("walking-in", "walking-out") else [])
        return dict(config_hex=p["image"][:32], device_emulation=True,
                    peer_address=0x0F00 if stage == "walking-out" else
                    0x1000 if stage == "walking-in" else 0, peer_patterns=walk, pad_patterns=walk,
                    input_mask=sum(1 << i for i in inputs), output_mask=sum(1 << i for i in outputs),
                    input_event="frame", output_event="frame-end", outvalid_active_high=True,
                    update_us=15 if stage == "update" else 0, input_sample_us=10 if stage == "walking-in" else 0,
                    watchdog_us=100000 if stage == "watchdog" else 0,
                    outvalid_edges=int(stage in ("update", "watchdog")), output_final=0, host_edges=0,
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
    return stage in ("interrupt-transfer", "stuck", "ambiguous", "cut-dword", "reset-mid-load", "missing-answer")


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


def option_sample(p, t):
    values = vectors(p, t)
    terminal = expected_terminal(t)
    case = t["case"]
    active_ps = max(2000000, len(values.get("mosi", "")) * 4 * 10**12 // max(1, p["hz"]))
    if case in (78, 79):
        # Include CS setup and hold plus slack for the two timestamp errors.
        active_ps += 2_100_000 if p["adapter"] == "s3-spi2" else 100_000
        if t["expected"]["stage"] == "stuck":
            active_ps += 1_000_000  # GPIO guard after the dummy byte.
    if case == 79 and t["args"][0] == 8 and t["expected"]["option"] in ("pause", "waitack"):
        # Model two ticks per DWORD and the GPIO guard when the pulse was missed.
        stop_ns = 3000 if t["expected"]["option"] == "waitack" else 2000
        values["internal_wait_ps"] += stop_ns * 1000
        active_ps += ram_bytes(t) // 4 * stop_ns * 1000
    data = dict(t["expected"], terminal=terminal, elapsed_us=200000, fault_us=1000 if terminal == "interrupted" else 0,
                retired_us=1100 if terminal == "interrupted" else 0,
                last_edge_us=1050 if terminal == "interrupted" else 0, retries=0, release_failures=0,
                unexpected_effects=0, effect_state="possible" if terminal == "interrupted" else
                "complete" if t["name"] in ("eeprom-write-once", "eeprom-reload-once") else "none",
                active_ps=active_ps, setup_ns=20, hold_ns=20, current_peak_ua=150000,
                pad_contention_ps=0, outputs_inhibited=True)
    data.update(values)
    if needs_fresh_boot(t):
        data.update(previous_boot=10000 + t["request"] - 1, reset_us=1200, validated_us=32000)
    if case == 75 and t["expected"].get("refusal"):
        data.update(control=[0x1000]*3, target_link=[1]*3,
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
    "fx_strap_mv",
}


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
        require(sample == idle == 0, "no readback interval on this frame")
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
    if selection in ("pause", "waitack"):
        # Two observed microsecond ticks guarantee at least one full tick.
        # The WAIT_ACK adapter also waits one microsecond before sampling GPIO.
        require(sample - ns >= 9 * shortest + 1000, "missing first clock stop")
        minimum += (ram_bytes(t) // 4 - 1) * 1000
        if selection == "waitack":
            latest_ack = data["wait_ack_ns"] + ns
            require(latest_ack < sample, "read sampled before ACK")
            # Port::transfer guards the GPIO after the eight dummy clocks.
            # If WAIT already ended, exchangeSegments must also wait two ticks.
            if data["wait_ack_ns"] - ns < 8 * shortest + 1000:
                require(sample - ns >= 9 * shortest + 2000, "missing timed guard after missed WAIT")
    else:
        longest = 10**9 / (p["hz"] * (1 - tolerance))
        require(sample - ns >= 9 * shortest and sample + ns <= 9 * longest,
                "first sample inconsistent with continuous SCK")
    require(active - ns >= minimum, "missing direct frame or held-CS time")


def compare_option(p, t, data):
    sample = option_sample(p, t)
    shape(data, sample)
    require(all(data[k] == v for k, v in sample.items() if k not in MEASUREMENTS),
            "optional vector, operation effect, cleanup or refusal mismatch")
    case, _, pdi, selection = definition(p)
    limits = p["option"]["limits"]
    ns = 2 * p["limits"]["uncertainty_ps"] / 1000
    require(0 < data["elapsed_us"] <= p["limits"]["wait_ms"] * 1000 and
            0 < data["current_peak_ua"] <= limits["current_max_ua"], "operation duration or current limit")
    if (t["action"] != "External" or case == 78) and expected_terminal(t) != "refused":
        require(data["setup_ns"] - ns >= limits["input_setup_ns"] and
                data["hold_ns"] - ns >= limits["input_hold_ns"] and
                0 < data["active_ps"] <= data["elapsed_us"] * 1000000, "pin timing or missing activity")
    if expects_stop(t):
        require(0 < data["fault_us"] <= data["last_edge_us"] <= data["retired_us"] < data["elapsed_us"]
                and data["retired_us"] - data["fault_us"] <= p["limits"]["recovery_us"],
                "unconfirmed retirement")
    else:
        require(not any(data[k] for k in ("fault_us", "last_edge_us", "retired_us")), "unexpected interruption")
    stage = t["expected"].get("stage")
    if "user_ram" in data:
        require([row[0] for row in data["user_ram"] if len(row) == 4] ==
                [row[0] for row in sample["user_ram"]] and
                len(data["user_ram"]) == len(sample["user_ram"]) and
                all(0 <= before == after <= 255 and value == 0xa5
                    for _, before, value, after in data["user_ram"]), "User RAM readback or restoration")
    if case == 75 and data["cable"] in ("open", "short"):
        require(0 < data["cable_cm"] <= 15000 and 0 <= data["decoded_cm"] <= 15000 and
                abs(data["decoded_cm"] - data["cable_cm"]) <= limits["cable_error_cm"], "TDR cable comparison")
    if case == 75:
        require(0 < data["test_us"] <= data["link_restore_us"] <= data["elapsed_us"] and
                data["link_restore_us"] <= limits["link_max_us"], "PHY test or link restoration time")
        counters = data["companion_errors"]
        require(len(counters) == 3 and 0 <= counters[0] <= 0xff and counters == [counters[0]] * 3 and
                0 <= data["matched_raw"] <= (15 if data["action"] == 13 else 0) and
                0 <= data["tdr_raw"] <= 0xffff and (data["tdr_raw"] & 0x600) == (sample["tdr_raw"] & 0x600) and
                (sample["tdr_raw"] != 0 or data["tdr_raw"] == 0), "PHY raw diagnostics or companion errors")
    if case == 76 and stage in ("reload-once", "cold-restore"):
        require(0 < data["validation_begins_us"] < data["elapsed_us"], "missing fresh validation")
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
            pin_min, pin_max = p["limits"]["high_min_mv"], p["limits"]["low_max_mv"]
            require(1000 <= data["pull_ohms"] <= 10000 and
                    pin_min <= data["wait_at_reset_mv"] <= p["rail_mv"] and
                    0 <= data["wait_asserted_mv"] <= pin_max and
                    pin_min <= data["wait_released_mv"] <= p["rail_mv"] and
                    0 <= data["wait_assert_ns"] <= 15 - ns and
                    (data["wait_ack_ns"] == -1 if stage == "stuck" else
                     data["wait_assert_ns"] + ns < data["wait_ack_ns"] <= limits["wait_max_ns"] - ns),
                    "unmeasured or invalid WAIT_ACK")
    if case == 80:
        require(data["turnaround_ns"] - ns >= limits["input_setup_ns"], "lane turnaround")
    if case == 81 and data["addresses"]:
        need = (320 if data["width"] == 16 else 240) if pdi >= 0x90 and selection == "fixed" else 32
        require(data["strobe_ns"] - ns >= need and data["setup_ns"] - ns >= 10 and
                data["recovery_ns"] - ns >= 13 and 0 <= data["release_ns"] <= limits["release_max_ns"] - ns
                and (stage != "posted-read" or data["posted_gap_ns"] - ns >=
                     (580 if data["width"] == 16 else 440)), "HBI strobes or turnaround")
    if case == 82 and stage != "wrong-interface":
        require(data["ready_to_sample_ns"] - ns >= limits["input_setup_ns"] and
                data["interaccess_ns"] - ns >= limits["interaccess_ns"] and
                (data["address_to_data_ns"] - ns >= 240 if stage == "no-wait-byte"
                 else data["address_to_data_ns"] == 0), "Beckhoff data or CS margin")
    if case == 83 and data["loaded"]:
        require(0 < data["payload_end_us"] < data["next_access_us"] <= data["elapsed_us"]
                and data["next_access_us"] - data["payload_end_us"] >= (3 if pdi != 128 else 5),
                "emulation transition timing")
    if case == 84:
        for key in ("update_us", "input_sample_us", "watchdog_us"):
            require(0 < data[key] <= limits["wake_max_us"] if sample[key] else data[key] == 0,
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
    return dict(duration_us=data["elapsed_us"], current_peak_ua=data["current_peak_ua"], terminal=data["terminal"])
