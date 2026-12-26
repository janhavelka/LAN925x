#!/usr/bin/env python3
"""Run one named LAN925x case. The default backend is the checkout's SPI model."""
import argparse
import asyncio
from contextlib import asynccontextmanager
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import secrets
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
UINT32 = 2**32 - 1
LINE = 384  # Lan925xCli::emit, including possible CRLF
MAINTENANCE = {"scratch", "digital-reset"}
VERSION_KEYS = ("firmware library source part design silicon pdi mode hz limit external "
                "addressBytes words chipMode spiConfig maintenance")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def names():
    inventory = ROOT / "docs/reference/chip-inventory.json"
    rows = json.loads(inventory.read_text(encoding="utf-8"))["rows"]
    return sorted({name for row in rows for name in row.get("case_names", [])})


def command(name):
    if name == "consume-al":
        return name
    return f"case {name}" + (" CONFIRM" if name in MAINTENANCE else "")


def model_profile(part):
    library = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
    return dict(firmware=1, library=library["version"], source="model", part=part,
                design=4660, silicon=22136, pdi=128, mode=3, hz=40000000, limit=40000000,
                external=1, addressBytes=1, words=64, chipMode=0, spiConfig=-1 if part == 9252 else 0)


def fixture_profile(args, count):
    require(args.port and args.case and args.profile and args.part is None,
            "serial needs --port, --case and --profile with the part declared inside")
    target = json.loads(args.profile.read_text(encoding="utf-8"))
    require(isinstance(target, dict) and set(target) == {"fixture", "version", "boot", "first", "generation"},
            "expected fixture reference, version, boot, first and generation")
    require(isinstance(target["fixture"], str) and target["fixture"].strip(), "missing fixture reference")
    for key, low, high in (("boot", 1, 2**64 - 1), ("generation", 0, UINT32),
                           ("first", 1, UINT32 - count + 1)):
        require(type(target[key]) is int and low <= target[key] <= high, f"invalid {key}")
    v = target["version"]
    require(isinstance(v, dict) and set(v) == set(VERSION_KEYS.split())
            and all(type(x) is int for k, x in v.items() if k not in ("library", "source"))
            and v["source"] == "fixture" and isinstance(v["library"], str) and v["library"]
            and 0 < v["firmware"] <= UINT32 and v["part"] in (9252, 9253, 9254)
            and 0 <= v["design"] <= 65535 and 0 <= v["silicon"] <= 65535
            and v["maintenance"] in (0, 1), "incomplete fixture identity")
    require(v["pdi"] == 128 and v["mode"] in (0, 3) and 0 < v["hz"] <= v["limit"] <= UINT32
            and v["hz"] <= 80000000 and v["chipMode"] in range(4)
            and (v["spiConfig"] == -1 and v["chipMode"] != 1 if v["part"] == 9252
                 else v["spiConfig"] in range(8)), "unsupported SPI declaration")
    require(v["external"] == 1 and (v["addressBytes"] == 1 and 64 <= v["words"] <= 1024
                                    or v["addressBytes"] == 2 and 2048 <= v["words"] <= 262144),
            "invalid external EEPROM declaration")
    return dict(**target, port=args.port, baud=115200)


def plan(args):
    name = "startup" if args.case is None else args.case
    require(name in names(), f"unknown case {name!r}")
    require((name in MAINTENANCE) == bool(args.confirm), "maintenance alone needs --confirm CONFIRM")
    cases = [name] if name in {"startup", "probe", "resources"} else ["startup", name]
    commands = ["version", "help"]
    for case in cases:
        commands.extend([command(case), "version"])
    require(1 <= args.timeout_ms <= 60000, "timeout must be 1..60000 ms")
    if args.port is None:
        require(args.profile is None, "--profile requires --port")
        part = args.part or 9252
        exe = args.exe or ROOT / "build" / ("lan925x_cli.exe" if sys.platform == "win32" else "lan925x_cli")
        target = dict(executable=str(exe.absolute()), version=model_profile(part),
                      first=1 + secrets.randbelow(UINT32 - len(commands)), boot=None, generation=5)
    else:
        target = fixture_profile(args, len(commands))
    return dict(**target, timeout_ms=args.timeout_ms, cases=cases, commands=commands)


class SerialLines:
    def __init__(self, port):
        self.port = port

    async def send(self, data):
        require(self.port.write(data) == len(data), "short serial write")

    async def readline(self):
        line = bytearray()
        while len(line) < LINE:
            byte = self.port.read(1)
            if not byte:
                await asyncio.sleep(.001)
                continue
            line.extend(byte)
            if byte == b"\n":
                break
        return bytes(line)


class HostLines:
    def __init__(self, process):
        self.process = process

    async def send(self, data):
        self.process.stdin.write(data)
        await self.process.stdin.drain()

    async def readline(self):
        return await self.process.stdout.readline()


@asynccontextmanager
async def connect(config):
    if "port" in config:
        import serial  # Optional pySerial. Never import or enumerate for offline work.
        with serial.Serial(config["port"], config["baud"], timeout=0,
                           write_timeout=config["timeout_ms"] / 1000) as port:
            yield SerialLines(port)
        return
    child = await asyncio.create_subprocess_exec(
        config["executable"], str(config["version"]["part"]),
        stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE, limit=LINE)
    try:
        yield HostLines(child)
        child.stdin.close()
        require(await asyncio.wait_for(child.stdout.read(1), 2) == b"", "unexpected trailing output")
        require(await asyncio.wait_for(child.wait(), 2) == 0, "console failed")
    finally:
        if child.returncode is None:
            child.kill()
            await asyncio.wait_for(child.wait(), 2)


def fields(line, prefix, keys):
    tokens = line.removeprefix(prefix + " ").split(" ")
    require(line.startswith(prefix + " ") and len(tokens) == len(keys.split()), f"invalid {prefix}")
    result = {}
    for key, token in zip(keys.split(), tokens):
        label, sep, value = token.partition("=")
        require(label == key and sep and value, f"missing {prefix} {key}")
        if key in ("source", "library", "open"):
            result[key] = value
        else:
            require(re.fullmatch(r"-?[0-9]+", value), f"invalid {key}")
            result[key] = int(value)
    return result


class Run:
    def __init__(self, config, lines, record):
        self.config = config
        self.lines = lines
        self.record = record
        self.boot = config["boot"]
        self.generation = config["generation"]
        self.identity = None
        self.number = config["first"] - 1

    async def request(self, text):
        self.number += 1
        index = self.number - self.config["first"]
        require(index < len(self.config["commands"]) and text == self.config["commands"][index],
                "request outside plan")
        wire = f"{self.number} {text}"
        # A request without a verified observation may already have taken effect.
        self.record("request", wire=wire, boot=self.boot, generation=self.generation,
                    firmware=self.config["version"]["firmware"])
        timeout = self.config["timeout_ms"] / 1000
        deadline = time.monotonic() + timeout
        reply = await asyncio.wait_for(self.exchange(wire), timeout)
        require(time.monotonic() < deadline, "late reply")
        return reply

    async def exchange(self, wire):
        await self.lines.send((wire + "\n").encode("ascii"))
        body = []
        for _ in range(64):
            raw = await self.lines.readline()
            require(raw, "missing console output")
            self.record("reply", line=raw.decode("ascii", "backslashreplace"))
            require(len(raw) <= LINE and raw.endswith(b"\n"), "long or truncated line")
            match = re.fullmatch(rb"([0-9]+) ([0-9]+) ([ -~]+)\r?\n", raw)
            require(match and int(match[1]) == self.number, "invalid line or unexpected request number")
            boot = int(match[2])
            if self.boot is None:
                self.boot = boot
            require(0 < boot < 2**64 and boot == self.boot, "unexpected boot identifier")
            payload = match[3].decode("ascii")
            if payload.startswith("end "):
                end = re.fullmatch(r"end ([a-z]+) generation=([0-9]+) calls=([0-9]+)", payload)
                require(end, "invalid terminal")
                return body, end[1], int(end[2]), int(end[3])
            body.append(payload)
        raise ValueError("reply line limit")

    async def local(self, text):
        body, status, generation, calls = await self.request(text)
        require((status, generation, calls) == ("ok", self.generation, 0), f"{text} refused or reset")
        return body

    async def version(self):
        body = await self.local("version")
        require(len(body) == 1, "missing or extra version")
        identity = fields(body[0], "version", VERSION_KEYS)
        self.record("identity", boot=self.boot, version=identity)
        expected = self.config["version"]
        require(identity["maintenance"] in (0, 1) and all(identity[k] == v for k, v in expected.items()),
                "wrong firmware, source or profile")
        require(self.identity is None or self.identity == identity, "version changed")
        self.identity = identity

    async def limits(self):
        body = await self.local("help")
        require(body and body[0].startswith("commands "), "missing commands")
        limits = {}
        for line in body[1:]:
            match = re.fullmatch(r"case ([a-z0-9-]+) effect=([0-5]) max=([0-9]+) us=([0-9]+)", line)
            require(match and match[1] not in limits, "invalid case declaration")
            limits[match[1]] = dict(effect=int(match[2]), max_calls=int(match[3]), budget_us=int(match[4]))
        require(sorted(limits) == names(), "console and inventory disagree")
        for name in self.config["cases"]:
            item = limits[name]
            expected = {"resources": 0, "consume-al": 2, "scratch": 3, "digital-reset": 4,
                        "phy": 5, "eeprom": 5}.get(name, 1)
            require(item["effect"] == expected, "wrong case effect")
            if name in MAINTENANCE:
                require(self.identity["maintenance"], "maintenance disabled")
            if name == "resources":
                require(item["max_calls"] == item["budget_us"] == 0, "unexpected live lookup")
            else:
                require(0 < item["max_calls"] <= UINT32 and 0 < item["budget_us"] <= UINT32,
                        "invalid limits")
            self.record("limits", case=name, **item)
        return limits

    def check_operation(self, name, body, calls, limit):
        operation = fields(body[0], "operation", "code phase offset tx rx native cleanup late effect "
                           "open startGeneration maxCalls")
        progress = fields(body[1], "progress", "esc cmd al claim address command release "
                          "selectorsRestored restore original advance")
        require(operation["code"] == 1 and operation["open"] == "0000000000"
                and operation["native"] == operation["cleanup"] == operation["late"] == 0
                and 0 < operation["tx"] == operation["rx"]
                and operation["startGeneration"] == self.generation
                and 0 < calls <= operation["maxCalls"] == limit["max_calls"],
                "failed operation, open condition or limit mismatch")
        require(progress["advance"] == int(name == "digital-reset"), "wrong generation advance")
        if name == "scratch":
            require(progress["restore"] == 2, "scratch restoration unverified")
        if name == "consume-al":
            require(progress["al"] == 2, "incomplete AL Control read")
        if name in ("phy", "eeprom"):
            require(progress["claim"] == progress["command"] == progress["release"] == 2
                    and (progress["address"] == 2 if name == "eeprom" else progress["selectorsRestored"] == 1),
                    "incomplete managed read or cleanup")
        self.generation = (self.generation + progress["advance"]) & UINT32

    async def execute(self):
        await self.version()
        limits = await self.limits()
        for name in self.config["cases"]:
            body, status, generation, calls = await self.request(command(name))
            number = self.number
            expected = "measured" if "port" in self.config else "simulated"
            cached = name == "resources"
            require(status == ("cached" if cached else expected), f"{name} returned {status}")
            require(len(body) == (1 if cached else 3), "missing or extra case output")
            if cached:
                require(calls == 0, "live access for cached case")
            else:
                self.check_operation(name, body, calls, limits[name])
            require(generation == self.generation, "unexpected generation")
            sample = fields(body[-1], "sample 0", "value windowBytes")
            width = {"clock": 8, "eeprom": 4 if self.identity["part"] == 9252 else 8}.get(name, 0)
            require(sample["windowBytes"] == width and 0 <= sample["value"] < 1 << (8 * (width or 4)),
                    "invalid sample")
            if name == "probe":
                chip = int(str(self.identity["part"]), 16)
                require(sample["value"] == (chip << 16 | self.identity["design"]), "wrong ID_REV")
            await self.version()
            self.record("observation", case=name, request=number, boot=self.boot,
                        firmware=self.identity["firmware"], generation=generation,
                        outcome=status, calls=calls, **sample)
        return status


async def run(config, record):
    async with connect(config) as lines:
        return await Run(config, lines, record).execute()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--list", action="store_true")
    mode.add_argument("--dry-run", action="store_true")
    backend = parser.add_mutually_exclusive_group()
    backend.add_argument("--exe", type=Path, help="host console (default build/lan925x_cli)")
    backend.add_argument("--port", help="explicit serial device for an admitted fixture")
    parser.add_argument("--profile", type=Path, help="expected serial identity JSON")
    parser.add_argument("--part", type=int, choices=(9252, 9253, 9254), help="model part (default 9252)")
    parser.add_argument("--case", help="one named case (model default startup)")
    parser.add_argument("--confirm", choices=["CONFIRM"], help="required for scratch or digital-reset")
    parser.add_argument("--timeout-ms", type=int, default=3000, help="per console request")
    parser.add_argument("--output", type=Path, help="fresh JSONL path (default under bench-local/)")
    args = parser.parse_args(argv)
    if args.list:
        print("\n".join(names()))
        return 0
    if args.dry_run:
        print(json.dumps(plan(args), indent=2))
        return 0
    output = args.output
    if output is None:
        output = ROOT / "bench-local" / f"run-{time.time_ns()}.jsonl"
        output.parent.mkdir(exist_ok=True)
    with output.open("x", encoding="utf-8") as log:
        def record(event, **details):
            row = dict(time=datetime.now(timezone.utc).isoformat(), event=event, **details)
            print(json.dumps(row), file=log, flush=True)

        print(output, flush=True)
        record("start", case=args.case, transport="host" if args.port is None else "serial")
        try:
            config = plan(args)
            record("plan", **config)
            outcome = asyncio.run(run(config, record))
        except (KeyboardInterrupt, asyncio.CancelledError, asyncio.TimeoutError, OSError, ValueError,
                ImportError, RuntimeError) as error:
            detail = str(error) or ("console timeout" if isinstance(error, asyncio.TimeoutError) else "interrupted")
            record("error", kind=type(error).__name__, detail=detail)
            print(f"{type(error).__name__}: {detail}", file=sys.stderr)
            return 1
        record("complete", outcome=outcome)
        print(outcome)
        return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        sys.exit(str(error))
