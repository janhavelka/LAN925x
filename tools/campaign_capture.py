"""Import the complete, ordered one-shot firmware transcript. No transport here."""
import re

from campaign_trials import require


# Numeric codes on the existing exerciser's OperationResult line.
RESULT = re.compile(
    r"op=\d+ phase=\d+ code=(\d+) offset=\d+ tx=(\d+) rx=(\d+) native=0 cleanup=0 "
    r"late=0 effect=[01] generationChanged=0 invalidTime=0 deadlineReached=0 open=0000000000"
)


def terminal(line, code):
    match = RESULT.fullmatch(line)
    require(match and int(match[1]) == code and match[2] == match[3], "firmware completion")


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
        for field in data["fields"]:
            expect("field", *field)
        if data["rejected"]:
            code = 17
    elif action == "Fault" or name == "interrupt-fifo":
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
    elif action in ("Launch", "Extension"):
        expect("bench", 1, 0, 0)
    elif action == "Monitor":
        parts = take().split()
        require(len(parts) == 8 and parts[0] == "irq" and parts[-1] in ("1", "2"), "IRQ dispatch")
        require(list(map(int, parts[1:-1])) == [data["isr_us"], data["owner_us"], data["first_cs_us"],
                                               data["repeated_us"], data["edges"], 1], "IRQ correlation")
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
        expect("latch", data["captured_ns"])
    elif action == "Eeprom" and data["accepted"]:
        expect("data", data["window_hex"])
    elif action == "Load":
        for scheduled, start, finish in data["samples_us"]:
            expect("sample", scheduled, start, finish)
    terminal(take(), code)
    if action == "Reset":
        terminal(take(), 1)  # Fresh startup after the generation change.
    require(next(body, None) is None, "duplicate result or unexpected traffic")


def blank(value):
    """Produce a worksheet that cannot be mistaken for recorded evidence."""
    if type(value) is dict:
        return {k: blank(v) for k, v in value.items()}
    if type(value) is list:
        return [blank(v) for v in value]
    return None
