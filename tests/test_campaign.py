"""Independent captures and negative controls for the offline compatibility runner."""
from copy import deepcopy
from pathlib import Path
import tempfile
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
from campaign_firmware import board_header


class Baseline(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profile = c.sample_profile()
        cls.bundle = c.freeze(cls.profile)
        cls.trials = {t["name"]: t for t in cls.bundle["requests"]}
        cls.records = list(c.model_records(cls.bundle))

    def test_configurations(self):
        for part in (9252, 9253, 9254):
            for rate in (20000000, 40000000):
                profile = c.sample_profile(part, rate)
                if rate == 20000000:
                    image = bytearray.fromhex(profile["image"])
                    image[3] = 64
                    image[14] = c.image_crc(image)
                    profile["image"] = image.hex()
                b = c.freeze(profile)
                report = c.evaluate(b, c.model_records(b))
                self.assertEqual(report["baseline"], "simulated")
                self.assertFalse(report["physical_credit"])
                for key in ("board", "build", "partner", "calibration", "image"):
                    self.assertNotIn(profile[key], c.encode(report))
                self.assertIn(b["seal"], board_header(b))
                self.assertEqual(len(report["rows"]), len(b["requests"]))
                rows = {r["trial"]: r for r in report["rows"]}
                self.assertEqual(rows["probe-cold"]["metrics"]["measured_hz"], rate)
                self.assertEqual(rows["upper-alias"]["status"], "unsupported" if part == 9252 else "simulated")
                self.assertEqual(rows["ch0-rise"]["status"], "pin-route" if rate == 40000000 else "simulated")

    def test_declarations(self):
        for key in self.profile:
            bad = self.profile.copy()
            del bad[key]
            with self.assertRaises(ValueError):
                c.admit(bad)
        for changes in (dict(extra=1), dict(package="Qfn64"), dict(marking="unknown"),
                        dict(part=9251), dict(ceiling_hz=30000000), dict(silicon=-1),
                        dict(pdi=130), dict(straps=0), dict(external=False),
                        dict(image="81" + self.profile["image"][2:]),
                        dict(safety=dict(self.profile["safety"], jumpers_verified=1)),
                        dict(pins=dict(c.PINS, irq=12)), dict(pins=dict(c.PINS, sync=45)),
                        dict(debugger=True, pins=dict(c.PINS, irq=40)),
                        dict(limits=dict(c.LIMITS, deadline_us=0)), dict(limits={}),
                        dict(equipment=["scope", "scope"])):
            with self.subTest(changes=list(changes)), self.assertRaises(ValueError):
                c.freeze(dict(self.profile, **changes))
        with self.assertRaises(ValueError):
            c.decode('{"case":65,"case":66}')

    def test_each_trial_requires_complete_evidence(self):
        for name, trial in self.trials.items():
            with self.subTest(trial=name):
                capture = c.synthetic(self.profile, trial)
                c.compare(self.profile, trial, capture)
                del capture[next(iter(trial["expected"]))]
                with self.assertRaises(ValueError):
                    c.compare(self.profile, trial, capture)
        for name, path, wrong in (
            ("admit", ("rail_mv",), 3500), ("probe-loaded", ("frames", 0, "valid_ps", 8), 99999999),
            ("probe-reset", ("frames", 1, "mosi"), "0b007400"), ("probe-no-edge", ("edges",), 1),
            ("blocking-mismatch", ("fields", -1, 0), 3588), ("stepped-warm", ("call_us", 3), 5000),
            ("lower-read-1003-257", ("bursts", 1, "credit_word"), 1),
            ("upper-write-2001-63", ("after_hex",), "55aa"), ("lane-control", ("bursts", 0, "words", 0), 0),
            ("mailbox-out-partial", ("releases",), 2), ("launch-only", ("pops",), 1),
            ("combined", ("consuming_rereads",), 1), ("lost-edge", ("isr_us",), 101),
            ("pdi-expiry", ("stopped_us",), [0, 1000]), ("process-expiry", ("expiry_us",), 0),
            ("irq-crystal", ("cycles",), 24), ("rollover", ("system_ns", 1), 16),
            ("ch0-pulse", ("edges_ns", 2), 0), ("ch1-pending", ("captured_ns",), 1120),
            ("extension-4", ("high",), 99), ("free-run", ("ticks", 1), 999),
            ("gpt", ("expiries_us", 1), 20000), ("led", ("levels", 1), 0),
            ("interrupt-fifo", ("transitions_us", 1), 0), ("fault-host", ("writes_us",), [5, 6]),
            ("fault-shared", ("supervisor_release",), False), ("link-0", ("status_words", 1), 36),
            ("load-write-256", ("sessions_us", 2, 0, 1), 0),
            ("link-1", ("phy",), 2), ("eeprom-2", ("window_hex",), "0000"),
            ("load-read-64", ("samples_us", 1, 0), 2), ("fault-chip", ("generation_after",), 0),
            ("fault-retirement", ("replayed",), [1])):
            with self.subTest(trial=name), self.assertRaises(ValueError):
                trial = self.trials[name]
                capture = deepcopy(c.synthetic(self.profile, trial))
                dst = capture
                for i in path[:-1]:
                    dst = dst[i]
                dst[path[-1]] = wrong
                c.compare(self.profile, trial, capture)

    def test_interruption_is_terminal(self):
        for index, key, wrong in ((4, "boot", 10001), (4, "source", "serial"), (5, "commands", []),
                                  (6, "generation", 1), (6, "build", "other"), (6, "firmware", 999),
                                  (6, "image", "00"), (6, "profile", "other"), (6, "elapsed_ms", 999999),
                                  (7, "retired", False), (7, "owner_released", False), (7, "after", "00")):
            def stop():
                yield from self.records[:index]
                bad = deepcopy(self.records[index])
                (bad if key in bad else bad["tag"])[key] = wrong
                yield bad
                self.fail("attempted to continue after fault")
            with self.subTest(key=key):
                report = c.evaluate(self.bundle, stop())
                self.assertEqual(report["first_failure"], 2)
                self.assertEqual(report["rows"][0]["status"], "simulated")
                self.assertTrue(all(r["status"] == "stopped" for r in report["rows"][2:]))
        self.assertEqual(c.evaluate(self.bundle, self.records[:6])["first_failure"], 2)
        with self.assertRaises(ValueError):
            c.evaluate(self.bundle, self.records + self.records[-2:])
        bad = deepcopy(self.bundle)
        bad["profile"]["limits"]["wait_ms"] += 1
        with self.assertRaises(ValueError):
            c.evaluate(bad, self.records)
        with self.assertRaises(ValueError):
            list(c.model_records(c.freeze(dict(self.profile, source="serial"))))

    def test_issue_only_after_admission(self):
        request = c.evaluate(self.bundle, self.records[:5], issue=True)
        self.assertEqual(request["commands"], ["campaign", "86 10002 2 CONFIRM"])
        for end in (4, 6, 7):
            with self.assertRaises(ValueError):
                c.evaluate(self.bundle, self.records[:end], issue=True)
        bad = deepcopy(self.records[:5])
        bad[-1]["greeting"] += "0"
        with self.assertRaises(ValueError):
            c.evaluate(self.bundle, bad, issue=True)
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            c.campaign("sample", path)
            c.campaign("prepare", path)
            self.assertIsNone(next(c.import_records(path/"worksheet.jsonl"))["setup"]["rail_mv"])
            (path/"private.jsonl").write_text("".join(c.encode(r) + "\n" for r in self.records[:5]))
            c.campaign("issue", path)
            with self.assertRaises(FileExistsError):
                c.campaign("issue", path)

    def test_target_import(self):
        # Emulated target text exercises parsing only, including the independent
        # analyzer's write list. The source and seal cannot be changed in place.
        p = dict(self.profile, source="serial")
        for k in ("board", "assembly", "schematic", "build", "profile", "run",
                  "marking", "calibration", "recovery"):
            p[k] = "test-" + k
        b = c.freeze(p)
        def result(code):
            return (f"op=1 phase=1 code={code} offset=0 tx=7 rx=7 native=0 cleanup=0 late=0 effect=0 "
                    "generationChanged=0 invalidTime=0 deadlineReached=0 open=0000000000")
        for name in ("probe-reset", "blocking-mismatch", "stepped-warm", "launch-only", "lost-edge",
                     "fault-digital", "lower-read-1001-64", "eeprom-2", "mailbox-out-partial"):
            t = self.trials[name]
            tag = dict(c.identity(b,t), generation=0, boot=21)
            data = c.synthetic(p,t)
            lines = [f"campaign {b['seal']} 86 21 0", "SPI2 init=0 actual=40000 kHz", f"request {t['request']}"]
            if t["case"] == 67:
                lines.extend(f"call {us}" for us in data["call_us"])
                lines.extend(f"field {a} {w} {v}" for a,w,v in data["fields"])
            elif name == "launch-only":
                lines.append("bench 1 0 0")
            elif name == "lost-edge":
                lines.append("irq -1 120 125 -1 0 1 1")
            elif name == "fault-digital":
                lines.append(result(1))
            elif name == "eeprom-2":
                lines.append("data " + data["window_hex"])
            elif name == "mailbox-out-partial":
                lines.extend(["map 8192 4096 16 4096 16 0 1", "data " + data["receiver"]])
            elif name == "lower-read-1001-64":
                lines.append("data " + data["host_hex"])
            lines.append(result(17 if name.endswith("mismatch") else 1))
            c.transcript(p,t,tag,data,lines)
            for broken in (lines[1:], lines[:-1], lines + lines[-1:],
                           lines[:-1] + [lines[-1].replace("cleanup=0", "cleanup=-1")],
                           lines[:3] + ["field 0 0 0"] + lines[3:]):
                with self.subTest(name=name), self.assertRaises(ValueError):
                    c.transcript(p,t,tag,data,broken)
        self.assertEqual(c.evaluate(b,self.records)["first_failure"], 1)

    def test_statistics_and_deadline(self):
        t = self.trials["load-read-64"]
        data = c.synthetic(self.profile, t)
        data["samples_us"][-1][-1] += 1500
        metrics = c.compare(self.profile,t,data)
        self.assertEqual(metrics["latency_us"], dict(maximum=1605, mean=292.5))
        self.assertEqual(metrics["misses"], 1)
        self.assertAlmostEqual(metrics["bytes_s"], 512000000 / 16610)
        self.assertEqual(metrics["busy_us"]["maximum"], 65)
        self.assertEqual(metrics["jitter_us"]["mean"], 1005)
        records = deepcopy(self.records)
        next(r for r in records if r["event"] == "result" and r["tag"]["name"] == t["name"])["observation"] = data
        self.assertEqual(c.evaluate(self.bundle,records)["first_failure"], t["request"])

    def test_equipment_is_local(self):
        for missing in ("pins", "peer"):
            profile = c.sample_profile()
            profile["equipment"].remove(missing)
            profile["approvals"].remove("clock_write")
            b = c.freeze(profile)
            rows = {r["trial"]: r["status"] for r in c.evaluate(b, c.model_records(b))["rows"]}
            self.assertEqual(rows["led" if missing == "pins" else "reference"], "unavailable")
            self.assertEqual(rows["gpt"], "simulated")
            self.assertEqual(rows["link-0"], "simulated")
            self.assertEqual(rows["extension-3"], "denied")
            for t in b["requests"]:
                if t.get("blocked"):
                    self.assertNotIn("send", t)
            if missing == "peer":
                self.assertEqual(rows["al"], "dependency")
                self.assertEqual(rows["load-read-64"], "dependency")
                self.assertEqual(c.evaluate(b,c.model_records(b))["baseline"], "blocked")


if __name__ == "__main__":
    unittest.main()
