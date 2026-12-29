"""Import the complete, ordered one-shot firmware transcript. No transport here."""
import re

from campaign_trials import require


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
    elif op == 51:
        require((phase, address, sent) == (8, 156, read), "counter terminal")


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
            expect("data", data["bytes_hex"] if name == "overrun" else data["receiver"])
        else:
            expect("remapped", data["new_address"])
    elif action in ("Launch", "Extension"):
        expect("bench", 1, 0, 0)
    elif action == "Monitor":
        parts = take().split()
        require(len(parts) == 8 and parts[0] == "irq" and parts[-1] in ("1", "2"), "IRQ dispatch")
        require(list(map(int, parts[1:-1])) == [data["isr_us"], data["owner_us"], data["first_cs_us"],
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
