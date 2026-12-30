"""Exercise the CLI and replay corrupt or lost replies without opening any port."""
import asyncio
from contextlib import asynccontextmanager, redirect_stderr, redirect_stdout
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch, Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import lan925x_hil as hil


def transcript(commands, scenario="normal", part="9252"):
    wire = "".join(f"{n} {cmd}\n" for n, cmd in enumerate(commands, 1))
    result = subprocess.run([EXE, part, scenario], input=wire.encode(), capture_output=True,
                            timeout=5, check=True)
    return result.stdout.splitlines(keepends=True)


class Replay:
    def __init__(self, replies, lost=None):
        self.replies = iter(replies)
        self.sent = []
        self.lost = lost

    async def send(self, data):
        self.sent.append(data.decode().rstrip())

    async def readline(self):
        line = next(self.replies, b"")
        if not line and self.lost == "interrupt":
            raise KeyboardInterrupt
        if not line and self.lost == "timeout":
            await asyncio.sleep(10)
        return line

    @asynccontextmanager
    async def connect(self, config):
        yield self


class Campaign(unittest.TestCase):
    def test_workspace_replay(self):
        with tempfile.TemporaryDirectory() as work, patch.object(hil, "run", side_effect=AssertionError), \
                redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            def invoke(mode, *args):
                return hil.main(["--campaign", mode, "--workspace", work, *args])
            with self.assertRaises(SystemExit):
                invoke("prepare", "--port", "unused")
            for mode in ("sample", "prepare", "simulate"):
                self.assertEqual(invoke(mode), 0)
            path = Path(work)
            summary = path / "summary.json"
            original = summary.read_bytes()
            self.assertEqual(json.loads(original)["baseline"], "simulated")
            summary.rename(path / "model.json")
            self.assertEqual(invoke("replay"), 0)
            self.assertEqual(summary.read_bytes(), original)
            self.assertEqual(invoke("simulate"), 1)
            summary.rename(path / "replay.json")
            raw = path / "private.jsonl"
            records = raw.read_text().splitlines(keepends=True)
            raw.write_text("".join(records[:3] + records[2:]))
            self.assertEqual(invoke("replay"), 1)
            self.assertEqual(json.loads(summary.read_bytes())["first_failure"], 1)

    def test_plan_never_runs_a_fixture(self):
        output = io.StringIO()
        with patch.object(hil, "run", side_effect=AssertionError), redirect_stdout(output):
            self.assertEqual(hil.main(["--campaign-plan"]), 0)
        plan = json.loads(output.getvalue())
        self.assertEqual(plan["mode"], "offline-plan")
        self.assertEqual(plan["campaign"], "94_hil-campaign.md")
        self.assertEqual([case["id"] for case in plan["cases"]], list(range(65, 86)))
        self.assertEqual([case["prepare"] for case in plan["cases"]], [86] * 10 + [87] * 11)
        self.assertEqual(len({case["output"] for case in plan["cases"]}), 21)

    def test_reject_plan_mixed_with_execution(self):
        for args in (["--port", "COM1"], ["--output", "unused.jsonl"], ["--dry-run"]):
            with self.subTest(args=args), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                hil.main(["--campaign-plan", *args])


@unittest.skipUnless(__name__ == "__main__", "CTest supplies the console")
class Runner(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.work = Path(work.name)
        self.serial = 0

    def invoke(self, *args, success=False):
        self.serial += 1
        path = self.work / f"{self.serial}.jsonl"
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            code = hil.main([*args, "--output", str(path)])
        rows = [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines()]
        self.assertEqual(code, 0 if success else 1, rows[-2:])
        self.assertEqual(rows[-1]["event"], "complete" if success else "error")
        self.assertEqual(sum(r["event"] == "complete" for r in rows), int(success))
        return rows

    def replay(self, replies, *args, lost=None):
        source = Replay(replies, lost)
        with patch.object(hil, "connect", source.connect), patch.object(hil.secrets, "randbelow", return_value=0):
            rows = self.invoke(*args)
        self.assertEqual(source.sent, [r["wire"] for r in rows if r["event"] == "request"])
        return source.sent, rows

    def test_script(self):
        output = self.work / "one.jsonl"
        command = [sys.executable, hil.__file__, "--exe", EXE, "--output", str(output)]
        first = subprocess.run(command, capture_output=True, timeout=10, check=True)
        self.assertIn(b"simulated", first.stdout)
        original = output.read_bytes()
        self.assertNotEqual(subprocess.run(command, capture_output=True, timeout=5).returncode, 0)
        self.assertEqual(original, output.read_bytes())

    def test_offline(self):
        with patch.object(hil, "connect", side_effect=AssertionError), redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(["--list", "--port", "unused"]), 0)
            self.assertEqual(sorted(out.getvalue().splitlines()), hil.names())
            with redirect_stdout(io.StringIO()) as plan:
                self.assertEqual(hil.main(["--dry-run", "--exe", "missing", "--case", "consume-al"]), 0)
                self.assertEqual(json.loads(plan.getvalue())["commands"],
                                 ["version", "help", "case startup", "version", "consume-al", "version"])
            for args in (["--case", "unlisted"], ["--case", ""], ["--case", "scratch"], ["--case", "digital-reset"],
                         ["--port", "unused"], ["--timeout-ms", "0"]):
                rows = self.invoke(*args)
                self.assertEqual([r["event"] for r in rows], ["start", "error"])

    def test_all_cases(self):
        profiles = [(9252, False), (9253, False), (9254, False)]
        if DIRECT:
            profiles.extend([(9253, True), (9254, True)])
        for part, direct in profiles:
            for name in hil.names():
                with self.subTest(part=part, direct=direct, case=name):
                    maintenance = name in ("scratch", "digital-reset")
                    skipped = part == 9252 and name == "pdi-error"
                    disabled = maintenance and not MAINTENANCE
                    extra = ["--confirm", "CONFIRM"] if maintenance else []
                    if direct:
                        extra.append("--direct")
                    rows = self.invoke("--exe", EXE, "--part", str(part), "--case", name, *extra,
                                       success=not (disabled or skipped))
                    if skipped:
                        self.assertIn("skipped", rows[-1]["detail"])
                        self.assertFalse(any(r["event"] == "request" for r in rows))
                        continue
                    plan = rows[1]
                    requests = [r for r in rows if r["event"] == "request"]
                    self.assertEqual([r["wire"] for r in requests],
                                     [f"{i} {cmd}" for i, cmd in enumerate(plan["commands"], plan["first"])]
                                     [:len(requests)])
                    identities = [r for r in rows if r["event"] == "identity"]
                    boot = identities[0]["boot"]
                    for r in identities:
                        self.assertEqual((r["boot"], r["version"]["part"], r["version"]["firmware"],
                                          r["version"]["source"]), (boot, part, 1, "model"))
                    for r in requests[1:]:
                        self.assertEqual((r["boot"], r["firmware"]), (boot, 1))
                    if disabled:
                        self.assertEqual(len(requests), 2)
                        self.assertIn("disabled", rows[-1]["detail"])
                    else:
                        self.assertEqual(len(requests), len(plan["commands"]))
                        self.assertEqual(rows[-1]["outcome"], "cached" if name == "resources" else "simulated")
                        self.assertEqual(rows[-2]["case"], name)
                        self.assertEqual(rows[-2]["request"], int(requests[-2]["wire"].split()[0]))
                        self.assertEqual((rows[-2]["firmware"], rows[-2]["boot"]), (1, boot))
                        if name == "eeprom":
                            self.assertEqual(rows[-2]["value"], 0x03020100 if part == 9252 else 0x0706050403020100)
                        if name == "digital-reset":
                            self.assertEqual(requests[-1]["generation"], 6)

    def test_direct(self):
        rows = self.invoke("--direct", "--part", "9252")
        self.assertEqual([r["event"] for r in rows], ["start", "error"])
        for part in (["9252-82"] if DIRECT else ["9252-82", "9253-82", "9254-82"]):
            result = subprocess.run([EXE, part], input=b"1 validate\n", capture_output=True, timeout=5)
            self.assertEqual((result.returncode, result.stdout), (2, b""))
        if not DIRECT:
            return
        commands = ["version", "help", "case startup", "version", "case events", "version"]
        lines = transcript(commands, part="9254-82")
        for old, new in [(b"pdi=130", b"pdi=128"), (b"max=18 ", b"max=57 "),
                         (b"phase=21 offset=544", b"phase=7 offset=768"),
                         (b"esc=544 cmd=-1", b"esc=544 cmd=1074004512"),
                         (b"tx=18 rx=18", b"tx=16 rx=16")]:
            altered = [line.replace(old, new) for line in lines]
            self.assertNotEqual(altered, lines)
            sent, _ = self.replay(altered, "--part", "9254", "--direct", "--case", "events")
            self.assertLess(len(sent), len(commands))

    def test_identical_version_reordered(self):
        lines = transcript(["version", "help", "case resources", "version"])
        self.assertEqual(lines[0].split(b" ", 1)[1], lines[-2].split(b" ", 1)[1])
        for swapped in (lines[-2:] + lines[2:-2] + lines[:2], lines[:-2] + lines[:2],
                        lines[:-1] + [lines[1]]):
            sent, rows = self.replay(swapped, "--case", "resources")
            self.assertIn("request number", rows[-1]["detail"])
            self.assertIn(len(sent), (1, 4))
            self.assertFalse(any(row["event"] == "observation" for row in rows))

    def test_identical_case(self):
        lines = transcript(["version", "help", "case resources", "case resources"])
        self.assertEqual(lines[-4].split(b" ", 1)[1], lines[-2].split(b" ", 1)[1])
        for reply in (lines[-2:], [lines[-4], lines[-1]], lines[-4:-2] + lines[-4:-2]):
            sent, rows = self.replay(lines[:-4] + reply, "--case", "resources")
            self.assertIn("request number", rows[-1]["detail"])
            self.assertEqual(sent.count("3 case resources"), 1)

    def test_corrupt_startup(self):
        lines = transcript(["version", "help", "case startup", "version"])
        boot = lines[0].split()[1]
        for index, old, new in (
                (0, b"part=9252", b"part=9253"), (0, b"firmware=1", b"firmware=4"),
                (0, b"source=model", b"source=fixture"), (0, b"external=1", b"external=0"),
                (-2, b"firmware=1", b"firmware=2"), (-2, b"design=4660", b"design=0"),
                (-4, boot, b"7"), (-3, boot, b"7"), (-1, boot, b"7"),
                (-3, b"generation=5", b"generation=6"), (-3, b"simulated", b"measured"),
                (-3, b"simulated", b"unknown"), (-3, b"calls=52", b"calls=58"),
                (-6, b"open=0000000000", b"open=0100000000"), (-4, b"sample 0", b"sample 1"),
                (-6, b"native=0", b"native=-4"), (-6, b"startGeneration=5", b"startGeneration=4")):
            with self.subTest(index=index, old=old):
                corrupt = lines.copy()
                self.assertIn(old, lines[index])
                corrupt[index] = lines[index].replace(old, new)
                sent, rows = self.replay(corrupt)
                self.assertEqual(rows[1]["version"]["firmware"], 1)
                self.assertEqual(rows[1]["version"]["part"], 9252)
                self.assertEqual(rows[1]["version"]["source"], "model")
                self.assertFalse(any(row["event"] == "observation" for row in rows))
                if not index:
                    self.assertEqual(sent, ["1 version"])
        for bad in ([], lines[:-1], lines[:-4] + lines[-3:], lines[:-1] + [lines[-1].rstrip()],
                    lines[:-2] + [lines[-1], lines[-2]], [b"x" * 385 + b"\n"]):
            self.replay(bad)

    def test_inconsistent_observations(self):
        probe = transcript(["version", "help", "case probe", "version"])
        probe[-4] = probe[-4].replace(b"value=2454852148", b"value=2454917684")
        _, rows = self.replay(probe, "--case", "probe")
        self.assertIn("wrong ID_REV", rows[-1]["detail"])
        for name, old, new in (("consume-al", b"al=2", b"al=0"), ("eeprom", b"release=2", b"release=1"),
                               ("phy", b"selectorsRestored=1", b"selectorsRestored=0")):
            cmd = name if name == "consume-al" else f"case {name}"
            lines = transcript(["version", "help", "case startup", "version", cmd, "version"])
            self.assertIn(old, lines[-5])
            lines[-5] = lines[-5].replace(old, new)
            sent, rows = self.replay(lines, "--case", name)
            self.assertEqual(sent[-1], "5 " + cmd)
            self.assertIn("incomplete", rows[-1]["detail"])

    def test_skipped_case(self):
        # Diagnostics has the same advertised limits as pdi-error, reserved on 52.
        commands = ["version", "help", "case startup", "version"]
        lines = transcript(commands + ["case diagnostics", "version"])
        sent, rows = self.replay(lines, "--case", "pdi-error")
        self.assertEqual(sent, [])
        self.assertIn("skipped", rows[-1]["detail"])
        # Even a supported name must fail if the console returns a skip.
        lines = transcript(commands + ["case pdi-error"])
        sent, rows = self.replay(lines, "--case", "diagnostics")
        self.assertEqual(sent[-1], "5 case diagnostics")
        self.assertIn("returned skipped", rows[-1]["detail"])

    def test_case_contract(self):
        corruptions = [
            ("resources", b"value=4096", b"value=8192"),
            ("startup", b"value=0 ", b"value=32768 "),
            ("startup", b"value=0 ", b"value=128 "),
            ("startup", b"late=0 effect=1", b"late=0 effect=0"),
            ("startup", b"calls=52", b"calls=1"),
            ("irq", b"value=1073741824 ", b"value=4294967295 "),  # floating INT_STS
            ("timer", b"value=65535 ", b"value=65536 "),
            ("consume-al", b"value=1 ", b"value=65536 "),
            ("field", b"value=48 ", b"value=256 "),
            ("field", b"value=48 ", b"value=52 "),  # SmStatus bit 2 is masked out
            ("link", b"value=1 ", b"value=0 "),  # PDI not operational
            ("link", b"value=1 ", b"value=16 "),  # physical link alone is insufficient
            ("link", b"value=1 ", b"value=9 "),  # ready, but bit 3 was not masked
            ("phy", b"value=7 ", b"value=65536 "),
            ("clock", b"command=2", b"command=1"),
            ("clock", b"al=0", b"al=2"),
            ("consume-al", b"esc=288 cmd=1073873184", b"esc=2053 cmd=1073809413"),
            ("consume-al", b"cmd=1073873184", b"cmd=3221356832"),  # BUSY still set
            ("consume-al", b"tx=31 rx=31", b"tx=28 rx=28"),  # READ totals on a FASTREAD profile
            ("field", b"esc=2053", b"esc=2061"),
            ("events", b"phase=7 offset=768", b"phase=6 offset=772"),
            ("eeprom", b"esc=1281", b"esc=1280"),
            ("phy", b"cmd=1073808663", b"cmd=-1"),
        ]
        if MAINTENANCE:
            corruptions.extend([
                ("scratch", b"original=165", b"original=-1"),
                ("scratch", b"value=4294967130", b"value=165"),
                ("scratch", b"restore=2", b"restore=1"),
                ("scratch", b"esc=4092", b"esc=4096"),
                ("digital-reset", b"value=134217732", b"value=0"),
            ])
        for name, old, new in corruptions:
            with self.subTest(case=name, field=old):
                commands = ["version", "help"]
                if name not in ("resources", "startup"):
                    commands += ["case startup", "version"]
                extra = ["--confirm", "CONFIRM"] if name in ("scratch", "digital-reset") else []
                cmd = name if name == "consume-al" else f"case {name}" + (" CONFIRM" if extra else "")
                lines = transcript(commands + [cmd, "version"])
                prefix = f"{len(commands) + 1} ".encode()
                bad = [line.replace(old, new) if line.startswith(prefix) else line for line in lines]
                self.assertNotEqual(bad, lines)
                sent, rows = self.replay(bad, "--case", name, *extra)
                self.assertEqual(sent[-1], prefix.decode() + cmd)
                self.assertFalse(any(r["event"] == "observation" and r["case"] == name for r in rows))

    def test_status_boundaries(self):
        runner = hil.Run(dict(boot=1, generation=5, first=1), None, None)
        for part in (9252, 9253, 9254):
            runner.identity = hil.model_profile(part)
            for name, value in (("link", 0x3F77), ("field", 0xFB), ("irq", 0),
                                ("timer", 0xFFFF), ("free-run", 0xFFFFFFFF)):
                with self.subTest(part=part, case=name):
                    sample = runner.check_sample(name, f"sample 0 value={value} windowBytes=0")
                    self.assertEqual(sample["value"], value)
            for bit in (3, 7, 14, 15):
                with self.subTest(part=part, bit=bit), self.assertRaises(ValueError):
                    runner.check_sample("link", f"sample 0 value={1 | (1 << bit)} windowBytes=0")

    def test_substituted_case(self):
        prefix = ["version", "help", "case startup", "version"]
        for requested, returned in (("irq", "case timer"), ("field", "field 1"),
                                    ("phy", "phy 1"), ("eeprom", "eeprom 60")):
            with self.subTest(case=requested):
                lines = transcript(prefix + [returned, "version"])
                sent, rows = self.replay(lines, "--case", requested)
                self.assertEqual(sent[-1], "5 case " + requested)
                self.assertIn("case or index", rows[-1]["detail"])
                self.assertEqual([r["case"] for r in rows if r["event"] == "observation"], ["startup"])

    def test_short_consume(self):
        lines = transcript(["version", "help", "case startup", "version", "consume-al", "version"])
        lines[-6] = lines[-6].replace(b"tx=31 rx=31", b"tx=9 rx=9")
        lines[-3] = lines[-3].replace(b"calls=4", b"calls=1")
        sent, rows = self.replay(lines, "--case", "consume-al")
        self.assertEqual(sent[-1], "5 consume-al")
        self.assertIn("exchange", rows[-1]["detail"])

    def test_profile_counts(self):
        # A three-port LAN9253 at 20 MHz uses seven bytes in both directions
        # for every exchange. Include the last allowed status poll in each loop.
        runner = hil.Run(dict(boot=1, generation=5, first=1), None, None)
        runner.identity = dict(hil.model_profile(9253), chipMode=2, hz=20000000)
        for name, calls, command in (("diagnostics", 130, 0x40020110), ("phy", 284, 0x40010517),
                                     ("eeprom", 1112, 0x40010501), ("startup", 57, 0x40020E04)):
            with self.subTest(case=name):
                progress = dict(esc=command & 0xFFFF, cmd=command)
                op = dict(phase=7, offset=0x300, tx=calls * 7, rx=calls * 7)
                runner.check_transfer(name, calls, op, progress)
                op.update(tx=(calls + 1) * 7, rx=(calls + 1) * 7)
                with self.assertRaisesRegex(ValueError, "exchange"):
                    runner.check_transfer(name, calls + 1, op, progress)

        runner.identity = dict(hil.model_profile(9253, True), chipMode=2)
        for name, calls, address, size in (("diagnostics", 34, 0x110, 252), ("startup", 18, 0xE04, 127),
                                           ("phy", 71, 0x517, 507), ("eeprom", 278, 0x501, 2457)):
            with self.subTest(case=name, direct=True):
                progress = dict(esc=address, cmd=-1)
                op = dict(phase=21, offset=address, tx=size, rx=size)
                runner.check_transfer(name, calls, op, progress)
                with self.assertRaisesRegex(ValueError, "exchange"):
                    runner.check_transfer(name, calls + 1, op, progress)

    def test_invalid_limits_before_startup(self):
        lines = transcript(["version", "help", "case startup", "version", "consume-al", "version"])
        for old, new in [(b"startup effect=1 max=57 us=2000", b"startup effect=1 max=57 us=20000000"),
                         (b"consume-al effect=2 max=4", b"consume-al effect=2 max=40")]:
            with self.subTest(limit=new):
                sent, _ = self.replay([line.replace(old, new) for line in lines], "--case", "consume-al")
                self.assertEqual(sent, ["1 version", "2 help"])
        lines = transcript(["version", "help", "case startup", "version", "case events", "version"])
        bad = [line.replace(b"events effect=1 max=8 ", b"events effect=1 max=20 ")
               .replace(b"maxCalls=8", b"maxCalls=20") for line in lines]
        sent, _ = self.replay(bad, "--case", "events")
        self.assertEqual(sent, ["1 version", "2 help"])
        old_console = [line.replace(b" progress=case,index", b"") for line in lines]
        sent, rows = self.replay(old_console, "--case", "events")
        self.assertEqual(sent, ["1 version", "2 help"])
        self.assertIn("case identity", rows[-1]["detail"])

    def test_console_failures(self):
        for scenario, detail in [("release", "cleanup=-6"), ("late", "open=0010010000"),
                                 ("busy", "reason busy"), ("unwired", "reason pins")]:
            sent, rows = self.replay(transcript(["version", "help", "case startup"], scenario),
                                     "--case", "consume-al")
            self.assertIn(detail, "".join(r.get("line", "") for r in rows))
            self.assertEqual(sent, ["1 version", "2 help", "3 case startup"])

    def test_lost_after_execution(self):
        for name, effect in [("consume-al", b"al=2"), ("scratch", b"restore=2"), ("digital-reset", b"advance=1")]:
            maintenance = name != "consume-al"
            cmd = f"case {name} CONFIRM" if maintenance else name
            commands = ["version", "help", "case startup", "version", cmd]
            lines = transcript(commands)
            before = [line for line in lines if not line.startswith(b"5 ")]
            if MAINTENANCE or not maintenance:
                self.assertIn(effect, b"".join(lines[len(before):]))
                self.assertIn(b"end simulated", lines[-1])
            else:
                # Replay a maintenance-capable declaration to test the default CI build too.
                before = [line.replace(b"maintenance=0", b"maintenance=1") for line in before]
            extra = ["--confirm", "CONFIRM"] if maintenance else []
            for fault in ("interrupt", "timeout", "eof"):
                with self.subTest(case=name, fault=fault):
                    sent, rows = self.replay(before, "--case", name, *extra, "--timeout-ms", "100", lost=fault)
                    self.assertEqual(sent, [f"{n} {cmd}" for n, cmd in enumerate(commands, 1)])
                    self.assertEqual(rows[-2]["wire"], f"5 {cmd}")
                    self.assertEqual(rows[-1]["kind"], {"interrupt": "KeyboardInterrupt",
                                     "timeout": "TimeoutError", "eof": "ValueError"}[fault])
            if MAINTENANCE or not maintenance:
                # The effect completed, but the firmware check after it did not.
                full = transcript(commands + ["version"])
                full[-2] = full[-2].replace(b"firmware=1 ", b"firmware=2 ")
                sent, rows = self.replay(full, "--case", name, *extra)
                self.assertEqual(sent, [f"{n} {cmd}" for n, cmd in enumerate(commands + ["version"], 1)])
                self.assertIn("wrong firmware", rows[-1]["detail"])
                self.assertEqual([r["case"] for r in rows if r["event"] == "observation"], ["startup"])

    def test_serial_profile_refusals(self):
        version = dict(hil.model_profile(9252), source="fixture", maintenance=0, firmware=32)
        profile = dict(boot=1, version=version, generation=5, first=1, fixture="test")
        path = self.work / "profile.json"
        args = ["--port", "stub", "--profile", str(path), "--case", "consume-al"]
        with patch.object(hil, "connect", side_effect=AssertionError):
            for change in (dict(design=65535), dict(source="model"), dict(pdi=130), dict(chipMode=1),
                           dict(words=2048), dict(hz=40000001), dict(external=0)):
                with self.subTest(change=change):
                    target = dict(profile, version=dict(version, **change))
                    path.write_text(json.dumps(target), encoding="utf-8")
                    self.assertEqual([r["event"] for r in self.invoke(*args)], ["start", "error"])
            direct = dict(hil.model_profile(9254, True), source="fixture", maintenance=0, firmware=32)
            for hz in (9999999, 10000000, 12000000, 12000001):
                path.write_text(json.dumps(dict(profile, version=dict(direct, hz=hz))), encoding="utf-8")
                if hz in (10000000, 12000000):
                    with redirect_stdout(io.StringIO()):
                        self.assertEqual(hil.main(["--dry-run", *args]), 0)
                    self.assertEqual([r["event"] for r in self.invoke(*args, "--direct")], ["start", "error"])
                else:
                    self.assertEqual([r["event"] for r in self.invoke(*args)], ["start", "error"])
            for bad in (json.dumps(dict(profile, first=2**32-5)),
                        json.dumps(profile).replace('"firmware":', '"firmware": 9, "firmware":')):
                path.write_text(bad, encoding="utf-8")
                self.assertEqual([r["event"] for r in self.invoke(*args)], ["start", "error"])

    def test_serial_is_explicit(self):
        lines = transcript(["version", "help", "case startup", "version"])
        version = dict(hil.model_profile(9252), source="fixture", maintenance=int(MAINTENANCE), firmware=32)
        profile = dict(boot=int(lines[0].split()[1]), version=version, generation=5, first=1, fixture="test")
        path = self.work / "profile.json"
        path.write_text(json.dumps(profile), encoding="utf-8")
        args = ["--port", "stub", "--profile", str(path), "--case", "startup"]
        fake = Mock()
        with patch.dict(sys.modules, serial=fake):
            with redirect_stdout(io.StringIO()):
                self.assertEqual(hil.main([*args, "--dry-run"]), 0)
            fake.Serial.assert_not_called()
            for model in (True, False):
                data = b"".join(lines)
                if not model:
                    data = data.replace(b"source=model", b"source=fixture").replace(b"firmware=1 ", b"firmware=32 ")
                port = fake.Serial.return_value = io.BytesIO(data)
                with patch.object(port, "write", side_effect=len) as write:
                    rows = self.invoke(*args)
                    self.assertIn("wrong firmware" if model else "returned simulated", rows[-1]["detail"])
                    self.assertEqual(write.call_count, 1 if model else 3)
                fake.Serial.assert_called_with("stub", 115200, timeout=0, write_timeout=3)
            # A cached success on the byte-stream adapter remains cached.
            cached = transcript(["version", "help", "case resources", "version"])
            profile["boot"] = int(cached[0].split()[1])
            data = b"".join(cached).replace(b"source=model", b"source=fixture").replace(b"firmware=1 ", b"firmware=32 ")
            for delta in (0, 1):
                path.write_text(json.dumps(dict(profile, boot=profile["boot"] + delta)), encoding="utf-8")
                port = fake.Serial.return_value = io.BytesIO(data.replace(b"\n", b"\r\n"))
                with patch.object(port, "write", side_effect=len) as write:
                    rows = self.invoke(*args[:-1], "resources", success=not delta)
                    if delta:
                        self.assertEqual(write.call_count, 1)
                        self.assertIn("boot", rows[-1]["detail"])
                    else:
                        self.assertEqual(rows[-1]["outcome"], "cached")


if __name__ == "__main__":
    EXE, setting, direct = sys.argv[1:]
    DIRECT = direct == "1"
    MAINTENANCE = setting == "1"
    unittest.main(argv=sys.argv[:1])
