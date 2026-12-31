"""Independent captures and negative controls for the offline compatibility runner."""
from copy import deepcopy
from pathlib import Path
import subprocess
import tempfile
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
from campaign_firmware import board_header
from campaign_trials import load_frames

EXERCISER = sys.argv.pop() if len(sys.argv) > 1 and Path(sys.argv[-1]).is_file() else None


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
                        dict(build_word=1), dict(straps=196), dict(adapter="unidentified"),
                        dict(chip_mode=1, straps=193), dict(straps=448),
                        dict(idle_levels=dict(self.profile["idle_levels"], test=1)),
                        dict(occupied=[8,8]), dict(limits=dict(c.LIMITS, rail_min_mv=2900)),
                        dict(service_pads=dict(self.profile["service_pads"], gpio1=True)),
                        dict(limits=dict(c.LIMITS, reset_min_us=100)),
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
            ("admit", ("rail_mv",), 3500), ("admit", ("strap_hold_ns",), 10),
            ("admit", ("magnetics_mv",), 2300), ("probe-reset", ("edges",), 0),
            ("blocking-warm", ("host", 2, 1), 0), ("stepped-cold", ("host", 1, 1), 0xffffffff),
            ("stepped-warm", ("call_us",), [0]*28 + [1]), ("blocking-warm", ("call_us",), [1]),
            ("admit", ("rails_to_release_us",), 24999), ("admit", ("analog_mv",), 2800),
            ("probe-loaded", ("frames", 0, "valid_ps", 8), 99999999),
            ("probe-reset", ("frames", 1, "mosi"), "0b007400"), ("probe-no-edge", ("edges",), 1),
            ("blocking-mismatch", ("fields", -1, 0), 3588), ("stepped-warm", ("call_us", 3), 5000),
            ("lower-read-1003-257", ("bursts", 1, "credit_word"), 1),
            ("lower-write-1000-1", ("final_command",), 0),
            ("lower-write-1000-64", ("bursts", 0, "credit_word"), 0x80000f01),
            ("lower-read-1000-1", ("bursts", 0, "credit_word"), 0x80000201),
            ("upper-alias", ("master",), [34, 17, 34]),
            ("upper-write-2001-63", ("after_hex",), "55aa"), ("lane-control", ("bursts", 0, "words", 0), 0),
            ("mailbox-out-partial", ("releases",), 2), ("launch-only", ("pops",), 1),
            ("overrun", ("sm_status",), 17), ("overrun", ("released_index",), 2),
            ("combined", ("consuming_rereads",), 1), ("lost-edge", ("isr_us",), 101),
            ("al-source", ("control_reads",), [2,2]), ("repeated", ("repeated_us",), 155),
            ("repeated", ("repeat_assert_us",), 185), ("repeated", ("repeat_deassert_us",), 251),
            ("masked", ("timer_clears",), 1), ("combined", ("al_after",), 1),
            ("host", ("select_us",), 127), ("combined", ("irq_before",), 0xffffffff),
            ("host", ("irq_after",), 0x80000000),
            ("ch0-pulse", ("falling_ns", 1), 0), ("ch0-ack", ("ack_ns",), 0),
            ("pdi-expiry", ("stopped_us",), [0, 1000]), ("process-expiry", ("expiry_us",), 0),
            ("pdi-expiry", ("continuing_us",), list(range(-9000,111000,10000))),
            ("process-expiry", ("continuing_us",), [i*10060 for i in range(12)]),
            ("irq-crystal", ("cycles",), 24), ("rollover", ("system_ns", 1), 16),
            ("ch0-pulse", ("edges_ns", 2), 0), ("ch1-pending", ("captured_ns",), 1120),
            ("extension-4", ("high",), 99), ("free-run", ("ticks", 1), 999),
            ("gpt", ("expiries_us", 1), 20000), ("led", ("levels", 1), 0),
            ("interrupt-fifo", ("transitions_us", 1), 0), ("fault-host", ("writes_us",), [5, 6]),
            ("fault-shared", ("supervisor_release",), False), ("link-0", ("status_words", 1), 36),
            ("link-0", ("status_words",), [4,0,4]), ("fault-host", ("shared_reset_at_fault",), True),
            ("fault-retirement", ("mcu_reset_at_fault",), True), ("fault-shared", ("sdk_retired",), False),
            ("fault-chip", ("reset_keys",), [82,69,83,83]), ("fault-core", ("reset_ctl",), [1]),
            ("fault-host", ("reset_assert_us",), 25900), ("interrupt-fifo", ("release_cs_high",), False),
            ("load-write-64", ("guards_after",), "a500"), ("load-read-256", ("fifo_polls_words", 2), [[1,0]]),
            ("load-read-64", ("sessions_us", 0), [[1006,1109]]),
            ("load-write-256", ("sessions_us", 2, 0, 1), 0),
            ("link-1", ("phy",), 2), ("eeprom-2", ("window_hex",), "0000"),
            ("eeprom-0", ("polls",), [64]), ("eeprom-4", ("polls",), [0x8140, 0x2040]),
            ("owner-conflict", ("commands",), [256]),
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

    def test_reference_and_pending_intervals(self):
        # Two 100 ps timestamp errors put 200 ns and 50 ns just outside.
        for name in ("ch0-pulse", "ch1-pending"):
            t = self.trials[name]
            for drift in (1, -199, 199, -200, 200, -1000000):
                data = c.synthetic(self.profile,t)
                keys = ("reference_ns", "edges_ns", "falling_ns") if name == "ch0-pulse" else ("reference_ns",)
                for key in keys:
                    data[key] = [value + i * drift for i, value in enumerate(data[key])]
                with self.subTest(name=name, drift=drift):
                    if abs(drift) < 200:
                        c.compare(self.profile,t,data)
                    else:
                        with self.assertRaises(ValueError):
                            c.compare(self.profile,t,data)
            for key in ("reference_ns", "edges_ns"):
                data = c.synthetic(self.profile,t)
                data[key].pop()
                with self.assertRaises(ValueError):
                    c.compare(self.profile,t,data)
        t = self.trials["ch1-pending"]
        for interval in (51, 101, 149, 50, 150, -100, 0):
            data = c.synthetic(self.profile,t)
            data["edges_ns"][1] = data["edges_ns"][0] + interval
            with self.subTest(interval=interval):
                if 50 < interval < 150:
                    c.compare(self.profile,t,data)
                else:
                    with self.assertRaises(ValueError):
                        c.compare(self.profile,t,data)
        t = self.trials["clock-09a0"]
        with self.assertRaises(ValueError):
            c.compare(self.profile,t,dict(c.synthetic(self.profile,t),written=1000001))

    def test_filtered_difference(self):
        for part in (9252,9253,9254):
            p = c.sample_profile(part)
            for t in c.freeze(p)["requests"]:
                if t["action"] != "Difference":
                    continue
                ahead = t["name"] == "difference-ahead"
                sign = 0x80000000 if ahead == (part != 9252) else 0
                data = c.synthetic(p,t)
                for mag in (51, 101, 149):
                    with self.subTest(part=part, ahead=ahead, magnitude=mag):
                        c.compare(p,t,dict(data,raw=sign | mag))
                for bad in (0, sign, sign | 50, sign | 150, sign ^ 0x80000064, -100, 2**32 + 100):
                    with self.assertRaises(ValueError):
                        c.compare(p,t,dict(data,raw=bad))
                for stimulus in (0, -data["peer_ns"], 101):
                    with self.assertRaises(ValueError):
                        c.compare(p,t,dict(data,peer_ns=stimulus))

    def test_measured_competition(self):
        for name in ("load-read-64", "fault-chip", "fault-host"):
            t = self.trials[name]
            for key, nominal in (("cpu_us", 1000), ("competing_bus_us", 400)):
                for deviation in (-1, 1, 5, 6, 119, -2, 120, -nominal, -2 * nominal):
                    data = c.synthetic(self.profile,t)
                    actual = nominal + deviation
                    periodic = t["action"] == "Load"
                    if periodic:
                        data[key][-1] = actual
                    else:
                        data[key] = actual
                    with self.subTest(name=name, key=key, deviation=deviation):
                        if -1 <= deviation < 120 and (not periodic or actual <= 1005):
                            c.compare(self.profile,t,data)
                        else:
                            with self.assertRaises(ValueError):
                                c.compare(self.profile,t,data)
        p = dict(self.profile,limits=dict(c.LIMITS,bus_load_pct=50))
        for t in c.freeze(p)["requests"]:
            if t["action"] not in ("Load", "Reset", "Fault"):
                continue
            data = c.synthetic(p,t)
            if t["action"] == "Load":
                data["competing_bus_us"][0] += 1
            else:
                data["competing_bus_us"] += 1
            with self.subTest(name=t["name"]), self.assertRaises(ValueError):
                c.compare(p,t,data)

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

    def test_group_stops(self):
        # Keep the checked inventory fixed across cuts. Each replay still
        # regenerates the frozen trials and validates the whole preceding log.
        first = {}
        for i, record in enumerate(self.records):
            first.setdefault(record["tag"]["case"], i)
        self.assertEqual(list(first), list(range(65, 74)))
        with patch.object(c, "plan", return_value=c.plan()):
            for case, i in first.items():
                prefix = self.records[:i]
                admit, request, result, restore = self.records[i:i+4]
                stale = dict(result, tag=dict(result["tag"], boot=1))
                reset = dict(result, tag=dict(result["tag"], generation=1))
                bad = dict(admit, setup=dict(admit["setup"], unknown=True))
                for fault, tail in (
                    ("unadmitted", [bad]), ("lost", [admit, request]),
                    ("boot", [admit, request, stale]), ("generation", [admit, request, reset]),
                    ("duplicate", [admit, request, result, result]),
                    ("cleanup", [admit, request, result, dict(restore, owner_released=False)]),
                ):
                    with self.subTest(case=case, fault=fault):
                        report = c.evaluate(self.bundle, prefix + tail)
                        self.assertEqual(report["first_failure"], admit["tag"]["request"])
                        self.assertEqual(report["proof"]["74"]["results"], ["stopped"])
                        self.assertFalse(report["physical_credit"])

    def test_serial_issue_chain(self):
        p = dict(self.profile, source="serial", order="LAN9254-TEST", errata="review-A", partner="test-A")
        for key in ("board", "assembly", "schematic", "build", "profile", "run",
                    "marking", "calibration", "recovery"):
            p[key] = "test-" + key
        bundle = c.freeze(p)
        rows = deepcopy(self.records[:5])
        for row in rows:
            trial = bundle["requests"][row["tag"]["request"]-1]
            row["tag"].update(c.identity(bundle,trial))
        rows[0]["setup"] = rows[2]["observation"] = rows[4]["setup"] = c.synthetic(p,bundle["requests"][0])
        rows[2]["transcript"] = []
        rows[4]["greeting"] = f"campaign {bundle['seal']} 86 10002 0"
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            c.write(path/"profile.json",p)
            c.campaign("prepare",path)
            raw = path/"private.jsonl"
            raw.write_text("".join(c.encode(r) + "\n" for r in rows))
            with self.assertRaises(ValueError):
                c.campaign("issue",path)
            self.assertFalse((path/"request-2.json").exists())
            c.write(path/"request-1.json",rows[1])
            with self.assertRaisesRegex(ValueError, "attended bundle"):
                c.campaign("issue",path)
            request = c.evaluate(bundle, rows, issue=True, issued=lambda n: c.read(path/f"request-{n}.json"))
            self.assertEqual(request["commands"], ["campaign", "86 10002 2 CONFIRM"])
            # Replay must also verify the ledger, even with no later issue.
            raw.write_text("".join(c.encode(r) + "\n" for r in rows[:4]))
            (path/"request-1.json").write_text(c.encode(dict(rows[1], commands=["other"])))
            with self.assertRaises(ValueError):
                c.campaign("replay",path)
            self.assertEqual(c.read(path/"summary.json")["rows"][0]["end_line"], 2)

    def test_target_import(self):
        # Emulated target text exercises parsing only, including the independent
        # analyzer's write list. The source and seal cannot be changed in place.
        p = dict(self.profile, source="serial", order="LAN9254-TEST", errata="review-A", partner="test-A")
        for k in ("board", "assembly", "schematic", "build", "profile", "run",
                  "marking", "calibration", "recovery"):
            p[k] = "test-" + k
        b = c.freeze(p)
        def result(op, phase, address, count, code=1):
            return (f"op={op} phase={phase} code={code} offset={address} tx={count} rx={count} "
                    "native=0 cleanup=0 late=0 effect=1 "
                    "generationChanged=0 invalidTime=0 deadlineReached=0 open=0000000000")
        terminals = {"probe-reset": result(1,3,80,27), "blocking-mismatch": result(3,7,768,435,17),
                     "stepped-warm": result(3,7,768,469), "launch-only": result(3,7,768,469),
                     "lost-edge": result(55,20,140,7), "fault-digital": result(3,7,768,469),
                     "lower-read-1001-64": result(17,18,780,128), "eeprom-2": result(41,7,768,808),
                     "mailbox-out-partial": result(18,18,788,48), "difference-ahead": result(32,7,768,34)}
        for name in ("probe-reset", "blocking-mismatch", "stepped-warm", "launch-only", "lost-edge",
                     "fault-digital", "lower-read-1001-64", "eeprom-2", "mailbox-out-partial", "difference-ahead"):
            t = self.trials[name]
            tag = dict(c.identity(b,t), generation=0, boot=21)
            data = c.synthetic(p,t)
            lines = [f"campaign {b['seal']} 86 21 0", "SPI2 init=0 actual=40000 kHz", f"request {t['request']}"]
            if t["case"] == 67:
                lines.extend(f"call {us}" for us in data["call_us"])
                lines.extend(f"host {a} {v}" for a,v in data["host"])
                lines.extend(f"field {a} {w} {v}" for a,w,v in data["fields"])
            elif name == "launch-only":
                lines.append("bench 1 0 0")
            elif name == "lost-edge":
                lines.extend(["irq -1 120 125 -1 0 1 1", "sources 524288 0 0 0 1 0 250"])
            elif name == "difference-ahead":
                data["raw"] = 0x80000065
                c.compare(p,t,data)
                lines.append(f"difference {data['raw']}")
                with self.assertRaises(ValueError):
                    c.transcript(p,t,tag,dict(data,raw=0x80000064),lines + [terminals[name]])
            elif name == "fault-digital":
                lines.extend([result(8,2,116,52), "generation 1"])
            elif name == "eeprom-2":
                lines.append("data " + data["window_hex"])
            elif name == "mailbox-out-partial":
                lines.extend(["map 8192 4096 16 4096 16 0 1", "data " + data["receiver"]])
            elif name == "lower-read-1001-64":
                lines.append("data " + data["host_hex"])
            lines.append(terminals[name])
            c.transcript(p,t,tag,data,lines)
            if name == "eeprom-2":
                # Extra busy polls can be legal, but they must also be in
                # the target's byte count. One additional CSR read is 34 B.
                longer = dict(data, polls=[0x8140, 0x8140, 0x40])
                c.compare(p,t,longer)
                with self.assertRaises(ValueError):
                    c.transcript(p,t,tag,longer,lines)
                c.transcript(p,t,tag,longer,lines[:-1]+[result(41,7,768,842)])
            for broken in (lines[1:], lines[:-1], lines + lines[-1:],
                           lines[:-1] + [lines[-1].replace("op=", "op=99")],
                           lines[:-1] + [lines[-1].replace("cleanup=0", "cleanup=-1")],
                           lines[:3] + ["field 0 0 0"] + lines[3:]):
                with self.subTest(name=name), self.assertRaises(ValueError):
                    c.transcript(p,t,tag,data,broken)
        self.assertEqual(c.evaluate(b,self.records)["first_failure"], 1)

    @unittest.skipUnless(EXERCISER, "CTest supplies the host exerciser")
    def test_dispatcher_transcripts(self):
        run = subprocess.run([EXERCISER, "--campaign-replay"], capture_output=True, timeout=10,
                             text=True, check=True)
        captures = {}
        for line in run.stdout.splitlines():
            if line.startswith("trial "):
                name = line[6:]
                self.assertNotIn(name, captures)
                captures[name] = []
            else:
                captures[name].append(line)
        self.assertGreaterEqual(len(captures), 42)
        self.assertTrue({"overrun", "ch1-pending", "mailbox-out", "fault-chip"} <= captures.keys())
        for name, body in captures.items():
            with self.subTest(name=name):
                trial = self.trials[name]
                p = self.profile
                if name == "link-0":
                    p = dict(p, chip_mode=3, straps=195)
                    trial = next(t for t in c.freeze(p)["requests"] if t["name"] == name)
                    self.assertEqual(trial["expected"]["port"], 2)
                if name == "ch0-ack":
                    image = bytearray.fromhex(p["image"])
                    image[4] = 0
                    image[14] = c.image_crc(image)
                    p = dict(p, image=image.hex())
                    trial = next(t for t in c.freeze(p)["requests"] if t["name"] == name)
                self.assertNotIn("blocked", trial)
                data = c.synthetic(p,trial)
                if trial["action"] == "Startup":
                    data["host"] = [list(map(int, s.split()[1:])) for s in body if s.startswith("host ")]
                    data["fields"] = [list(map(int, s.split()[1:])) for s in body if s.startswith("field ")]
                    data["call_us"] = [int(s[5:]) for s in body if s.startswith("call ")]
                if name == "free-run":
                    data["ticks"] = [0,250000]
                if name == "overrun":
                    peer = body.pop().split()
                    self.assertEqual(peer[0], "peer")
                    data.update(published_indices=list(map(int, peer[1:4])), released_index=int(peer[4]),
                                sm_status=int(body[1].split()[1]))
                if trial["action"] == "Load":
                    times = [list(map(int, s.split()[1:])) for s in body if s.startswith("sample ")]
                    frames = [list(map(int, s.split()[1:])) for s in body if s.startswith("capture ")]
                    body = [s for s in body if not s.startswith("capture ")]
                    data.update(samples_us=times, sessions_us=[])
                    for i, (_, start, end) in enumerate(times):
                        sample = [f for f in frames if start <= f[0] and f[1] <= end]
                        self.assertEqual([f[2] for f in sample], load_frames(p, data, data["fifo_polls_words"][i]))
                        data["sessions_us"].append([f[:2] for f in sample])
                c.compare(p,trial,data)
                tag = dict(c.identity(self.bundle if p is self.profile else c.freeze(p),trial), boot=21, generation=0)
                lines = [f"campaign {tag['seal']} 86 21 0", "SPI2 init=0 actual=40000 kHz",
                         f"request {trial['request']}", *body]
                c.transcript(p,trial,tag,data,lines)
                with self.assertRaises(ValueError):
                    c.transcript(p,trial,tag,data,lines[:-1])
                with self.assertRaises(ValueError):
                    c.transcript(p,trial,tag,data,lines[:-1]+[lines[-1].replace("offset=", "offset=6")])

    def test_saved_channels_and_acknowledgement(self):
        i = next(i for i, r in enumerate(self.records) if r["tag"]["name"] == "irq-crystal")
        disconnected = deepcopy(self.records[i])
        disconnected["preflight"]["irq_disconnected"] = False
        with self.assertRaises(ValueError):
            c.evaluate(self.bundle, self.records[:i] + [disconnected], issue=True)
        records = deepcopy(self.records[:5])
        del records[-1]["saved"]["idle_levels"]
        with self.assertRaises(ValueError):
            c.evaluate(self.bundle, records, issue=True)
        with self.assertRaises(ValueError):
            c.evaluate(self.bundle, self.records + [None])
        p = c.sample_profile()
        image = bytearray.fromhex(p["image"])
        image[4] = 0
        image[14] = c.image_crc(image)
        p["image"] = image.hex()
        b = c.freeze(p)
        rows = {r["trial"]:r for r in c.evaluate(b,c.model_records(b))["rows"]}
        self.assertEqual(rows["ch0-pulse"]["status"], "pulse-mode")
        self.assertEqual(rows["ch0-ack"]["status"], "simulated")
        p["service_pads"]["run_active_high"] = False
        led = next(t for t in c.trials(p) if t["name"] == "led")
        self.assertEqual(led["expected"]["levels"], [1,0,1])

    def test_forbidden_pin_reason(self):
        # The row claims the connection check only where nothing else refuses GPIO1.
        for mode, outputs, reason in ((0, 1, "Only the missing connection of GPIO1 can refuse it."),
                                      (2, 1, "MII owns the GPIO bank"), (3, 1, "MII owns the GPIO bank"),
                                      (0, 2, "output pair 0 disabled")):
            p = c.sample_profile()
            p["chip_mode"] = mode
            p["straps"] |= mode
            image = bytearray.fromhex(p["image"])
            image[6] = outputs
            image[14] = c.image_crc(image)
            p["image"] = image.hex()
            rows = {t["name"]: t for t in c.freeze(p)["requests"] if t["action"] == "Pin"}
            step = " ".join(rows["forbidden-pin"]["instructions"])
            with self.subTest(mode=mode, outputs=outputs):
                self.assertIn(reason, step)
                self.assertEqual("Only the missing connection" in step, "stays unproven here" not in step)
                self.assertNotIn("blocked", rows["forbidden-pin"])
                self.assertEqual("blocked" in rows["gpo"], mode >= 2 or outputs != 1)
                for name in ("led", "gpo"):
                    self.assertNotIn("GPIO1", " ".join(rows[name]["instructions"]))

    def test_discovery_and_injected_mismatch(self):
        trial = self.trials["probe-cold"]
        wire = c.synthetic(self.profile, trial)
        # A cold target may ignore the first CS. Preserve its complete
        # waveform. Duplicating a successful read must still fail.
        first = deepcopy(wire["frames"][0])
        for key in ("edges_ps", "sample_ps", "valid_ps"):
            first[key] = [v + 4000000 for v in first[key]]
        for key in ("cs_low_ps", "cs_high_ps"):
            first[key] += 4000000
        wire["frames"].insert(1, first)
        wire["edges"] += len(first["edges_ps"])
        with self.assertRaises(ValueError):
            c.compare(self.profile, trial, wire)
        wire["frames"][0]["miso"] = "00000000"
        self.assertEqual(c.compare(self.profile, trial, wire)["sessions"], 4)
        trial = self.trials["lane-control"]
        data = c.synthetic(self.profile, trial)
        data["bursts"][0]["words"][0] ^= 2 << 16
        wrong = bytearray.fromhex(data["host_hex"])
        wrong[2] ^= 2
        data["host_hex"] = data["peer_hex"] = wrong.hex()
        with self.assertRaises(ValueError):
            c.compare(self.profile, trial, data)

    def test_chip_reset_hold_precedes_recovery(self):
        trial = self.trials["fault-chip"]
        data = c.synthetic(self.profile, trial)
        final_key, validated = data["transitions_us"]
        del data["first_recovery_cs_us"]
        with self.subTest("missing first CS"), self.assertRaises(ValueError):
            c.compare(self.profile, trial, data)
        # A long startup cannot hide an early CS. Allow for both timestamp errors.
        for first in (final_key + 79999, final_key + 80000, validated - 1):
            with self.subTest(first=first), self.assertRaises(ValueError):
                c.compare(self.profile, trial, dict(data, first_recovery_cs_us=first))
        c.compare(self.profile, trial, dict(data, first_recovery_cs_us=final_key + 80001))

    def test_cut_requires_linked_validation(self):
        with patch.object(c, "plan", return_value=c.plan()):
            for name, changes in (
                ("fault-chip", dict(startup_us=16, transitions_us=[11,16])),
                ("fault-shared-revalidate", dict(interrupted_boot=1)),
                ("fault-host-revalidate", dict(validated_us=300000)),
                ("fault-retirement-revalidate", dict(validated_us=26100)),
                ("interrupt-fifo-revalidate", dict(reset_us=26011)),
                ("free-run", {}), ("link-0", {})):
                i = next(i for i, r in enumerate(self.records)
                         if r["event"] == "result" and r["tag"]["name"] == name)
                result = deepcopy(self.records[i])
                if changes:
                    result["observation"].update(changes)
                else:
                    result["elapsed_ms"] = 1
                with self.subTest(name=name):
                    report = c.evaluate(self.bundle, self.records[:i] + [result])
                    self.assertEqual(report["first_failure"], result["tag"]["request"])
                    self.assertEqual(report["rows"][result["tag"]["request"]-1]["end_line"], i+1)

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
        for missing, unavailable in (("pins","led"), ("peer","reference"), ("counter","gpt"),
                                     ("partner","link-0")):
            profile = c.sample_profile()
            profile["equipment"].remove(missing)
            profile["approvals"].remove("clock_write")
            b = c.freeze(profile)
            rows = {r["trial"]: r["status"] for r in c.evaluate(b, c.model_records(b))["rows"]}
            self.assertEqual(rows[unavailable], "unavailable")
            if missing != "counter":
                self.assertEqual(rows["gpt"], "simulated")
            if missing != "partner":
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
