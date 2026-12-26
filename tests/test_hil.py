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


def transcript(commands, scenario="normal"):
    wire = "".join(f"{n} {cmd}\n" for n, cmd in enumerate(commands, 1))
    result = subprocess.run([EXE, "9252", scenario], input=wire.encode(), capture_output=True,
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
        for part in (9252, 9253, 9254):
            for name in hil.names():
                with self.subTest(part=part, case=name):
                    maintenance = name in ("scratch", "digital-reset")
                    skipped = part == 9252 and name == "pdi-error"
                    disabled = maintenance and not MAINTENANCE
                    extra = ["--confirm", "CONFIRM"] if maintenance else []
                    rows = self.invoke("--exe", EXE, "--part", str(part), "--case", name, *extra,
                                       success=not (disabled or skipped))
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
                    elif skipped:
                        self.assertIn("skipped", rows[-1]["detail"])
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
    EXE, setting = sys.argv[1:]
    MAINTENANCE = setting == "1"
    unittest.main(argv=sys.argv[:1])
