"""Compatibility trials. All offsets are bytes except EEPROM word numbers."""
from copy import deepcopy
from hashlib import sha256
import json
from statistics import mean


def encode(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"), allow_nan=False)


def digest(value):
    return sha256(encode(value).encode()).hexdigest()


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def trial(case, name, action, step, expected, *, args=(), equipment=(), permissions=(),
          optional=False, blocked=None):
    item = dict(case=case, name=name, action=action, args=list(args), expected=expected,
                equipment=["scope", *equipment], permissions=["observe", *permissions],
                optional=optional, instructions=[
                    "Re-admit the isolated setup with CS idle. Save initial state and arm independent capture.",
                    step,
                    "Log one request and result within wait_ms. Stop on uncertainty. Isolate and verify "
                    "retirement before restoring the saved state. Record an independent post-restore readback."
                ])
    if blocked:
        item["blocked"] = blocked
    return item


def probe_vector(p):
    first = p["part"] == 9252
    fast = p["hz"] == 40000000
    prefix = "0b00" if fast else "0300"
    tail = ("00" if first else "0400") + "00000000" if fast else ("00000000" if first else "000000ff")
    return [prefix + addr + tail for addr in ("64", "74", "50")]


def wire_us(p, n):
    """Round up the minimum wire time for n bytes at the configured clock."""
    return (n * 8000000 + p["hz"] - 1) // p["hz"]


def check_discovery(p, host):
    """Only BYTE_TEST and not-ready HW_CFG may have one initial miss each."""
    i = 0
    for address, expected in ((100, 0x87654321), (116, None),
                              (80, int(str(p["part"]), 16) << 16 | p["design"])):
        for attempt in range(2):
            require(i < len(host), "missing discovery sample")
            offset, raw = host[i]
            i += 1
            require(offset == address and 0 <= raw <= 0xffffffff, "host sample")
            if expected is None:
                require(raw != 0xffffffff, "floating HW_CFG")
                if raw & (1 << 27):
                    break
            elif raw == expected:
                break
            require(not attempt and address != 80, "discovery mismatch")
    require(len(host) == i, "extra discovery sample")


def startup_vector(p):
    first = p["part"] == 9252
    image = bytes.fromhex(p["image"])
    # External word 0 maps low/high to 0140/0141, word 1 low to 0150.
    fields = [[0x140, 1, image[0], 255], [0x141, 1, image[1], 0x73]]
    if not first:
        fields.append([0x150, 1, image[2], 7])
    fields.extend([[0x110, 2, 1, 1], [0x502, 2, eeprom_width(p), 0x98E0],
                   [0, 1, 192, 255], [1, 1, 2 if first else 3, 255], [2, 2, p["build_word"], 65535],
                   [4, 1, 3 if first else 8, 255], [5, 1, 4 if first else 8, 255],
                   [6, 1, 4 if first else 8, 255], [0xE00, 2, p["silicon"], 65535],
                   [0xE04, 2, p["straps"], 65535]])
    return fields


def eeprom_width(p):
    return (128 if p["address_bytes"] == 2 else 0) | (0 if p["part"] == 9252 else 64)


def pattern(address, size):
    return bytes((address + 17 * i + 31 * (address >> 12)) % 256 for i in range(size))


def memory_trials(p):
    yield trial(68, "reference", "External",
                "Disable managers. Reserve 1000–1FFF and 0FFC–0FFF. Verify master scratch access "
                "against the independent analyzer at 1000 with A5, then 5A. Restore both locations.",
                dict(master=[165, 90], analyzer=[165, 90], managers=0),
                equipment=["peer"], permissions=["scratch"])
    yield trial(68, "user-ram", "UserRam", "Master seed 0FFC with 01234567. Observe the complemented "
                "DWORD and verify restore via the master.", dict(address=4092, initial_hex="01234567",
                changed_hex="fedcba98", restored_hex="01234567"), equipment=["peer"], permissions=["scratch"])
    for upper in (False, True):
        start = 0x2000 if upper else 0x1000
        label = "upper" if upper else "lower"
        options = dict(equipment=["peer"], permissions=["scratch"] + (["upper"] if upper else []),
                       optional=upper, blocked="unsupported" if upper and p["part"] == 9252 else None)
        if upper:
            yield trial(68, "upper-alias", "Alias",
                        "Reserve both banks. Master save 1000, 1FFF and 2000. Verify 1FFF=11, 2000=22 "
                        "and unchanged 1000=33 after seeding 1000=33. Restore all three independently.",
                        dict(addresses=[4096, 8191, 8192], master=[51, 17, 34]), **options)
        for size in (1, 2, 3, 4, 63, 64, 65, 256, 257):
            for address in [start + i for i in range(4)] + [start + 4096 - size]:
                for write in (False, True):
                    direction = "write" if write else "read"
                    yield trial(68, f"{label}-{direction}-{address:04x}-{size}", "Fifo",
                                "Master save region and in-bank neighbors, seed guards A5. "
                                "For read seed the expected bytes. For write read them back by master. "
                                "Capture every FIFO burst and its immediately preceding command credit. "
                                "Restore via master after idle.", dict(address=address, length=size,
                                data_hex=pattern(address, size).hex(), direction=direction),
                                args=(address, size, int(write)), **options)
        yield trial(68, label + "-range", "Range",
                    "Attempt a two-byte read crossing the selected end. Check zero bus edges after startup.",
                    dict(rejected=True, edges=0), args=(start + 4095,), **options)
    yield trial(68, "lane-control", "Fifo", "Master corrupt byte 2 of the 64-byte pattern at 1100 by XOR 01. "
                "Require a discrepancy at exactly that byte. Restore through master.",
                dict(address=4352, length=64, data_hex=pattern(4352, 64).hex(), direction="read"),
                args=(4352, 64, 0), equipment=["peer"], permissions=["scratch"])
    yield trial(68, "interrupt-fifo", "Cut",
                "Inject loss after the first write burst at 1100. Isolate, prove retirement, recover the "
                "engine under the recovery table, compare by master and revalidate before a new operation.",
                dict(writes=1, replay=0, interrupted=True, idle=True,
                     open=["fifoEngineActive", "writePossiblyCommitted"],
                     recovered=["isolate", "retire", "release", "reset"]),
                args=(4352, 257, 1), equipment=["peer", "fault_injector"], permissions=["scratch", "reset"])


def manager_trials(p):
    peer = dict(equipment=["peer"], permissions=["handoff"])
    alias = int.from_bytes(bytes.fromhex(p["image"])[8:10], "little")
    yield trial(69, "al", "Al", "Master write AL Control 2. Consume once and publish status 2/code 0. "
                "Master read back AL and station alias.", dict(control=2, status=2, code=0,
                alias=alias, peer_status=2, peer_code=0, peer_alias=alias, consumes=1), **peer)
    for mode, mailbox in (("buffer", False), ("mailbox", True)):
        for write in (False, True):
            for partial in ([False, True] if mailbox else [False]):
                name = mode + ("-out" if write else "-in") + ("-partial" if partial else "")
                spans = [[0, 6], [6, 9], [15, 1]] if partial else [[0, 16]]
                mapping = [0, 0x1000, 16, int(mailbox), int(write)]
                yield trial(69, name, "Manager", "Install only SM0 at 1000, FMMU0 logical 2000, "
                            "16 bytes, direction relative to PDI. Seed inbound data, observe each span "
                            "and peer ownership before, during and after release. Disable map after capture.",
                            dict(manager=mapping, peer_manager=mapping, fmmu=[8192, 4096, 16],
                                 peer_fmmu=[8192, 4096, 16], spans=spans, opens=1, releases=1,
                                 byte_offsets=[0, 14, 15], owned=[False, True, True, False],
                                 full=[int(not write), int(write)] if mailbox else [],
                                 producer=pattern(4096, 16).hex(), receiver=pattern(4096, 16).hex()),
                            args=(int(mailbox), int(write), int(partial)), **peer)
    yield trial(69, "repeat", "Repeat", "Master assert repeat request on SM0 after owning mailbox. "
                "Observe PDI acknowledge high once, then return both low.", dict(request=[0, 1, 0],
                acknowledge=[0, 1, 0], payload_reads=0), **peer)
    yield trial(69, "overrun", "Manager", "Master post buffered images 1, 2, 3 before PDI reads one. "
                "Capture SM0 status at selection and compare the released index to the latest publication.",
                dict(published=[1, 2, 3], received=3,
                images_hex=["11"*16, "22"*16, pattern(4096,16).hex()],
                opens=1, releases=1, bytes_hex=pattern(4096, 16).hex()), args=(0, 0, 1), **peer)
    yield trial(69, "remap", "Remap", "Install buffered inbound SM0 at 1000 and FMMU0 at logical 2000, "
                "length 16. After the map line move SM0 to 1100 within 500 ms. Revoke the old token and "
                "attempt continuation. Count only accesses after revocation.", dict(old_address=4096,
                new_address=4352, old_token_valid=False, payload_edges=0), **peer)
    yield trial(69, "launch-only", "Launch", "Master fill SM0 at 1000 with four bytes. Verify FIFO idle. "
                "With controller closed stage length and launch once. Observe peer release without any "
                "pop. Independently reset and drain ownership after the startup trace.",
                dict(frames=["02030800100400", "02030c00000080"], pops=0, startup=True),
                equipment=["peer"], permissions=["handoff", "bench", "reset"])


def interrupt_trials():
    for name in ("host", "al-source", "combined", "masked", "already-high", "lost-edge", "repeated"):
        yield trial(70, name, "Monitor",
                    "Select timer at host bit 19 or master AL request via EtherCAT, or both. "
                    "Arm IRQ interval 30 us. For masked gate the timer interrupt. Assert before registration "
                    "for already-high, suppress only the notification for lost-edge, repeat during service "
                    "for repeated. Post AL Control 2 once, coincident with timer expiry for combined, "
                    "40–80 us after timer clear for repeated. PDI consumes it once. Record assertion to final recheck.",
                    dict(host=name != "al-source", al=name in ("al-source", "combined", "repeated"),
                         masked=name == "masked", edges=2 if name == "repeated" else
                         0 if name in ("masked", "already-high", "lost-edge") else 1,
                         deassertion_us=30, consuming_rereads=0, residual=0),
                    args=(0 if name == "masked" else 1 if name == "al-source" else
                          0x80001 if name in ("combined", "repeated") else 0x80000,
                          int(name != "al-source"), {"already-high": 1, "lost-edge": 2, "repeated": 3}.get(name, 0)),
                    equipment=["peer", "pulse"], permissions=["irq", "handoff"]
                    if name in ("al-source", "combined", "repeated") else ["irq"])
    for pdi in (True, False):
        yield trial(70, "pdi-expiry" if pdi else "process-expiry", "Refresh",
                    "Master set divider 2498, counts 1000 and SM control bit 6. Use the final DL Status "
                    "read for PDI expiry or the final peer process write for process expiry. Stop the selected "
                    "refresh at t=0. Keep the other source at 0, 10, ... 110 ms. Peer alone samples "
                    "expiry and counter. Disable monitor and diagnostic traffic.",
                    dict(divider=2498, count=1000, expired="pdi" if pdi else "process",
                         counter_delta=1, other_delta=0, diagnostic_reads=0),
                    args=(int(pdi),), equipment=["peer"], permissions=["irq"])
    yield trial(70, "irq-crystal", "IrqClock", "Disconnect the input. Verify isolation before selecting "
                "the crystal. Count cycles for a 1000 us gate. Restore saved IRQ_CFG.",
                dict(disconnected=True, restored=True), equipment=["isolated_irq", "counter"],
                permissions=["irq_clock"])


def clock_trials(p):
    image = bytes.fromhex(p["image"])
    scope = dict(equipment=["peer", "pulse"], permissions=["clock"])
    yield trial(71, "rollover", "Rollover", "Peer align system and local receive timestamps just before "
                "a low DWORD wrap. Capture two coherent system and local pairs with a calibrated reference.",
                dict(reference_locked=True), **scope)
    for negative in (False, True):
        yield trial(71, "difference-" + ("behind" if negative else "ahead"), "Difference",
                    "Record the filter depth. Hold the signed 100 ns difference until consecutive peer "
                    "readings of 092C are steady before the request. Record the raw mean and check its sign.",
                    dict(peer_ns=-100 if negative else 100), **scope)
    for channel in (0, 1):
        output = bool(image[3] & (4 << (4 * channel)))
        timed = any(image[4:6])
        for kind in ("pulse", "missing", "reference-loss", "ack", "rise", "fall", "pending"):
            latch = kind in ("rise", "fall", "pending")
            ack = kind == "ack"
            yield trial(71, f"ch{channel}-{kind}", "Latch" if latch else "Pulse",
                        "Use only the image-selected route. Peer set 1 ms cycle. For LATCH inject the named "
                        "edge or a second rising edge 100 ns later while pending. For SYNC suppress index 2 "
                        "only for missing, remove the reference for reference-loss. Capture the reference, "
                        "physical pad and acknowledgement with calibrated cable and probe delays. "
                        "For ack hold one assertion until one status read. Do not send a second pulse.",
                        dict(channel=channel, route="latch" if latch else "sync",
                             locked=kind != "reference-loss", acknowledgements=int(ack)),
                        args=(channel, int(kind == "fall"), int(ack)),
                        blocked="pin-route" if latch == output else
                        "pulse-mode" if not latch and ack == timed else None, optional=True, **scope)
    write = dict(equipment=["peer"], permissions=["clock_write"])
    for index, (address, value) in enumerate(((0x910, 100), (0x920, 1000), (0x928, 20),
                                             (0x930, 128), (0x934, 4), (0x935, 3),
                                             (0x9A0, 1000000), (0x9A4, 500000), (0x981, 1))):
        expected = dict(address=address, written=value)
        if index == 0:
            expected.update(latch0_ns=200, comparison_magnitude_ns=100)
        else:
            expected.update(peer_value=value)
        if index >= 6:
            expected.update(assignment=1)
        yield trial(71, f"clock-{address:04x}", "ClockWrite",
                    "Inhibit outputs and save settings. Grant 0980 bit 0 for cycle and activation only. "
                    "For 0910 capture rising LATCH0 at low word 200 ns and compare the difference "
                    "after writing 100, never interpret it as setting system time. For other settings "
                    "capture write and peer readback. Disable and restore through peer.",
                    expected,
                    args=(index, value), optional=True,
                    blocked="unsupported" if p["part"] == 9252 and index < 6 else
                    "pin-route" if index == 0 and image[3] & 4 else None,
                    equipment=["peer", "pulse"] if index == 0 else ["peer"], permissions=["clock_write"])
    for owner in (0, 1):
        yield trial(71, f"start-owner-{owner}", "Start",
                    "Peer set assignment as specified. Keep activation and extension clear. Compare inactive "
                    "0990/0994 with peer. Under PDI assignment record the guarded refusal.",
                    dict(assignment=owner, written=[] if owner else [1000, 1], refused=bool(owner)),
                    args=(owner,), optional=True, **write)
    for bit in (3, 4):
        yield trial(71, f"extension-{bit}", "Extension",
                    "Peer grant quiet access, preselect only this activation bit and arrange current high "
                    "word 7, stale high word 3, current low below 1000. Stage low 1000 and launch once "
                    "with controller closed. Peer read both halves after completion, disable and restore.",
                    dict(activation=1 << bit, frames=["020300e8030000", "02030490090480"],
                         low=1000, startup=True), args=(bit,), equipment=["peer"],
                    permissions=["clock_write", "bench"], optional=True)


def service_trials(p):
    for name in ("free-run", "gpt"):
        yield trial(72, name, "FreeRun" if name == "free-run" else "Timer",
                    "Gate FREE_RUN for 10 ms or start GPT stopped at preload 99. Mark both expiry "
                    "edges without reloading. Clear bit 19 once per expiry, stop and restore FFFF.",
                    dict(timer=name, acknowledges=0 if name == "free-run" else 2, reloads=0),
                    equipment=["counter"], permissions=["timer"] + (["irq"] if name == "gpt" else []))
    for name in ("led", "gpo", "forbidden-pin"):
        pads = p["service_pads"]
        image = bytes.fromhex(p["image"])
        unavailable = (name == "gpo" and (not pads["gpio0"] or p["chip_mode"] >= 2 or not image[6] & 1)
                       or name == "led" and (not pads["run"] or image[10] & 64))
        levels = [1, 0, 1] if name == "led" and not pads["run_active_high"] else [0, 1, 0]
        step = ("Use an isolated RUN LED or GPIO0. Start at automatic inactive LED and "
                "low GPO. Drive one benign load (RUN override 15), measure pad levels, restore.")
        if name == "forbidden-pin":
            # The driver checks MII ownership first, then the connection and output pair together.
            other = ("In this CHIP_MODE the MII owns the GPIO bank and refuses the request first."
                     if p["chip_mode"] >= 2 else
                     "This image leaves output pair 0 disabled, which also refuses the request."
                     if not image[6] & 1 else "")
            step = ("Request GPIO1 high with a well-formed mask and value through a port without a bus. "
                    "Expect a refusal and no change on any pad. " +
                    (other + " The connection check of GPIO1 stays unproven here." if other else
                     "Only the missing connection of GPIO1 can refuse it."))
        yield trial(72, name, "Pin", step,
                    dict(direction="out", levels=levels if name != "forbidden-pin" else [],
                         rejected=name == "forbidden-pin"), args=(("led", "gpo", "forbidden-pin").index(name),),
                    equipment=["pins"], permissions=["pins"],
                    blocked="pin-route" if unavailable else None)
    for connector in (0, 1):
        port = 2 if not connector and p["chip_mode"] == 3 else connector
        fixed = bool(p["straps"] & (0x1000 if connector else 0x100))
        yield trial(72, f"link-{connector}", "Link", "Identify the connector and its frozen logical port. Before the second "
                    "status sample unplug and replug only this connector. Compare partner negotiation, "
                    "latched low and error deltas. Restore original link and MI ownership.",
                    dict(port=port, phy=port, connector="AB"[connector], partner=p["partner"],
                         auto_negotiation=not fixed,
                         samples=[1, 0, 1], partner_link=[1, 0, 1], companion=[1, 1, 1],
                         negotiated_mbps=100, peer_mbps=100, full_duplex=True, peer_full_duplex=True,
                         error_delta=0, peer_errors=0), args=(connector,),
                    equipment=["partner"], permissions=["link"])
    yield trial(72, "wrong-port", "WrongPort", "Request an absent integrated PHY. Count post-startup edges.",
                dict(rejected=True, edges=0), equipment=["partner"], permissions=["link"])
    for index in (0, 2, 4):
        yield trial(72, f"eeprom-{index}", "Eeprom",
                    "Master hand EEPROM to PDI. Capture command, busy, data window and release. "
                    "Compare at twice the word number with external reader. Return assignment.",
                    dict(word=index, accepted=True, released=True, commands=[0x100], access=[0, 1, 0]), args=(index,),
                    equipment=["peer", "reader"], permissions=["eeprom"])
    yield trial(72, "owner-conflict", "Eeprom", "Keep EEPROM with master. Observe refusal before "
                "command launch. Confirm assignment unchanged.", dict(accepted=False, launches=0,
                owner="master", commands=[], claims=0), equipment=["peer"], permissions=["eeprom"])


def load_trials(p):
    limits = p["limits"]
    for size in (64, 256):
        for write in (False, True):
            yield trial(73, f"load-{'write' if write else 'read'}-{size}", "Load",
                        "Guard manager-free 1100 with A5 on both sides. Run the declared periodic workload. Inject CPU and bus "
                        "competition between sessions. Record scheduled, start, bus busy and finish "
                        "times in us. Compare master bytes and AL event before and after the snapshot.",
                        dict(length=size, write=write, guards_before="a5a5", guards_after="a5a5",
                             samples=limits["samples"], cpu_pct=limits["cpu_load_pct"],
                             bus_pct=limits["bus_load_pct"], snapshot_consumed=0,
                             event_before=1, event_after=1, bytes_hex=pattern(4352, size).hex()),
                        args=(size, int(write)), equipment=["peer", "load"], permissions=["scratch", "load"])
    for idx, cause in enumerate(("chip", "digital", "core", "phy-a", "phy-b", "host", "shared", "retirement")):
        stimulus = ("Capture consecutive PDI byte writes 52 45 53 to 0041. Mark reset at the final "
                    "CMD CS rise and first_recovery_cs_us at the next CS assertion." if not idx else
                    f"Capture RESET_CTL write { (1, 64, 2, 4)[idx-1]:08X}." if idx < 5 else
                    ("Reset only the MCU. Keep the ESC running.",
                     "Assert the shared MCU and ESC reset line.",
                     "Stop the owner without resetting either processor until retirement.")[idx-5])
        yield trial(73, f"fault-{cause}", "Reset" if idx < 5 else "Fault",
                    f"Keep outputs inhibited. {stimulus} For host, shared "
                    "or retirement stop at the first write burst. Use independent supervisor, prove SDK "
                    "retirement, restore idle and revalidate. Compare the recorded write IDs across boots.",
                    dict(cause=cause, old_writes=[1], replayed=[], flags_after=[],
                         reset_keys=[82,69,83] if not idx else [],
                         reset_ctl=[(1,64,2,4)[idx-1]] if 1 <= idx <= 4 else [],
                         mcu_reset_at_fault=idx in (5,6), shared_reset_at_fault=idx == 6,
                         owner_halted_at_fault=idx == 7,
                         flags_before=["transferNotRetired", "busNotReleased", "fifoEngineActive",
                                       "writePossiblyCommitted"]
                         if idx >= 5 else ["reset"],
                         recovery=["isolate", "retire", "release", "reset"] if idx >= 5
                         else ["reset", "startup"]), args=(idx,),
                     equipment=["fault_injector", "load", "peer"], permissions=["load", "reset", "scratch"])


def trials(p):
    yield trial(65, "admit", "External",
                "With outputs inhibited compare order, marking, assembly, straps, levels, probe loading "
                "and idle pins to approved setup. Measure rail, reset and oscillator. No SPI.",
                dict(part=p["part"], design=p["design"], silicon=p["silicon"], pins=p["pins"],
                     order=p["order"], board=p["board"], assembly=p["assembly"], package=p["package"],
                     marking=p["marking"], schematic=p["schematic"], errata=p["errata"],
                     directions=p["directions"], irq_drive=p["irq_drive"], recovery=p["recovery"],
                     adapter=p["adapter"], occupied=p["occupied"], service_pads=p["service_pads"],
                     address_bytes=p["address_bytes"], chip_mode=p["chip_mode"], pdi=p["pdi"],
                     idle_levels=p["idle_levels"], sync_active_high=p["sync_active_high"],
                     straps=p["straps"], debugger=p["debugger"], idle_cs=1, idle_sck=0,
                     edges=0, calibration=p["calibration"], safety=p["safety"]))
    for label in ("cold", "reset", "loaded", "no-edge"):
        denied = label == "no-edge"
        yield trial(66, "probe-" + label, "Reject" if denied else "Probe",
                    "Capture POR, reset exit, first CS, every SCK transition, MOSI, MISO valid and "
                    "sampling instant. Use cold power, reset exit, simultaneous task and interrupt load "
                    "or the deliberately over-ceiling request as named. Log per-frame timing in ps.",
                    dict(requested_hz=p["hz"], task_load=label == "loaded", irq_load=label == "loaded",
                         rejected=denied, writes=0, **({"edges": 0} if denied else {})),
                    args=(int(label == "loaded"),),
                    blocked="pin-route" if label == "loaded" and not p["service_pads"]["isolated_sync_input"] else None,
                    equipment=["load", "pulse"] if label == "loaded" else [],
                    permissions=["reset"] if label == "reset" else ["load"] if label == "loaded" else [])
    for stepped in (False, True):
        for condition in ("cold", "warm", "mismatch"):
            mismatch = condition == "mismatch"
            yield trial(67, ("stepped-" if stepped else "blocking-") + condition, "Startup",
                        "Read external EEPROM independently. Capture boot to READY and CSR trace. "
                        "Use warm or cold start as named. For mismatch invert the expected silicon "
                        "revision low bit only. Stop at first mismatch.",
                        dict(stepped=stepped, rejected=mismatch, image_accesses=0,
                             expected_silicon=p["silicon"] ^ int(mismatch)),
                        args=(int(stepped), int(mismatch)), equipment=["reader"])
    for group in (memory_trials(p), manager_trials(p), interrupt_trials(), clock_trials(p),
                  service_trials(p), load_trials(p)):
        for item in group:
            yield item
            if item["action"] in ("Cut", "Fault"):
                # The interrupted owner never accepts another request. A separate
                # admission on a new boot can do exactly a read-only startup.
                yield trial(item["case"], item["name"] + "-revalidate", "Startup",
                            "Only after independent retirement, release and recovery. Obtain a fresh boot "
                            "and perform the full stepped startup against the unchanged reader dump. "
                            "Log the interrupted boot and final validation on the same supervisor clock.",
                            dict(stepped=True, rejected=False, image_accesses=0,
                                 expected_silicon=p["silicon"]), args=(1,0),
                            equipment=[*item["equipment"][1:], "reader"], permissions=item["permissions"][1:])


def wire_sample(p):
    period = 10**12 // p["hz"]
    words = [0x87654321, 0x08000000, int(str(p["part"]), 16) << 16 | p["design"]]
    frames = []
    for i, vector in enumerate(probe_vector(p)):
        origin = i * 10000000 + 1000000
        count = len(vector) * 4
        edges = [origin + n * period // 2 for n in range(2 * count)]
        samples = edges[-64::2]
        frames.append(dict(mosi=vector, miso=words[i].to_bytes(4, "little").hex(),
                           cs_low_ps=origin - 500000, cs_high_ps=edges[-1] + 500000,
                           edges_ps=edges, valid_ps=[s - 4000 for s in samples], sample_ps=samples,
                           input_setup_ps=5000, input_hold_ps=6000))
    return dict(frames=frames, edges=sum(len(f["edges_ps"]) for f in frames),
                power_ps=-26000000000, reset_exit_ps=0)


def wire_compare(p, data):
    limits = p["limits"]
    error = limits["uncertainty_ps"] * 2
    require(data["power_ps"] + 25000 * 10**6 + error <= data["reset_exit_ps"]
            < data["frames"][0]["cs_low_ps"], "power order")
    frames = data["frames"]
    require(3 <= len(frames) <= 5 and data["edges"] == sum(len(f["edges_ps"]) for f in frames),
            "probe count")
    vectors = dict(zip(probe_vector(p), (100, 116, 80)))
    host = []
    previous = None
    periods, high, margins, setup, hold, idle = [], [], [], [], [], []
    for frame in frames:
        edges = frame["edges_ps"]
        require(frame["mosi"] in vectors and len(edges) == len(frame["mosi"]) * 8, "wrong wire vector")
        setup.append(edges[0] - frame["cs_low_ps"])
        hold.append(frame["cs_high_ps"] - edges[-1])
        require(setup[-1] >= limits["cs_setup_ps"] + error and hold[-1] >= limits["cs_hold_ps"] + error
                and frame["input_setup_ps"] >= 3000 + error and frame["input_hold_ps"] >= 4000 + error,
                "CS or MOSI setup/hold")
        if previous is not None:
            idle.append(frame["cs_low_ps"] - previous)
            require(idle[-1] >= limits["cs_idle_ps"] + error, "CS inactive")
        previous = frame["cs_high_ps"]
        widths = [b - a for a, b in zip(edges, edges[1:])]
        require(min(widths) >= 5500 + error and len(frame["miso"]) == 8
                and bytes.fromhex(frame["miso"]).hex() == frame["miso"]
                and frame["sample_ps"] == edges[-64::2] and len(frame["valid_ps"]) == 32, "clock or sample")
        host.append((vectors[frame["mosi"]], int.from_bytes(bytes.fromhex(frame["miso"]), "little")))
        periods.extend(b - a for a, b in zip(edges[::2], edges[2::2]))
        high.extend(widths[::2])
        for sample, valid, launch in zip(frame["sample_ps"], frame["valid_ps"], edges[-65:-1:2]):
            require(valid >= launch, "wrong sample window")
            margins.append(sample - valid - error)
    hz = 10**12 / mean(periods)
    require(min(margins) >= limits["margin_ps"] and
            abs(hz - p["hz"]) * 10**6 <= limits["clock_error_ppm"] * p["hz"]
            and 10**12 / (min(periods) - error) <= min(p["ceiling_hz"],
                30000000 if p["hz"] == 20000000 else 80000000), "wire margin")
    check_discovery(p, host)
    latency = (previous - frames[0]["cs_low_ps"]) / 10**6
    require(latency + error / 10**6 <= limits["call_us"], "probe latency")
    return dict(measured_hz=round(hz), sessions=len(host), duty_pct=100 * mean(high) / mean(periods),
                cs_setup_ps=min(setup), cs_hold_ps=min(hold), cs_idle_ps=min(idle),
                dummy_bytes=len(bytes.fromhex(frames[0]["mosi"])) - (7 if p["part"] == 9252 else 8)
                if frames[0]["mosi"].startswith("0b") else 0, margin_ps=min(margins), latency_us=latency,
                duration_us=latency)


def guards(address, length):
    return "a5" * (int(address % 4096 != 0) + int((address + length) % 4096 != 0))


def fifo_sample(p, t):
    expected = t["expected"]
    address = expected["address"]
    data = bytearray.fromhex(expected["data_hex"])
    if t["name"] == "lane-control":
        data[2] ^= 1
    padded = bytes(address % 4) + data
    padded += bytes(-len(padded) % 4)
    words = [int.from_bytes(padded[i:i + 4], "little") for i in range(0, len(padded), 4)]
    writing = expected["direction"] == "write"
    capacity = 14 if not writing and p["part"] != 9252 and p["hz"] == 40000000 else 15
    bursts = []
    for i in range(0, len(words), capacity):
        credit = 16 if writing else min(16, len(words) - i)
        bursts.append(dict(credit_word=0x80000001 | credit << 8, words=words[i:i + capacity]))
    guard = guards(address, len(data))
    idle = 0x1001 if writing else 0
    return dict(bursts=bursts,
                peer_hex=data.hex(), host_hex=data.hex(), before_hex=guard, after_hex=guard,
                address_length=address | len(data) << 16, launch=0x80000000,
                initial_command=idle, final_command=idle, start_us=10, finish_us=310)


def fifo_compare(p, t, data):
    e = t["expected"]
    address, length = e["address"], e["length"]
    writing = e["direction"] == "write"
    header = fifo_header(p, writing)
    needed = (length + address % 4 + 3) // 4
    words, progress = [], 0
    for burst in data["bursts"]:
        status = burst["credit_word"]
        credit = (status >> 8) & 31
        moved = len(words) + credit - (16 if writing else 0)
        require(0 <= status <= 0xFFFFFFFF and status & 0xC0000001 == 0x80000001
                and 0 < credit <= 16 and progress <= moved <= needed
                and len(burst["words"]) == min((64 - header) // 4, credit, needed - len(words))
                and burst["words"] and all(0 <= w <= 0xffffffff for w in burst["words"]),
                "invalid credit")
        progress = moved
        words.extend(burst["words"])
    require(len(words) == needed
            and data["address_length"] == address | length << 16 and data["launch"] == 0x80000000
            and all(0 <= word < 0x40000000 and word & 0x1f01 == (0x1001 if writing else 0)
                    for word in (data["initial_command"], data["final_command"])),
            "FIFO plan or final state")
    packed = b"".join(word.to_bytes(4, "little") for word in words)
    actual = packed[address % 4:address % 4 + length]
    require(actual.hex() == data["host_hex"] == data["peer_hex"]
            and data["before_hex"] == data["after_hex"] == guards(address,length), "reference or guards")
    if e["direction"] == "write":
        require(not any(packed[:address % 4] + packed[address % 4 + length:]), "write filler")
    diff = [i for i, (a, b) in enumerate(zip(actual, bytes.fromhex(e["data_hex"]))) if a != b]
    require(diff == ([2] if t["name"] == "lane-control" else []), "RAM mismatch")
    if diff:
        require(actual[2] == bytes.fromhex(e["data_hex"])[2] ^ 1, "wrong injected bit")
    latency = data["finish_us"] - data["start_us"]
    reads = len(data["bursts"]) + 2  # idle, one grant per burst, completion
    minimum = reads * (len(probe_vector(p)[0]) // 2) + 14 + needed * 4 + len(data["bursts"]) * header
    require(0 < latency <= 32000 and latency * p["hz"] >= minimum * 8000000, "transfer duration")
    return dict(latency_us=latency, duration_us=latency, refills=len(data["bursts"]), mismatches=len(diff))


def synthetic(p, t):
    """Populate the import format with deterministic, explicitly artificial observations."""
    limits = p["limits"]
    data = deepcopy(t["expected"])
    action = t["action"]
    name = t["name"]
    if t["case"] == 65:
        data.update(rail_mv=p["rail_mv"], analog_mv=3300, core_mv=1200, magnetics_mv=p["magnetics_mv"],
                    reset_us=1000, clock_start_us=500,
                    rails_to_release_us=26000, strap_setup_ns=300, strap_hold_ns=50,
                    levels_mv={k: p["rail_mv"] if level else 20 for k, level in p["idle_levels"].items()},
                    uncertainty_mv=2, loading_pf=8)
    elif action == "Probe":
        data.update(wire_sample(p))
        if name == "probe-loaded":
            data.update(load_edges=5)
    elif action == "Startup":
        fields = startup_vector(p)
        if data["rejected"]:
            fields = fields[:-1]
        data.update(reader_hex=p["image"], fields=[f[:3] for f in fields],
                    host=[[100, 0x87654321], [116, 0x08000000], [80, int(str(p["part"]),16) << 16 | p["design"]]],
                    writes=[bytes([2, 3, 4, a & 255, a >> 8, w, 192]).hex() for a, w, _, _ in fields],
                    call_us=[10] * (3 + 2 * len(fields)) if data["stepped"] else [500],
                    reset_us=0, ready_us=1000)
        if name.endswith("-revalidate"):
            data.update(interrupted_boot=10000 + t["request"] - 1, validated_us=100010,
                        reset_us=26010, ready_us=27010)
    elif action == "Fifo":
        data.update(fifo_sample(p, t))
    elif name == "overrun":
        data.update(sm_status=1, published_indices=[0, 1, 0], released_index=0)
    elif action == "Launch":
        data.update(peer_released=False)
    elif action == "Monitor":
        data.update(assert_us=-1 if data["masked"] else 100, isr_us=101 if data["edges"] else -1,
                    owner_us=120, select_us=125, first_cs_us=126, acknowledge_us=-1 if data["masked"] else 150,
                    deassert_us=-1 if data["masked"] else 151, recheck_us=250,
                    repeated_us=200 if name == "repeated" else -1,
                    repeat_assert_us=199 if name == "repeated" else -1,
                    repeat_ack_us=230 if name == "repeated" else -1,
                    repeat_deassert_us=231 if name == "repeated" else -1,
                    timer_clears=int(data["host"] and not data["masked"]),
                    irq_before=(524288 if data["host"] else 0) | int(data["al"] and name != "repeated"),
                    al_before=int(data["al"]), irq_after=524288 if data["masked"] else 0, al_after=0,
                    control_reads=[2] if data["al"] else [])
    elif name.endswith("-expiry"):
        data.update(stopped_us=[0], continuing_us=list(range(0, 120000, 10000)), expiry_us=100000,
                    pdi_counters=[2, 3 if name == "pdi-expiry" else 2],
                    process_counters=[5, 6 if name == "process-expiry" else 5])
    elif action == "IrqClock":
        data.update(cycles=25000, gate_us=1000)
    elif action == "Rollover":
        data.update(system_ns=[0x800000000 - 500000, 0x800000000 + 600000],
                    local_ns=[2**32 - 400000, 600000], reference_ns=[0, 1100000], trigger_ns=[0, 1000000])
    elif action == "Difference":
        sign = int((data["peer_ns"] < 0) == (p["part"] == 9252))
        data.update(raw=(sign << 31) | 100)
    elif action in ("Latch", "Pulse"):
        reference = [1000 + i * 1000000 for i in range(5)]
        delay = limits["cable_ns"] + limits["probe_ns"]
        edges = [x + delay for x in reference]
        if name.endswith("-missing"):
            edges.pop(2)
        elif name.endswith("-reference-loss"):
            edges = edges[:2]
        elif name.endswith("-ack"):
            edges = edges[:1]
            data.update(ack_ns=2000, released_ns=2050)
        elif action == "Latch":
            edges = edges[:1]
            if name.endswith("-pending"):
                edges.append(edges[0] + 100)
            data.update(captured_ns=1000 + limits["cable_ns"], consumes=1)
        data.update(reference_ns=reference, edges_ns=edges)
        if action == "Pulse" and not data["acknowledgements"]:
            duration = int.from_bytes(bytes.fromhex(p["image"])[4:6], "little") * 10
            data.update(falling_ns=[edge + duration for edge in edges])
    elif action == "Extension":
        data.update(high=7 if data["activation"] == 16 else 3)
    elif action == "FreeRun":
        data.update(ticks=[0xFFFFFF00, 249744], interval_us=10000)
    elif action == "Timer":
        data.update(preload=99, enable_us=0, expiries_us=[10000, 6563600])
    elif action == "Pin":
        data.update(levels_mv=[p["rail_mv"] if v else 20 for v in data["levels"]])
    elif action == "Link":
        data.update(status_words=[36, 32, 36] if data["auto_negotiation"] else [4, 0, 4],
                    mode_word=0x1058 if data["auto_negotiation"] else 0x58, receive_errors=[5, 5])
    elif action == "Eeprom" and data["accepted"]:
        pos = data["word"] * 4
        width = eeprom_width(p)
        data.update(window_hex=p["image"][pos:pos + (8 if p["part"] == 9252 else 16)],
                    reader_hex=p["image"], polls=[0x8100 | width, width])
    elif action == "Load":
        schedule = range(0, limits["samples"] * limits["period_us"], limits["period_us"])
        starts = [at + limits["period_us"] * data["cpu_pct"] // 100 + 5 for at in schedule]
        extra = 100 if data["length"] == 256 else 0
        capacity = (64 - fifo_header(p, data["write"])) // 4
        words = data["length"] // 4
        grants = [[1, min(capacity, words-i)] for i in range(0, words, capacity)] + [[1, 0]]
        sizes = load_frames(p, data, grants)
        widths = [wire_us(p, n) + 2 for n in sizes]
        widths[-1] += max(0, 65 + extra - sum(widths))
        sessions = []
        for start in starts:
            cursor = start + 1
            sample = []
            for width in widths:
                sample.append([cursor, cursor + width])
                cursor += width + 1
            sessions.append(sample)
        latency = max(105 + extra, sum(widths) + len(widths) + 1)
        data.update(samples_us=[[at, start, start + latency] for at, start in zip(schedule, starts)],
                    sessions_us=sessions, fifo_polls_words=[deepcopy(grants) for _ in schedule],
                    cpu_us=[limits["period_us"] * data["cpu_pct"] // 100 for _ in schedule],
                    competing_bus_us=[limits["period_us"] * data["bus_pct"] // 100 for _ in schedule],
                    peer_samples=[data["bytes_hex"] for _ in schedule])
    elif action in ("Cut", "Fault", "Reset"):
        cut = action != "Reset"
        data.update(fault_us=40, generation_before=0, generation_after=1,
                    transitions_us=[41, 42, 43, 26010] if cut else [41,100010],
                    writes_us=[5], post_reset_commands=0, supervisor_release=True)
        if cut:
            data.update(burst_start_us=5, burst_end_us=41, accepted_bursts=1,
                        cut_at="first-write", idle_after_reset=True,
                        release_cs_high=True, sdk_retired=True, reset_assert_us=50,
                        peer_prefix_hex=pattern(4352, 4).hex())
        else:
            data.update(startup_us=100010)
            if name == "fault-chip":
                data.update(first_recovery_cs_us=80042)
        if t["case"] == 73:
            data.update(cpu_us=limits["period_us"] * limits["cpu_load_pct"] // 100,
                        competing_bus_us=limits["period_us"] * limits["bus_load_pct"] // 100)
    return data


def stats(values):
    return dict(maximum=max(values), mean=mean(values))


def fifo_header(p, writing):
    return 3 if writing else len(bytes.fromhex(probe_vector(p)[0])) - 4


def load_frames(p, data, grants):
    """Reconstruct CS sizes from independent poll and DWORD counts, including completion."""
    read = fifo_header(p, False) + 4
    header = fifo_header(p, data["write"])
    sizes = [read, 7, 7]  # idle, address/length, launch
    remaining = data["length"] // 4
    for i, (polls, words) in enumerate(grants):
        require(1 <= polls <= 16 and (0 < words <= min(remaining, (64-header)//4)
                                     if remaining else words == 0), "load FIFO progress")
        sizes.extend([read] * polls)
        if not words:
            require(i == len(grants)-1, "extra completion")
            return sizes
        sizes.append(header + words*4)
        remaining -= words
    raise ValueError("missing FIFO completion")


def check_competition(limits, cpu, bus):
    require(0 < bus <= cpu, "missing or inconsistent competition")
    uncertainty = 2 * limits["uncertainty_ps"] / 10**6
    for measured, duty in ((cpu, "cpu_load_pct"), (bus, "bus_load_pct")):
        # Match the integer delays in the compiled campaign settings.
        requested = limits["period_us"] * limits[duty] // 100
        require(requested - 1 <= measured and measured - requested + uncertainty <= limits["timer_error_us"],
                "competition duration")


def workload(p, data):
    limits = p["limits"]
    times = data["samples_us"]
    require(len(times) == limits["samples"] == len(data["sessions_us"])
            == len(data["fifo_polls_words"]) == len(data["cpu_us"]) == len(data["competing_bus_us"])
            == len(data["peer_samples"])
            and all(sample == data["bytes_hex"] for sample in data["peer_samples"]), "sample count or data")
    latency, jitter, busy = [], [], []
    previous = -1
    for i, (scheduled, start, end) in enumerate(times):
        cursor = start
        bus = 0
        sizes = load_frames(p, data, data["fifo_polls_words"][i])
        sessions = data["sessions_us"][i]
        require(len(sessions) == len(sizes), "missing or extra CS")
        for (low, high), n in zip(sessions, sizes):
            require(cursor <= low < high <= end and high-low >= wire_us(p, n), "CS order or duration")
            bus += high - low
            cursor = high
        check_competition(limits, data["cpu_us"][i], data["competing_bus_us"][i])
        require(data["cpu_us"][i] <= start - scheduled, "competition overlaps operation")
        require(scheduled == times[0][0] + i * limits["period_us"]
                and 0 <= scheduled and previous <= start and scheduled <= start < end and 0 < bus <= end - start
                and bus * p["hz"] >= data["length"] * 8000000,
                "load timestamps")
        jitter.append(start - scheduled)
        latency.append(end - start)
        busy.append(bus)
        previous = end
    elapsed = previous - times[0][0]
    misses = sum(row[-1] - row[0] > limits["deadline_us"] for row in times)
    rate = data["length"] * len(times) * 1000000 / elapsed
    return dict(latency_us=stats(latency), jitter_us=stats(jitter), busy_us=stats(busy),
                bytes_s=rate, misses=misses, duration_us=elapsed)


def shape(data, example):
    require(type(data) is type(example), "wrong channel type")
    if type(data) is dict:
        require(data.keys() == example.keys(), "missing or unknown channel")
        for key, value in data.items():
            shape(value, example[key])
    elif type(data) is list and example:
        for value in data:
            shape(value, example[0])


def compare(p, trial, data):
    """Compare raw inputs without consulting any earlier run or querying a device."""
    shape(data, synthetic(p, trial))
    expected = trial["expected"]
    require(all(data[key] == value for key, value in expected.items()), "independent vector mismatch")
    limits = p["limits"]
    name, action = trial["name"], trial["action"]
    uncertainty = limits["uncertainty_ps"] * 2 / 1000
    if trial["case"] == 65:
        error = data["uncertainty_mv"]
        require(0 < error <= limits["rail_error_mv"] and 3000 + error <= data["analog_mv"] <= 3600 - error and
                1140 + error <= data["core_mv"] <= 1260 - error and
                2250 + error <= data["magnetics_mv"] <= 3600 - error and
                10 * (abs(data["magnetics_mv"] - p["magnetics_mv"]) + error) <= p["magnetics_mv"] and
                limits["rail_min_mv"] + error <= data["rail_mv"] <= limits["rail_max_mv"] - error
                and data["reset_us"] - uncertainty / 1000 >= limits["reset_min_us"]
                and data["rails_to_release_us"] - uncertainty / 1000 >= 25000
                and data["strap_setup_ns"] - uncertainty >= 200 and data["strap_hold_ns"] - uncertainty >= 10
                and 0 < data["clock_start_us"] <= min(limits["startup_us"], data["rails_to_release_us"])
                and 0 < data["loading_pf"] <= limits["probe_pf"], "admission measurement")
        for key, level in p["idle_levels"].items():
            check_level(data["levels_mv"][key], level, limits)
        return {key: data[key] for key in ("rail_mv", "analog_mv", "core_mv", "magnetics_mv",
                                          "reset_us", "clock_start_us", "uncertainty_mv")}
    elif action == "Probe":
        if name == "probe-loaded":
            require(0 < data["load_edges"] <= 10000, "missing interrupt load")
        return wire_compare(p, data)
    elif action == "Startup":
        check_discovery(p, data["host"])
        fields = startup_vector(p)
        if data["rejected"]:
            fields = fields[:-1]
        require(p["image"] == data["reader_hex"] and len(fields) == len(data["fields"])
                and len(data["writes"]) == len(fields), "reader or field count")
        for field, frame, (address, width, value, mask) in zip(data["fields"], data["writes"], fields):
            offset, length, raw = field
            require((offset, length) == (address, width) and 0 <= raw < 1 << (8 * width)
                    and raw & mask == value & mask, "startup field")
            command = bytes.fromhex(frame)
            require(command[:3] == b"\x02\x03\x04" and int.from_bytes(command[3:5], "little") == address
                    and command[5:] == bytes([width, 192]), "unexpected CSR write")
        durations = data["call_us"]
        read = fifo_header(p, False) + 4
        traffic = len(data["host"]) * read + len(fields) * (3 * read + 7)
        require(len(durations) == (len(data["host"]) + 2 * len(fields) if data["stepped"] else 1)
                and min(durations) > 0 and max(durations) <= limits["call_us"]
                and wire_us(p, traffic) <= sum(durations) <= 2000
                and 0 < data["ready_us"] - data["reset_us"] <= limits["startup_us"], "startup time")
        ready = data["ready_us"] - data["reset_us"]
        return dict(longest_call_us=max(durations), ready_us=ready, duration_us=max(ready, sum(durations)))
    elif action == "Fifo":
        return fifo_compare(p, trial, data)
    elif name == "overrun":
        history = data["published_indices"]
        require(len(history) == len(data["published"]) and all(0 <= i <= 2 for i in history)
                and all(a != b for a,b in zip(history, history[1:]))
                and 0 <= data["sm_status"] < 64 and data["sm_status"] & 1
                and data["sm_status"] >> 4 == history[-1] == data["released_index"],
                "unconfirmed buffered image")
        return dict(released_index=history[-1])
    elif action == "Launch":
        return dict(released_at_launch=data["peer_released"])
    elif action == "Monitor":
        start = data["assert_us"]
        owner = data["owner_us"]
        ack, low = data["acknowledge_us"], data["deassert_us"]
        # A latched READY bit may predate the isolated stimulus. No other
        # source may appear or disappear unaccounted for in this capture.
        require(all(0 <= data[k] < 2**32 for k in ("irq_before", "al_before", "irq_after", "al_after"))
                and not (data["irq_before"] | data["irq_after"]) & ~0x40080001
                and not (data["irq_before"] ^ data["irq_after"]) & 0x40000000
                and bool(data["irq_before"] & 524288) == data["host"]
                and bool(data["irq_before"] & 1) == (data["al"] and name != "repeated")
                and data["al_before"] == int(data["al"])
                and data["control_reads"] == ([2] if data["al"] else [])
                and data["irq_after"] & 524289 == (524288 if data["masked"] else 0)
                and not data["al_after"], "unresolved or wrong interrupt source")
        require((start == ack == low == -1 if data["masked"] else
                 0 <= start <= owner and data["first_cs_us"] <= ack <= low <= data["recheck_us"])
                and (start <= data["isr_us"] <= owner if data["edges"] else data["isr_us"] == -1)
                and 0 <= owner <= data["select_us"] <= data["first_cs_us"] <= data["recheck_us"] <= owner + 4000
                and data["timer_clears"] == int(data["host"] and not data["masked"]), "IRQ sequence")
        repeated = data["repeat_assert_us"]
        if name == "repeated":
            require(40 <= repeated - ack <= 80 and low + data["deassertion_us"] <= repeated
                    <= data["repeated_us"] <= data["repeat_ack_us"] <= data["repeat_deassert_us"]
                    <= data["recheck_us"], "repeat not independently serviced")
        else:
            require(repeated == data["repeated_us"] == data["repeat_ack_us"]
                    == data["repeat_deassert_us"] == -1, "unexpected second event")
        latency = data["first_cs_us"] - (owner if data["masked"] else start)
        require(latency <= limits["irq_us"], "IRQ latency")
        return dict(latency_us=latency, duration_us=data["recheck_us"] - (owner if data["masked"] else start))
    elif name.endswith("-expiry"):
        interval = (data["divider"] + 2) * 40 * data["count"] / 1000
        stopped, other = data["stopped_us"], data["continuing_us"]
        require(stopped == [0] and len(other) == 12 and other[-1] >= data["expiry_us"]
                and all(abs(t - i * 10000) + uncertainty / 1000 <= limits["timer_error_us"]
                        for i, t in enumerate(other))
                and all(abs(b - a - 10000) + uncertainty / 1000 <= limits["timer_error_us"]
                        for a, b in zip(other, other[1:])),
                "watchdog refresh")
        for source in ("pdi", "process"):
            initial, final = data[source + "_counters"]
            require(0 <= initial <= final < 255 and final - initial == int(source == data["expired"]),
                    "watchdog counters")
        measured = data["expiry_us"] - stopped[-1]
        require(abs(measured - interval) + uncertainty / 1000 <= limits["timer_error_us"], "expiry")
        return dict(expiry_us=measured, duration_us=other[-1] - min(0, other[0]))
    elif action == "IrqClock":
        require(abs(data["gate_us"] - 1000) + uncertainty / 1000 <= limits["timer_error_us"]
                and abs(data["cycles"] / data["gate_us"] - 25) * 10**6
                <= limits["clock_error_ppm"] * 25, "IRQ clock")
        return dict(duration_us=data["gate_us"], measured_hz=round(data["cycles"] * 10**6 / data["gate_us"]))
    elif action == "Rollover":
        for key in ("system_ns", "local_ns"):
            ref0, ref1 = data["reference_ns" if key == "system_ns" else "trigger_ns"]
            first, second = data[key]
            require(0 <= min(first, second) and max(first, second) < 2**(64 if key == "system_ns" else 32)
                    and 0 < ref1 - ref0 < 2**32 and first & 0xFFFFFFFF > second & 0xFFFFFFFF
                    and abs(((second - first) % 2**32 if key == "local_ns" else second - first)
                            - (ref1 - ref0)) + uncertainty <= limits["jitter_ns"], "rollover")
        return dict(duration_us=max(data[key][1] - data[key][0] for key in ("reference_ns","trigger_ns")) / 1000)
    elif action == "Difference":
        raw = data["raw"]
        require(raw >> 31 == int((data["peer_ns"] < 0) == (p["part"] == 9252)), "092C direction")
        require(abs((raw & 0x7fffffff) - 100) + uncertainty <= min(50, limits["jitter_ns"]),
                "092C mean difference")
    elif action in ("Latch", "Pulse"):
        ref, edges = data["reference_ns"], data["edges_ns"]
        require(len(ref) == 5 and all(a < b and abs(b - a - 1000000) + uncertainty <= limits["jitter_ns"]
                                      for a, b in zip(ref, ref[1:])), "reference")
        if action == "Latch":
            require(data["consumes"] == 1 and 0 <= data["captured_ns"] < 2**64
                    and len(edges) == (2 if name.endswith("-pending") else 1)
                    and abs(data["captured_ns"] + limits["probe_ns"] - edges[0]) + uncertainty
                    <= min(50, limits["jitter_ns"]), "latch")
            if len(edges) == 2:
                require(abs(edges[1] - edges[0] - 100) + uncertainty <= min(50, limits["jitter_ns"]),
                        "pending edge")
            ref = ref[:1]
            edges = edges[:1]
        elif name.endswith("-ack"):
            ref = ref[:1]
            require(len(edges) == 1 and edges[0] < data["ack_ns"] <= data["released_ns"] < ref[0] + 1000000,
                    "SYNC acknowledgement")
        elif name.endswith("-missing"):
            ref = ref[:2] + ref[3:]
        elif not data["locked"]:
            ref = ref[:2]
        require(len(edges) == len(ref), "pulse count")
        if action == "Pulse" and not data["acknowledgements"]:
            duration = int.from_bytes(bytes.fromhex(p["image"])[4:6], "little") * 10
            require(len(data["falling_ns"]) == len(edges) and all(
                0 < end - begin < 1000000 and abs(end - begin - duration) + uncertainty <= limits["jitter_ns"]
                for begin, end in zip(edges, data["falling_ns"])), "SYNC width")
        errors = [abs(e - r - limits["cable_ns"] - limits["probe_ns"]) for r, e in zip(ref, edges)]
        require(max(errors) + uncertainty <= limits["jitter_ns"], "edge jitter")
        return dict(jitter_ns=stats(errors), duration_us=(data["reference_ns"][-1] - ref[0]) / 1000,
                    gaps=5 - len(ref) if action == "Pulse" and not data["acknowledgements"] else 0)
    elif action == "Extension":
        require(data["high"] in (3, 7), "unexpected extension")
        return dict(extended=data["high"] == 7)
    elif action == "FreeRun":
        first, second = data["ticks"]
        require(0 <= first < 2**32 and 0 <= second < 2**32 and
                abs(data["interval_us"] - 10000) <= limits["timer_error_us"] and
                abs((second - first) % 2**32 / 25 - data["interval_us"]) + uncertainty / 1000
                <= limits["timer_error_us"], "FREE_RUN")
        return dict(duration_us=data["interval_us"], ticks=(second - first) % 2**32)
    elif action == "Timer":
        first, second = data["expiries_us"]
        require(data["preload"] == 99 and max(abs(first - data["enable_us"] - 10000),
                abs(second - first - 6553600)) + uncertainty / 1000 <= limits["timer_error_us"], "GPT")
        return dict(duration_us=second - data["enable_us"], first_us=first - data["enable_us"],
                    second_us=second - first)
    elif action == "Pin":
        require(len(data["levels_mv"]) == len(data["levels"]), "pin trace")
        for value, level in zip(data["levels_mv"], data["levels"]):
            check_level(value, level, limits)
        return dict(duration_us=0 if data["rejected"] else 10000)
    elif action == "Link":
        before, after = data["receive_errors"]
        require(0 <= before <= after < 255 and after - before == data["peer_errors"]
                and all(0 <= word < 65535 for word in data["status_words"])
                and [(word >> 2) & 1 for word in data["status_words"]] == data["samples"]
                and all(bool(data["status_words"][i] & 32) == data["auto_negotiation"] for i in (0, 2))
                and 0 <= data["mode_word"] < 65535 and data["mode_word"] & 0x1C == 0x18
                and bool(data["mode_word"] & 0x1000) == data["auto_negotiation"],
                "PHY link latch, mode or counter")
        return dict(duration_us=5000000, port=data["port"], auto_negotiation=data["auto_negotiation"])
    elif action == "Eeprom" and data["accepted"]:
        # A stale data window can match the reader after an ignored command.
        # Require busy with READ followed by clean idle (0502 bits 15:5).
        polls, width = data["polls"], eeprom_width(p)
        require(2 <= len(polls) <= 256 and all(0 <= word <= 65535 for word in polls)
                and all(word & 0xFFE0 == 0x8100 | width for word in polls[:-1])
                and polls[-1] & 0xFFE0 == width, "unconfirmed EEPROM command")
        start = data["word"] * 4
        require(data["reader_hex"] == p["image"] and data["window_hex"] ==
                p["image"][start:start + (8 if p["part"] == 9252 else 16)], "external EEPROM comparison")
        return dict(read_busy_polls=len(polls) - 1)
    elif action == "Load":
        return workload(p, data)
    elif action in ("Cut", "Fault", "Reset"):
        events = data["transitions_us"]
        duration = events[-1] - data["fault_us"]
        require(len(events) == len(data.get("recovery", data.get("recovered"))) and
                all(a < b for a,b in zip(events,events[1:])) and
                len(data["writes_us"]) == 1 and data["writes_us"][0] < data["fault_us"] <= events[0]
                and not data["post_reset_commands"]
                and data["supervisor_release"], "retirement or replay")
        require(0 < duration <= limits["recovery_us"] and data["generation_before"] == 0
                and data["generation_after"] == 1, "stale recovery")
        if action == "Reset":
            minimum = 102 if name in ("fault-phy-a", "fault-phy-b") else 0
            read = fifo_header(p, False) + 4
            startup_bytes = 3 * read + len(startup_vector(p)) * (3 * read + 7)
            if name == "fault-chip":
                # The ignored BYTE_TEST, signature and READY reads precede fresh startup.
                minimum = data["first_recovery_cs_us"] - events[0]
                require(minimum - uncertainty / 1000 >= 80000, "early CS after final reset key")
                startup_bytes += 3 * read
            require(events[-1] == data["startup_us"] and events[-1] - events[0] >= minimum + wire_us(p, startup_bytes),
                    "reset hold or validation time")
        else:
            require(data["burst_start_us"] == data["writes_us"][0] < data["fault_us"]
                    <= data["burst_end_us"] <= events[1] and data["accepted_bursts"] == 1
                    and data["burst_end_us"] - data["burst_start_us"] >= wire_us(p, 63)
                    and data["sdk_retired"] and data["release_cs_high"]
                    and events[2] <= data["reset_assert_us"]
                    and events[3] - data["reset_assert_us"] - uncertainty / 1000 >= limits["reset_min_us"]
                    and data["cut_at"] == "first-write" and data["idle_after_reset"]
                    and data["peer_prefix_hex"] == pattern(4352, 4).hex(), "missing cut or peer evidence")
        if trial["case"] == 73:
            check_competition(limits, data["cpu_us"], data["competing_bus_us"])
        return dict(recovery_us=duration, duration_us=duration) if action == "Reset" else dict(duration_us=duration)
    elif name in ("remap", "repeat", "user-ram"):
        return dict(duration_us=500000 if name == "remap" else 10000)
    return {}


def check_level(mv, level, limits):
    error = limits["rail_error_mv"]
    require(0 <= mv <= limits["rail_max_mv"] and
            (mv - error >= limits["high_min_mv"] if level else mv + error <= limits["low_max_mv"]),
            "pin threshold")
