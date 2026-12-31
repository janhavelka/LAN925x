#!/usr/bin/env python3
"""Plan the HIL campaign offline or run one named case. Default to the SPI model."""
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


def model_profile(part, direct=False):
    require(not direct or part in (9253, 9254), "direct SPI needs LAN9253 or LAN9254")
    library = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
    return dict(firmware=1, library=library["version"], source="model", part=part,
                design=4660, silicon=22136, pdi=130 if direct else 128, mode=3,
                hz=10000000 if direct else 40000000, limit=40000000,
                external=1, addressBytes=1, words=64, chipMode=0, spiConfig=-1 if part == 9252 else 0)


def fixture_profile(args, count):
    require(args.port and args.case and args.profile and args.part is None and not args.direct,
            "serial needs --port, --case and --profile with the part declared inside")

    def unique_fields(pairs):
        obj = dict(pairs)
        require(len(obj) == len(pairs), "duplicate fixture profile field")
        return obj

    target = json.loads(args.profile.read_text(encoding="utf-8"), object_pairs_hook=unique_fields)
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
            and 0 <= v["design"] < 0xFFFF and 0 <= v["silicon"] <= 0xFFFF
            and v["maintenance"] in (0, 1), "incomplete fixture identity")
    direct = v["pdi"] == 130 and v["part"] in (9253, 9254) and 10000000 <= v["hz"] <= 12000000
    require((v["pdi"] == 128 or direct) and v["mode"] in (0, 3) and 0 < v["hz"] <= v["limit"] <= UINT32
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
        target = dict(executable=str(exe.absolute()), version=model_profile(part, args.direct),
                      first=1 + secrets.randbelow(UINT32 - len(commands)), boot=None, generation=5)
    else:
        target = fixture_profile(args, len(commands))
    require(name != "pdi-error" or target["version"]["part"] != 9252,
            "pdi-error skipped: reserved on LAN9252")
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
        config["executable"], str(config["version"]["part"]) + ("-82" if config["version"]["pdi"] == 130 else ""),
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
        if key in ("source", "library", "open", "case"):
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
        require(body[0].endswith(" progress=case,index"), "console lacks case identity")
        limits = {}
        for line in body[1:]:
            match = re.fullmatch(r"case ([a-z0-9-]+) effect=([0-5]) max=([0-9]+) us=([0-9]+)", line)
            require(match and match[1] not in limits, "invalid case declaration")
            limits[match[1]] = dict(effect=int(match[2]), max_calls=int(match[3]), budget_us=int(match[4]))
        require(sorted(limits) == names(), "console and inventory disagree")
        for name in self.config["cases"]:
            item = limits[name]
            # Independent bounds for the selected operation, never a source
            # of names for discovery. An unknown budget cannot authorize startup.
            maximum = {"resources": 0, "probe": 5, "startup": 57, "irq": 3, "timer": 3,
                       "free-run": 1, "field": 4, "link": 20, "events": 8, "clock": 8,
                       "diagnostics": 130, "pdi-error": 130, "consume-al": 4, "scratch": 20,
                       "digital-reset": 7, "phy": 284, "eeprom": 1112}.get(name)
            if self.identity["pdi"] == 130:
                maximum = {"startup": 18, "link": 5, "field": 1, "events": 2, "clock": 2,
                           "diagnostics": 34, "pdi-error": 34, "consume-al": 1, "scratch": 5,
                           "phy": 71, "eeprom": 278}.get(name, maximum)
            effect = {"resources": 0, "consume-al": 2, "scratch": 3, "digital-reset": 4,
                      "phy": 5, "eeprom": 5}.get(name, 1)
            long_case = name in ("diagnostics", "pdi-error", "digital-reset", "phy", "eeprom")
            budget = 0 if name == "resources" else 4000 if long_case else 2000
            require(item["effect"] == effect, "wrong case effect")
            require(item["budget_us"] == budget and item["max_calls"] == maximum, "invalid limits")
            if name in MAINTENANCE:
                require(self.identity["maintenance"], "maintenance disabled")
            self.record("limits", case=name, **item)
        return limits

    def check_transfer(self, name, calls, operation, progress):
        first = self.identity["part"] == 9252
        startup_fields = 12 if first else 13
        direct = self.identity["pdi"] == 130
        stride = 1 if direct else 4  # One FASTREAD or one complete single-poll CSR transaction.
        extra_port = self.identity["chipMode"] >= 2
        if name == "startup":
            valid = 3 <= calls - stride * startup_fields <= 5
        elif name == "probe":
            valid = 3 <= calls <= 5
        elif name == "digital-reset":
            valid = 5 <= calls <= 7
        elif name in ("diagnostics", "pdi-error"):
            fields = (28 if first else 29) + (3 if extra_port else 0)
            valid = calls == 2 + stride * fields
        elif name in ("phy", "eeprom"):
            # One BUSY observation and one idle observation at minimum.
            fixed, polls = (39, 32) if name == "phy" else (21 if first else 22, 256)
            valid = calls % stride == 0 and 2 <= calls // stride - fixed <= polls
        else:
            valid = calls == operation["maxCalls"]
        require(valid, f"invalid {name} exchange count")

        # The operation describes the final public call, just the last
        # readback for scratch. Host words move to the upper window on 82h.
        frames = stride if name == "scratch" else calls
        host = {"probe": (3, 0x50), "digital-reset": (2, 0x74),
                "irq": (8, 0x58), "timer": (8, 0x58), "free-run": (8, 0x9C)}
        if name in host:
            phase, offset = host[name]
            if direct:
                offset += 0x3000
            require(progress["esc"] == progress["cmd"] == -1, "unexpected indirect access")
            writes = int(name == "digital-reset")
        else:
            phase, offset = 7, 0x300  # CsrData
            # Final read target and width, including release verification.
            address, width = {
                "startup": (0xE04, 2), "field": (0x805, 1), "consume-al": (0x120, 2),
                "scratch": (0xFFC, 4), "events": (0x220, 4), "clock": (0x914, 4),
                "link": (0x110, 2), "diagnostics": (0x110, 2), "pdi-error": (0x110, 2),
                "phy": (0x517, 1), "eeprom": (0x501, 1),
            }[name]
            if direct:
                # FASTREAD costs five bytes plus starting lane and valid
                # bytes. Count both split halves and any later status polls.
                diagnostic = 252 if extra_port else 229
                size = {"startup": 92 + (calls - 13) * 7, "field": 7, "consume-al": 7,
                        "scratch": 9, "events": 18, "clock": 18, "link": 41,
                        "diagnostics": diagnostic, "pdi-error": diagnostic,
                        "phy": 297 + (calls - 41) * 7, "eeprom": 171 + (calls - 24) * 9}[name]
                require(progress["esc"] == address and progress["cmd"] == -1 and
                        (operation["phase"], operation["offset"]) == (21, address),
                        "wrong direct target or command")
                require(operation["tx"] == operation["rx"] == size, "inconsistent direct wire totals")
                return
            # Same defined bits as CoreAccess, with BUSY clear.
            cmd = progress["cmd"]
            expected = 0x40000000 | (width << 16) | address
            require(progress["esc"] == address and 0 <= cmd <= UINT32 and (cmd & 0xC007FFFF) == expected,
                    "wrong CSR target or command")
            # Diagnostics also has two direct reads before its CSR commands.
            commands = startup_fields if name == "startup" else frames // 4
            writes = commands + {"phy": 8, "eeprom": 4}.get(name, 0)
        require((operation["phase"], operation["offset"]) == (phase, offset), "wrong terminal register")
        read_bytes = 7 if self.identity["hz"] <= 30000000 else 8 if first else 9
        require(operation["tx"] == operation["rx"] == 7 * writes + read_bytes * (frames - writes),
                "inconsistent wire totals")

    def check_operation(self, name, body, calls, limit, value):
        operation = fields(body[0], "operation", "code phase offset tx rx native cleanup late effect "
                           "open startGeneration maxCalls")
        progress = fields(body[1], "progress", "esc cmd al claim address command release "
                          "selectorsRestored restore original advance case index")
        require(progress["case"] == name and progress["index"] == 0, "wrong case or index")
        require(operation["code"] == operation["effect"] == 1 and operation["open"] == "0000000000"
                and operation["native"] == operation["cleanup"] == operation["late"] == 0
                and operation["startGeneration"] == self.generation
                and 0 < calls <= operation["maxCalls"] == limit["max_calls"],
                "failed operation, open condition or limit mismatch")
        self.check_transfer(name, calls, operation, progress)
        # A successful reply must account for every reported effect, including
        # the clock latch. A possible effect (1) is not completion (2).
        effects = dict(al=0, claim=0, address=0, command=0, release=0, selectorsRestored=0,
                       restore=0, original=-1, advance=0)
        if name == "scratch":
            effects.update(restore=2, original=UINT32 ^ value)
        elif name == "consume-al":
            effects.update(al=2)
        elif name == "clock":
            effects.update(command=2)
        elif name in ("phy", "eeprom"):
            effects.update(claim=2, command=2, release=2,
                           address=2 if name == "eeprom" else 0, selectorsRestored=int(name == "phy"))
        elif name == "digital-reset":
            effects.update(advance=1)
        require(all(progress[k] == v for k, v in effects.items()), f"incomplete or inconsistent {name} progress")
        self.generation = (self.generation + progress["advance"]) & UINT32

    def check_sample(self, name, line):
        sample = fields(line, "sample 0", "value windowBytes")
        value = sample["value"]
        part = self.identity["part"]
        window = {"clock": 8, "eeprom": 4 if part == 9252 else 8}.get(name, 0)
        width = {"field": 1, "pdi-error": 1, "timer": 2, "link": 2, "startup": 2,
                 "consume-al": 2, "phy": 2}.get(name, window or 4)
        require(sample["windowBytes"] == window and 0 <= value < 1 << (8 * width), "invalid sample")
        if name == "resources":
            require(value == (4096 if part == 9252 else 8192), "wrong RAM capacity")
        elif name == "probe":
            chip = int(str(part), 16)
            require(value == (chip << 16 | self.identity["design"]), "wrong ID_REV")
        elif name == "startup":
            # Match StartupRecipe's EEPROM status check, including the address strap.
            expected = 0x80 if self.identity["addressBytes"] == 2 else 0
            require(value & 0x98A0 == expected, "inconsistent EEPROM status")
        elif name == "irq":
            # readCheckedWord rejects all ones for INT_STS. FREE_RUN can wrap.
            require(value != UINT32, "floating interrupt status")
        elif name == "link":
            # readLink applies the passive field mask before checking readiness.
            require(value & ~0x3F77 == 0, "unmasked DL status")
            require(value & 1, "PDI not operational")
        elif name == "field":
            # readField returns SM Status after masking reserved bit 2.
            require(value & 0x04 == 0, "unmasked SM status")
        elif name == "digital-reset":
            require(value != UINT32 and value & (1 << 27), "missing READY after reset")
        return sample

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
            sample = self.check_sample(name, body[-1])
            if cached:
                require(calls == 0, "live access for cached case")
            else:
                self.check_operation(name, body, calls, limits[name], sample["value"])
            require(generation == self.generation, "unexpected generation")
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
    mode.add_argument("--campaign", choices=("sample", "prepare", "simulate", "issue", "replay",
                                            "rehearse", "freeze", "verify", "attend", "equipment-plan", "equipment-import",
                                            "operator"),
                      help="prepare, rehearse, freeze or review campaign records")
    parser.add_argument("--workspace", type=Path, help="private campaign directory")
    parser.add_argument("--variant", help="profile for campaign sample or single-profile rehearsal")
    parser.add_argument("--request", type=int, help="frozen request number for an equipment command")
    parser.add_argument("--equipment", action="store_true", help="bind issued request to equipment exports")
    parser.add_argument("--step", choices=("status", "admit", "run", "measure", "collect", "review", "pause", "resume", "finish"),
                        help="guided operator step")
    parser.add_argument("--reviewer", help="independent reviewer for the restored boundary")
    parser.add_argument("--artifacts", type=Path, help="verified firmware catalogue for campaign freeze or verification")
    parser.add_argument("--synthetic", action="store_true", help="freeze fake fixtures for rehearsal only")
    parser.add_argument("--bundle", type=Path, help="reviewed manifest for attended campaign")
    parser.add_argument("--bundle-digest", help="reviewed manifest seal from the handoff")
    parser.add_argument("--live", action="store_true", help="explicit attended request issuance")
    attended = parser.add_mutually_exclusive_group()
    attended.add_argument("--finish", action="store_true", help="close and review the attended profile")
    attended.add_argument("--inspect", action="store_true", help="show the next authorization without issuing")
    mode.add_argument("--campaign-plan", action="store_true",
                      help="validate and list all HIL cases offline, without opening a device")
    mode.add_argument("--list", action="store_true")
    mode.add_argument("--dry-run", action="store_true")
    backend = parser.add_mutually_exclusive_group()
    backend.add_argument("--exe", type=Path, help="host console (default build/lan925x_cli)")
    backend.add_argument("--port", help="explicit serial device for an admitted fixture")
    parser.add_argument("--profile", type=Path, help="expected serial identity JSON")
    parser.add_argument("--part", type=int, choices=(9252, 9253, 9254), help="model part (default 9252)")
    parser.add_argument("--direct", action="store_true", help="select the 10 MHz 82h model")
    parser.add_argument("--case", help="one named case (model default startup)")
    parser.add_argument("--confirm", choices=["CONFIRM"], help="required for scratch or digital-reset")
    parser.add_argument("--timeout-ms", type=int, default=3000, help="per console request")
    parser.add_argument("--output", type=Path, help="fresh JSONL path (default under bench-local/)")
    argv = sys.argv[1:] if argv is None else argv
    args = parser.parse_args(argv)
    if args.campaign:
        flags = {"--campaign": args.campaign, "--workspace": args.workspace}
        if args.campaign in ("sample", "rehearse") and args.variant:
            flags["--variant"] = args.variant
        if args.campaign in ("freeze", "verify"):
            flags["--artifacts"] = args.artifacts
        if args.campaign == "freeze" and args.synthetic:
            flags["--synthetic"] = True
        if args.campaign == "verify":
            flags["--bundle-digest"] = args.bundle_digest
        if args.campaign in ("equipment-plan", "equipment-import"):
            flags["--request"] = args.request
        if args.campaign == "operator":
            flags.update({"--step": args.step, "--bundle": args.bundle, "--bundle-digest": args.bundle_digest})
            if args.step == "run":
                flags["--live"] = args.live
                if args.port:
                    flags["--port"] = args.port
            if args.step == "review":
                flags["--reviewer"] = args.reviewer
        if args.equipment and args.campaign in ("issue", "attend") and not args.finish:
            flags["--equipment"] = True
        if args.campaign == "attend":
            flags.update({"--bundle": args.bundle, "--bundle-digest": args.bundle_digest, "--live": args.live})
            if args.finish:
                flags["--finish"] = True
            if args.inspect:
                flags["--inspect"] = True
            if args.port and not (args.finish or args.inspect):
                flags["--port"] = args.port
        if (not all(flags.values()) or len(argv) != sum(1 if v is True else 2 for v in flags.values())
                or any(argv.count(key) != 1 for key in flags)):
            parser.error("invalid campaign arguments; attend requires --live, --bundle and --bundle-digest")
        try:
            if args.campaign in ("rehearse", "freeze", "verify", "attend"):
                from campaign_bundle import attend, freeze_campaign, rehearse, verify_campaign
                if args.campaign == "rehearse":
                    rehearse(args.workspace, args.variant)
                elif args.campaign == "freeze":
                    freeze_campaign(args.workspace, args.artifacts, synthetic=args.synthetic)
                elif args.campaign == "verify":
                    verify_campaign(args.workspace, args.artifacts, args.bundle_digest)
                else:
                    attend(args.workspace, args.bundle, args.bundle_digest, args.finish, args.inspect,
                           endpoint=args.port, equipment=args.equipment)
            elif args.campaign == "operator":
                from campaign_operator import command as operator_command
                operator_command(args.workspace, args.bundle, args.bundle_digest, args.step,
                                 endpoint=args.port, reviewer=args.reviewer)
            elif args.campaign in ("equipment-plan", "equipment-import"):
                from campaign_bundle import prepared, recipe_plan
                from campaign_equipment import contract, import_trial
                from campaign_fixture import workspace
                directory = workspace(args.workspace)
                cases = recipe_plan()
                bundle = prepared(directory, cases)
                if args.campaign == "equipment-plan":
                    print(json.dumps(contract(bundle, args.request), indent=2))
                else:
                    import_trial(directory, bundle, args.request, cases)
                    print("Equipment capture compared offline")
            else:
                from campaign import campaign
                campaign(args.campaign, args.workspace, args.variant, equipment=args.equipment)
        except KeyboardInterrupt:
            print("Campaign interrupted", file=sys.stderr)
            return 1
        except (OSError, ValueError, KeyError, IndexError, TypeError, RecursionError) as error:
            print(f"Campaign refused: {error}", file=sys.stderr)
            return 1
        return 0
    if any((args.workspace, args.variant, args.artifacts, args.synthetic, args.bundle, args.bundle_digest, args.live,
                args.finish, args.inspect, args.request is not None, args.equipment, args.step, args.reviewer)):
        parser.error("campaign options require --campaign")
    if args.campaign_plan:
        if len(argv) != 1:
            parser.error("--campaign-plan takes no other options")
        try:
            from campaign import plan as campaign_plan, VARIANTS
            from campaign_bundle import BASELINES
            print(json.dumps(dict(**campaign_plan(), compatibility_profiles=list(BASELINES),
                                  optional_profiles=list(VARIANTS)), indent=2))
        except (OSError, KeyError, TypeError, ValueError) as error:
            parser.error(f"Cannot plan the campaign: {error}")
        return 0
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
