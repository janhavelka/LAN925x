"""Replay the checkout-only executable with raw bytes and no board."""
import json
from pathlib import Path
import re
import subprocess
import sys
import unittest


@unittest.skipUnless(__name__ == "__main__", "CTest supplies the executable and maintenance setting")
class Console(unittest.TestCase):
    def replay(self, requests, part="9252", scenario="normal", tail=b""):
        data = b"".join(row[0] + b"\n" for row in requests) + tail
        run = subprocess.run([EXE, part, scenario], input=data, capture_output=True,
                             timeout=5, check=True)
        self.assertEqual(run.stderr, b"")
        lines = iter(run.stdout.decode("ascii").splitlines())
        boot = None
        replies = []
        for raw, request, status, calls, *generation in requests:
            body = []
            for line in lines:
                number, identifier, payload = line.split(" ", 2)
                if boot is None:
                    boot = identifier
                    self.assertGreater(int(boot), 0)
                self.assertEqual((number, identifier), (str(request), boot), raw)
                if payload.startswith("end "):
                    self.assertEqual(payload, f"end {status} generation={generation[0] if generation else 5} "
                                              f"calls={calls}", raw)
                    break
                body.append(payload)
            else:
                self.fail(f"missing terminal for {raw!r}")
            replies.append("\n".join(body))
        self.assertIsNone(next(lines, None))
        return replies

    def test_fragmented(self):
        with subprocess.Popen([EXE], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE) as proc:
            for chunk in (b"1 ver", b"sion\r", b"\n2 pro", b"be\r"):
                proc.stdin.write(chunk)
                proc.stdin.flush()
            out, err = proc.communicate(b"\n3 validate", timeout=5)
        self.assertEqual((proc.returncode, err), (0, b""))
        self.assertEqual(re.findall(rb"(?m)^(\d+) \d+ end (\w+)", out),
                         [(b"1", b"ok"), (b"2", b"simulated")])
        self.assertNotIn(b"\n3 ", out)

    def test_parser(self):
        rows = [
            (b" " * 87 + b"42949672959 probe", 0, "invalid", 0),
            (b"1 version".ljust(96) + b"\r", 1, "ok", 0),
            (b"2 probe".ljust(97), 2, "invalid", 0),
            (b"3 probe " + b"x" * 2048 + b"4 validate", 3, "invalid", 0),
            (b"4\tselftest", 4, "ok", 0),
            (b"5 watch 0000000000000001", 5, "blocked", 0),
            (b"6 watch 00000000000000001", 6, "invalid", 0),
            (b"7 watch 4294967297", 7, "invalid", 0),
            (b"8 help 1 2 3", 8, "invalid", 0),
            (b"9 probe\rvalidate", 9, "invalid", 0),
            (b"10 probe\x00", 10, "invalid", 0),
            (b"11 version\xff", 11, "invalid", 0),
            (b"12 watch 0", 12, "invalid", 0),
            (b"13 stress -1", 13, "invalid", 0),
            (b"14 stress 9", 14, "invalid", 0),
            (b"15 field 4", 15, "blocked", 0),
            (b"16 phy 2", 16, "blocked", 0),
            (b"17 eeprom 63", 17, "blocked", 0),
            (b"18 case unknown", 18, "invalid", 0),
            (b"19 case consume-al", 19, "invalid", 0),
            (b"20 write 4 0", 20, "invalid", 0),
            (b"21 probe", 21, "simulated", 4),
            (b"21 validate", 21, "stale", 0),
            (b"4294967296 probe", 0, "invalid", 0),
            (b"4294967295 case resources", 4294967295, "cached", 0),
        ]
        replies = self.replay(rows, tail=b"21 consume-al")[1:]
        self.assertEqual(replies[0].count("firmware="), 1)
        self.assertRegex(replies[3], r"^selftest pass=[1-9]\d* fail=0 skip=[1-9]\d*$")
        self.assertEqual(replies[4], "reason not-ready")

    def test_model(self):
        for part in ("9252", "9253", "9254"):
            first = part == "9252"
            commands = [
                ("help", "ok", 0), ("version", "ok", 0), ("probe", "simulated", 4),
                ("validate", "simulated", 51 if first else 55),
                ("field 3" if first else "field 7", "simulated", 4),
                ("diagnostics", "simulated", 114 if first else 118),
                ("phy 1", "simulated", 164), ("events", "simulated", 8),
                ("clock", "simulated", 8), ("eeprom 60", "simulated", 92 if first else 96),
                ("watch 8", "simulated", 8), ("stress 8", "simulated", 32),
                ("consume-al", "simulated", 4), ("case irq", "simulated", 3),
                ("case pdi-error", "skipped" if first else "simulated", 0 if first else 118),
            ]
            replies = self.replay([(f"{i} {cmd}".encode(), i, outcome, calls)
                                   for i, (cmd, outcome, calls) in enumerate(commands, 1)], part)
            self.assertIn(f"source=model part={part} design=4660 silicon=22136 pdi=128", replies[1])
            self.assertIn(f"maintenance={MAINTENANCE}", replies[1])
            self.assertEqual("".join(replies).count("firmware="), 1)
            self.assertTrue(replies[0].splitlines()[0].endswith(" progress=case,index"))
            for i, case, index in [(3, "startup", 0), (4, "field", 3 if first else 7), (6, "phy", 1),
                                   (9, "eeprom", 60), (10, "free-run", 0), (11, "field", 0)]:
                self.assertIn(f" case={case} index={index}\n", replies[i])
            self.assertEqual(replies[10].count("sample "), 8)
            self.assertEqual(replies[11].count("sample "), 8)
            self.assertIn("maxCalls=8\n", replies[10])
            self.assertIn("maxCalls=32\n", replies[11])
            self.assertIn("maxCalls=284\n", replies[6])
            self.assertIn("maxCalls=1112\n", replies[9])
            self.assertIn("al=2 ", replies[12])
            names = re.findall(r"^case (\S+) ", replies[0], re.M)
            inventory = Path(__file__).resolve().parents[1] / "docs/reference/chip-inventory.json"
            rows = json.loads(inventory.read_text(encoding="utf-8"))["rows"]
            linked = {name for row in rows for name in row.get("case_names", [])}
            self.assertCountEqual(names, linked)
            for row in rows:
                if row["disposition"] == "operation":
                    self.assertTrue(row.get("case_names") or row.get("no_case"), row["name"])
            self.assertIn("consume-al", names)
            self.assertIn("digital-reset", names)
            external = next(row for row in rows if row["address"] == "EEPROM:external")
            self.assertIn("eeprom", external["case_names"])
            refused = [(f"{i} {cmd}".encode(), i, "blocked", 0)
                       for i, (cmd, _, _) in enumerate(commands[2:-1], 1)]
            for scenario in ("busy", "unwired"):
                reasons = self.replay(refused, part, scenario)
                self.assertEqual(set(reasons), {"reason busy" if scenario == "busy" else "reason pins"})

    def test_maintenance(self):
        enabled = MAINTENANCE == "1"
        rows = [(b"1 validate", 1, "simulated", 52),
                (b"2 case digital-reset", 2, "denied", 0),
                (b"3 case digital-reset confirm", 3, "denied", 0),
                (b"4 case scratch CONFIRM extra", 4, "invalid", 0),
                (b"5 case scratch CONFIRM", 5, "simulated" if enabled else "denied", 20 if enabled else 0),
                (b"6 case digital-reset CONFIRM", 6, "simulated" if enabled else "denied",
                 6 if enabled else 0, 6 if enabled else 5),
                (b"6 case digital-reset CONFIRM", 6, "stale", 0, 6 if enabled else 5)]
        if enabled:
            rows.extend([(b"7 events", 7, "blocked", 0, 6),
                         (b"8 case scratch CONFIRM", 8, "blocked", 0, 6)])
        replies = self.replay(rows)
        if enabled:
            self.assertIn("restore=2 original=165", replies[4])
            self.assertIn("advance=1", replies[5])

    def test_reset_assignments(self):
        for part in ("9252", "9253", "9254"):
            cold = 52 if part == "9252" else 56
            if MAINTENANCE != "1":
                self.replay([
                    (b"1 validate", 1, "simulated", cold),
                    (b"2 case digital-reset CONFIRM", 2, "denied", 0),
                    (b"3 eeprom 0", 3, "simulated", 92 if part == "9252" else 96),
                    (b"4 phy 0", 4, "simulated", 164),
                ], part)
                continue
            replies = self.replay([
                (b"1 validate", 1, "simulated", cold),
                (b"2 case digital-reset CONFIRM", 2, "simulated", 6, 6),
                (b"3 validate", 3, "simulated", cold - 1, 6),
                (b"4 eeprom 0", 4, "blocked", 0, 6),
                (b"5 case eeprom", 5, "blocked", 0, 6),
                (b"6 phy 0", 6, "blocked", 0, 6),
                (b"7 case phy", 7, "blocked", 0, 6),
                (b"8 clock", 8, "simulated", 8, 6),
            ], part)
            self.assertEqual(replies[3:7], ["reason equipment"] * 4)

    def test_failures(self):
        for scenario, calls, detail in [("release", 1, "cleanup=-6 late=0 effect=1 open=0100000000"),
                                        ("late", 6, "late=1 effect=1 open=0010010000")]:
            replies = self.replay([(b"1 validate", 1, "failed", calls),
                                   (b"2 validate", 2, "blocked", 0)], scenario=scenario)
            self.assertIn(detail, replies[0])
            self.assertNotIn("sample ", replies[0])
            self.assertEqual(replies[1], "reason stopped")


if __name__ == "__main__":
    EXE, MAINTENANCE = sys.argv[1:]
    unittest.main(argv=sys.argv[:1])
