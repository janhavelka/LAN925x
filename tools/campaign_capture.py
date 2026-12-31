"""Import the complete, ordered one-shot firmware transcript. No transport here."""
import re

from campaign_options import verify_read_repeats
from campaign_trials import load_frames, require


# Numeric codes on the existing exerciser's OperationResult line.
RESULT = re.compile(
    r"op=(\d+) phase=(\d+) code=(\d+) offset=(\d+) tx=(\d+) rx=(\d+) native=0 cleanup=0 "
    r"late=0 effect=([01]) generationChanged=0 invalidTime=0 deadlineReached=0 open=0000000000"
)


def terminal(line, code, operation, p, data):
    match = RESULT.fullmatch(line)
    require(match, "firmware completion")
    op, phase, actual, address, sent, received, effect = map(int, match.groups())
    require(op == operation and actual == code and sent == received and
            0 <= address <= 65535 and 0 <= phase <= 20, "wrong operation")
    if not code:
        require(not (sent or effect or phase or address), "refusal after traffic")
        return
    require(effect and 7 <= sent <= 2**32 - 1 and phase, "missing transfer")
    read = 7 if p["hz"] == 20000000 else 8 if p["part"] == 9252 else 9
    if op == 1:
        require((phase, address, sent) == (3, 80, len(data["frames"]) * read), "probe terminal")
    elif op == 3:
        count = (12 if p["part"] == 9252 else 13) - int(code == 17)
        discovery = sent - count * (3 * read + 7)
        require((phase, address) == (7, 768) and discovery in (3*read, 4*read, 5*read),
                "startup terminal")
        if "host" in data:
            require(discovery == len(data["host"]) * read, "discovery traffic")
    elif op in (17, 18):
        require((phase, address) == (18, 780 if op == 17 else 788), "wrong FIFO terminal")
        if "bursts" in data:
            bursts = data["bursts"]
            header = 3 if op == 18 else read - 4
            payload = sum(header + 4 * len(b["words"]) for b in bursts)
            # Two setup writes, idle read and one to sixteen polls before
            # each burst and at completion. The port sends full DWORDs.
            polling = sent - payload - 14 - read
            require(polling % read == 0 and len(bursts) + 1 <= polling // read <= 16 * (len(bursts) + 1),
                    "impossible FIFO traffic")
        elif "fifo_polls_words" in data:
            require(sent == sum(load_frames(p, data, data["fifo_polls_words"][-1])), "load traffic")
        else:
            # BufferTransfer reports the final span (one byte for the
            # partial mailbox). One burst, two polls with limit eight.
            words = 1 if len(data.get("spans", [])) == 3 else 4
            header = 3 if op == 18 else read - 4
            polling = sent - 14 - header - words * 4
            require(polling % read == 0 and 3 <= polling // read <= 17, "handoff traffic")
    elif op == 51:
        require((phase, address, sent) == (8, 156, read), "counter terminal")
    elif op in (20, 21, 26, 55):
        require((phase, address, sent) == {20: (8, 88, 3 * read), 21: (20, 84, 7),
                                          26: (20, 84, 7), 55: (20, 140, 7)}[op], "IRQ terminal")
    elif op == 8:
        phy = data["cause"] in ("phy-a", "phy-b")
        require((phase, address) == ((12, 504) if phy else (2, 116)), "reset terminal")
        if data["cause"] == "chip":
            # Three staged keys and the recovery probe.
            require((sent-42) % read == 0 and 10 <= (sent-42)//read <= 70, "chip reset traffic")
        else:
            require((sent-7) % read == 0 and 4 <= (sent-7)//read <= (19 if phy else 34),
                    "reset traffic")
    else:
        # Final indirect write ends at CMD, final read at DATA.
        write = op in (7, 12, 15, 36, 37, 57, 59, 67)
        require((phase, address) == ((6, 772) if write else (7, 768)), "CSR terminal")
        writes = {7: 1, 12: 2, 15: 1, 36: 1, 37: 1, 41: 4 if data.get("accepted") else 0,
                  57: 1, 59: 1, 67: 2 if data.get("address") == 0x920 else 1,
                  68: 2 if code == 1 else 0}.get(op, 0)
        reads = {4: 1, 7: 0, 12: 1, 15: 1, 32: 1, 33: 7, 35: 3, 36: 1, 37: 1,
                 40: 6, 41: 4 if code == 17 else 18 + len(data.get("polls", [])) - int(p["part"] == 9252),
                 57: 2, 59: int(p["part"] != 9252), 67: 0, 68: 12 if code == 1 else 1}.get(op)
        if op == 45:
            # The final passive PHY snapshot reads more fields if MI link detection is active.
            ports = 2 if p["chip_mode"] < 2 else 3
            require(any((sent - count * (3 * read + 7)) % read == 0 and
                        0 <= sent - count * (3 * read + 7) <= 3 * count * read
                        for count in (3 + 3 * ports, 4 + 4 * ports)), "PHY snapshot traffic")
        if reads is not None:
            minimum = reads * (3 * read + 7) + writes * (2 * read + 14)
            if op == 59 or (op in (33, 35, 40) and p["part"] != 9252):
                minimum += read  # power management guard for pin routing
            require((sent - minimum) % read == 0 and 0 <= sent - minimum <= 3 * read * (reads + writes),
                    "CSR traffic")


def operation(trial):
    # Stable Operation values in OperationResult.h, independent of the captured line.
    action, args = trial["action"], trial["args"]
    if action in ("Fifo", "Manager", "Load"):
        return 17 + args[2 if action == "Fifo" else 1]
    if action == "Pin":
        return 57 if args[0] else 59
    if action == "Monitor":
        return 55 if args[1] else 20
    if action == "ClockWrite":
        return 67 if args[0] < 6 else 37 if args[0] == 8 else 36
    if action == "Pulse":
        return 35 if args[2] else 33
    return dict(Probe=1, Reject=1, Startup=3, UserRam=7, Alias=51, Range=17, Al=12,
                Remap=17, Repeat=15, Launch=3, Refresh=4, IrqClock=26, Rollover=32,
                Difference=32, Latch=40, Start=68, Extension=3, FreeRun=51, Timer=21,
                Link=45, WrongPort=42, Eeprom=41, Reset=8)[action]


def transcript(p, trial, tag, data, lines):
    require(type(lines) is list and all(type(s) is str and len(s) <= 1024 for s in lines),
            "firmware lines")
    action = trial["action"]
    name = trial["name"]
    if action == "External":
        require(not lines, "unexpected host activity")
        return
    if action == "Option":
        return option_transcript(p, trial, tag, data, lines)
    prefix = [f"campaign {tag['seal']} {p['firmware']} {tag['boot']} 0",
              f"SPI2 init=0 actual={p['hz']//1000} kHz", f"request {trial['request']}"]
    require(lines[:3] == prefix, "wrong target or request")
    body = iter(lines[3:])

    def take():
        line = next(body, None)
        require(line is not None, "lost reply")
        return line

    def expect(*parts):
        require(take() == " ".join(map(str, parts)), "target and capture disagree")

    code = 1
    if action in ("Reject", "Range", "WrongPort", "Remap") or name == "forbidden-pin":
        code = 0
    if name in ("owner-conflict", "start-owner-1"):
        code = 17
    if name == "probe-loaded":
        expect("load-edges", data["load_edges"])
    elif action == "Startup":
        for duration in data["call_us"]:
            expect("call", duration)
        for offset, raw in data["host"]:
            expect("host", offset, raw)
        for field in data["fields"]:
            expect("field", *field)
        if data["rejected"]:
            code = 17
    elif action in ("Cut", "Fault"):
        # Deliberately cut before completion. Only a separate, reviewed
        # supervisor capture may account for the outstanding operation.
        require(next(body, None) is None, "fault did not cut at the approved boundary")
        return
    elif action == "Fifo":
        expect("data", data["host_hex"])
    elif action == "Al":
        expect("alias", data["alias"])
    elif action in ("Manager", "Remap"):
        mailbox, write, _ = trial["args"] or [0, 0, 0]
        expect("map", 8192, 4096, 16, 4096, 16, 1 - write, mailbox)
        if action == "Manager":
            if name == "overrun":
                expect("status", data["sm_status"])
            expect("data", data["bytes_hex"] if name == "overrun" else data["receiver"])
        else:
            expect("remapped", data["new_address"])
    elif action in ("Launch", "Extension"):
        expect("bench", 1, 0, 0)
    elif action == "Monitor":
        parts = take().split()
        require(len(parts) == 8 and parts[0] == "irq" and parts[-1] in ("1", "2"), "IRQ dispatch")
        require(list(map(int, parts[1:-1])) == [data["isr_us"], data["owner_us"], data["select_us"],
                                               data["repeated_us"], data["edges"], 1], "IRQ correlation")
        expect("sources", data["irq_before"], data["al_before"], data["irq_after"], data["al_after"],
               data["timer_clears"], 0, data["recheck_us"])
        if data["al"]:
            expect("control", 2)
    elif action == "FreeRun":
        expect("ticks", *data["ticks"])
    elif action == "Link":
        for status in data["status_words"]:
            expect("link", data["phy"], status)
        expect("phy", data["mode_word"], *data["receive_errors"])
    elif action == "Rollover":
        for system, local in zip(data["system_ns"], data["local_ns"]):
            expect("clock", system, local)
    elif action == "Difference":
        expect("difference", data["raw"])
    elif action == "Latch":
        expect("latch", data["captured_ns"], 1, 0)
    elif action == "Pulse":
        expect("sync", 1, int.from_bytes(bytes.fromhex(p["image"])[4:6], "little"), 1000000)
        if data["acknowledgements"]:
            expect("ack", 1)
    elif action == "Eeprom" and data["accepted"]:
        expect("data", data["window_hex"])
    elif action == "Load":
        for scheduled, start, finish in data["samples_us"]:
            expect("sample", scheduled, start, finish)
        expect("verified", data["samples"])
    terminal(take(), code, operation(trial), p, data)
    if action == "Reset":
        expect("generation", data["generation_after"])
        terminal(take(), 1, 3, p, data)  # Fresh startup after the generation change.
    require(next(body, None) is None, "duplicate result or unexpected traffic")


def blank(value):
    """Produce a worksheet that cannot be mistaken for recorded evidence."""
    if type(value) is dict:
        return {k: blank(v) for k, v in value.items()}
    if type(value) is list:
        return [blank(v) for v in value]
    return None

# Optional firmware keeps the existing operation line, including errors.
OPTION_RESULT = re.compile(
    r"op=(\d+) phase=(\d+) code=(\d+) offset=(\d+) tx=(\d+) rx=(\d+) native=(-?\d+) cleanup=(-?\d+) "
    r"late=([01]) effect=([01]) generationChanged=([01]) invalidTime=([01]) deadlineReached=([01]) "
    r"open=([01]{10})"
)


def option_transcript(p, t, tag, data, lines):
    require(lines and lines[0] == f"campaign {tag['seal']} {p['firmware']} {tag['boot']} 0",
            "wrong optional firmware identity")
    op, a, _ = t["args"]
    silent = op == 18 or op == 19 and a in (8, 9)
    prefix = [lines[0]]
    if not silent:
        prefix.append("HBI GPIO init=0" if p["adapter"] == "s3-hbi" else
                      f"SPI2 init=0 actual={p['hz']//1000} kHz")
    prefix.append(f"request {t['request']}")
    require(lines[:len(prefix)] == prefix and len(lines) > len(prefix), "missing optional response")
    match = OPTION_RESULT.fullmatch(lines[-1])
    require(match, "missing optional terminal result")
    operation, phase, code, offset, tx, rx, native, cleanup, late, effect, generation, clock, deadline = (
        int(value) for value in match.groups()[:-1])
    flags = match.group(14)
    parallel = p["adapter"] == "s3-hbi"
    require(0 <= operation <= 96 and 0 <= phase <= 23 and 0 <= offset <= 65535
            and max(rx, tx) <= 500000 and not (cleanup or clock), "invalid optional result")
    status = data["terminal"]
    stage = t["expected"].get("stage")
    # Unlike SPI, parallel reads only increment RX. The campaign build
    # enables emulation without LaneMode, so its Poll and Finish are 93/95.
    startup = 3 if p["pdi"] == 128 or 0x88 <= p["pdi"] < 0x90 else 92
    emulation = startup if data.get("loaded") else 93 if status == "interrupted" else 95
    expected_op = {
        1: startup, 2: 75, 3: 65, 4: startup, 5: startup if data.get("state") == 3 else 87,
        6: 69 if p["part"] == 9252 else 70, 7: 6, 8: 17, 9: 17, 10: 20, 11: 32,
        12: 18 if a == 2 else 17, 13: 93 if a else 17, 14: 93 if a else 17,
        15: 7, 16: 1, 17: 4, 18: 1,
        19: 0 if a == 9 else 93 if a == 8 else emulation,
    }
    require(operation == expected_op[op], "wrong optional operation")
    if op == 18 or op == 19 and a == 8:
        require(status == "refused", "declaration control accepted")
    clean = not (native or late or generation or deadline or "1" in flags)
    if status == "completed":
        require(code == 1 and clean, "failed or unretired optional result")
        require(phase and effect and (rx + tx > 0 if parallel else tx == rx > 0),
                "missing or partial optional operation traffic")
        if parallel and op == 16:
            require(tx == 0 and rx >= 12 and rx % 4 == 0, "wrong HBI probe counts")
    elif status == "refused":
        if silent or op == 15 or data.get("refusal") == "link-up":
            require(operation and clean and code == {15: 12, 18: 3}.get(op, 0)
                    and not (phase or offset or tx or rx or effect), "refusal performed unsafe traffic")
        else:
            required = {"unowned": 17, "protected": 12, "busy": 16}.get(stage, 17)
            require(clean and code == required and phase and effect and tx == rx > 0,
                    "missing refusal observation")
    else:
        require(status == "interrupted" and code in (6, 7, 8, 9, 12) and effect and tx + rx > 0
                and phase and flags[:2] == "00", "interruption without retirement")
        if op == 19:
            # The unanswered request remains outstanding until independent
            # reset. S3 has no reset detector and can observe only expiry.
            require(flags == "0000000100" and not (native or late) and
                    ((code == 6 and deadline and not generation) or
                     (stage == "reset-mid-load" and code == 7 and generation)),
                    "wrong emulation interruption or pending command")
        elif op == 14 or parallel:
            require(not generation and flags[5:] == "00000" and
                    ((code == 6 and deadline) or code in (8, 9)),
                    "unrelated lane or parallel fault")
    if op == 3:
        # A compatibility CSR read takes at least four seven-byte frames.
        # Link/status precede protection, access precedes assignment. None
        # of the three refusal controls can reach the claim or data stages.
        minimum = {"protected": 2, "busy": 2, "unowned": 4, "write-once": 48}[stage]
        require((phase, offset) == (7, 0x300) and tx % 7 == 0 and tx >= minimum * 28,
                "incomplete EEPROM maintenance sequence")
        if status == "refused":
            require(tx <= 4 * 7 * 7, "unexpected EEPROM claim or command")
    if op == 4 or (op == 1 and t["case"] == 76):
        require((phase, offset) == (7, 0x300) and tx % 7 == 0 and
                tx >= 21 + 28 * (12 if p["part"] == 9252 else 13), "incomplete post-change startup")
    if t["case"] in (78, 79) and op in (1, 8, 12):
        require(effect and tx == rx > 0, "missing direct frame")
        if op == 1:
            # DirectStartup ends with the Product ID strap pair. The host
            # probe and 13 core reads take at least 113 bytes. WAIT adds
            # PMT_CTRL and SETCFG adds the command and its confirmation.
            minimum = 113 + (7 if data.get("option") == "waitack" else 0)
            # OptionCampaign allows seven retries each for BYTE_TEST and
            # HW_CFG, and seven more DL/EEPROM status pairs (7 + 9 bytes).
            require((operation, phase, offset) == (92, 21, 0x0E04) and
                    any(tx == minimum + 7 * host + 16 * pairs for host in range(15) for pairs in range(8)),
                    "missing direct startup")
        elif op == 8 or data["stage"] == "stuck":
            # The restored read matches the readback length. Stuck WAIT
            # stops the first scratch save after one dummy byte (NotReady).
            require((operation, phase, offset) == (17, 21, 0x1100) and tx == len(data["mosi"]) // 2
                    and code == (1 if op == 8 else 12) and clean, "wrong direct scratch result")
        else:
            # Each fits one S3 transaction. A late polling_end reports
            # the full count. optionalTrial never advances the generation.
            require(offset == 0x1100 and (phase, tx, flags) == (
                    (22, 19, "0000010000") if a == 2 else (21, 21, "0000000000")),
                "missing interrupted scratch traffic or possible write")
            require(code == 6 and deadline and late and not (native or generation), "inconsistent direct interruption")
    body = lines[len(prefix):-1]
    expected = []
    if op == 2 and status == "completed":
        raw = data["tdr_raw"]
        fault = raw >> 9 & 3
        expected.append(f"phy {data['action']} {fault if fault else 255} "
                        f"{raw & 255 if fault else 255} {data['matched_raw'] if data['action'] == 13 else 255} {raw}")
    if op in (3, 4):
        # The independent programmer remains the authority for the full image.
        commands = data["commands"]
        if stage == "write-once":
            repeats = verify_read_repeats(commands)
            i = 4 * data["word"]
            old = int.from_bytes(bytes.fromhex(data["original_hex"][i:i+4]), "little")
            new = int.from_bytes(bytes.fromhex(data["readback_hex"][i:i+4]), "little")
            expected = [f"word {data['word']} {old} {new} 2 {repeats}"]
        elif commands == [4]:
            expected = ["word 0 0 0 2 0", "generation 1"]
        else:
            expected = [f"word {data['word']} 0 0 0 0"]
    if op == 5:
        expected = ["stimulus"]
        if data["state"] != 3:
            phy = data["port"]
            expected.append(f"wake {phy} {data['phy_flags'][phy]}")
            if data["cause"] == "simultaneous":
                expected.append(f"wake {phy ^ 1} {data['phy_flags'][phy ^ 1]}")
    if op == 6:
        expected = ["mmd " + " ".join(map(str,row)) for row in data["mmd"]]
    if op == 7:
        expected = ["user " + " ".join(map(str, row)) for row in data["user_ram"]]
    if op == 8:
        expected = ["data " + (data["payload_hex"] if "payload_hex" in data else data["scratch_hex"])]
        require(len(expected) == 1 and re.fullmatch(r"data [0-9a-f]{32,256}",expected[0]),
                "missing scratch readback")
    if op == 9:
        expected = ["map 8192 4096 16 4096 16 1 0",
                    "data " + data["peer_image_hex"]]
    if op == 10:
        expected = ["irq " + " ".join(map(str, data["irq_causes"]))]
        if t["case"] == 82:
            event = bytes.fromhex(data["event_hex"])
            expected.append(f"event {len(event)} {int.from_bytes(event, 'little')}")
    if op == 11:
        expected = [f"dc {target}" for target, _ in data["clock_pairs_ns"]]
    if op == 12:
        expected = ["cut armed"]
    if op in (13, 14) and status == "completed":
        expected = ["data " + data["payload_hex"]]
    if op == 17:
        expected = [f"termination {data['error_count_before']} {data['error_count']} {data['error_code']}"]
    if op == 19:
        bootstrap = ["eeprom 4 0", "eeprom 4 4", "peer ready"] if data["bootstrap_commands"] else []
        expected = bootstrap + [f"eeprom {cmd} {address}"
                                for cmd, address in zip(data["commands"], data["word_addresses"])]
    if parallel and not silent:
        expected.append(f"parallel reset {int(data.get('parallel_reset_required', False))}")
    require(body == expected, "optional target data mismatch")
