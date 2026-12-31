"""Offline case 75–85 coverage and independent rejection controls."""
from collections import Counter
from copy import deepcopy
from itertools import product
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
from campaign_capture import transcript
from campaign_firmware import board_header, option_flags
from campaign_options import check_direct_frame

EXERCISER, DIRECT = "", "0"
if len(sys.argv) >= 3 and not sys.argv[1].startswith("-") and sys.argv[2] in ("0", "1"):
    EXERCISER, DIRECT = sys.argv[1:3]
    del sys.argv[1:3]


class Options(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cached = patch("campaign.plan", return_value=c.plan())
        cached.start()
        cls.addClassCleanup(cached.stop)

    def test_variant_matrix(self):
        counts = Counter()
        for name, (case, part, pdi, _) in c.VARIANTS.items():
            with self.subTest(variant=name):
                profile = c.optional_profile(name)
                b = c.freeze(profile)
                records = list(c.model_records(b))
                report = c.evaluate(b, records)
                self.assertEqual((report["variant"], report["part"], report["pdi"]), (name, part, pdi))
                self.assertEqual(report["baseline"], "simulated")
                self.assertFalse(report["physical_credit"])
                self.assertEqual(set(report["proof"]), {"65", str(case)})
                self.assertTrue(all(r["status"] in ("simulated", "unknown", "unsupported")
                                    for r in report["rows"]))
                crossed = dict(records[4], tag=dict(records[4]["tag"], build="different-build"))
                self.assertEqual(c.evaluate(b, [*records[:4], crossed])["first_failure"], 2)
                for i, t in enumerate(b["requests"]):
                    if t.get("blocked"):
                        self.assertNotIn("send", t)
                        continue
                    data = c.observation(profile, t)
                    c.compare_capture(profile, t, data)
                    if "measured_hz" in data:
                        with self.assertRaises(ValueError):
                            c.compare_capture(profile, t, dict(data, measured_hz=profile["ceiling_hz"] + 1))
                    for key in ("current_peak_ua", "pad_contention_ps"):
                        if key in data:
                            wrong = dict(data, **{key: 10**9})
                            with self.assertRaises(ValueError):
                                c.compare_capture(profile, t, wrong)
                    del data[next(iter(t["expected"]))]
                    with self.assertRaises(ValueError):
                        c.compare_capture(profile, t, data)
                    counts[case] += i != 0
                header = board_header(b)
                self.assertEqual("campaignSeal" in header, profile["adapter"].startswith("s3-"))
                if profile["adapter"] == "s3-hbi":
                    self.assertIn(", std::nullopt", next(line for line in header.splitlines()
                                                         if "optionStartup{" in line))
                if not profile["adapter"].startswith("s3-"):
                    self.assertEqual(option_flags(profile), ["LAN925X_NO_DRIVER=ON"])
                    self.assertFalse(any(t.get("send") for t in b["requests"]))
        self.assertEqual(set(counts), set(range(75, 86)))
        self.assertEqual(len([v for v in c.VARIANTS if v.startswith("emulation-")]), 12)
        self.assertEqual(len([v for v in c.VARIANTS if v.startswith("beckhoff-")]), 64)
        self.assertEqual(len(c.VARIANTS), 234)
        self.assertEqual(sum(counts.values()), 2537)

    def test_substituted_profile(self):
        for case in range(75, 86):
            name = next(n for n, v in c.VARIANTS.items() if v[0] == case)
            a = c.optional_profile(name)
            b = c.optional_profile(name)
            b["board"] = "synthetic independent board"
            b["silicon"] += 1
            old, new = c.freeze(a), c.freeze(b)
            with self.subTest(case=case):
                bad = c.evaluate(new,c.model_records(old))
                self.assertEqual(bad["first_failure"], 1)
                self.assertTrue(all(row["status"] == "stopped" for row in bad["rows"][1:]))
                self.assertNotEqual(old["seal"], new["seal"])
                # Import a capture under the new outer tag. An otherwise
                # identical trace must still identify its original source.
                records = list(c.model_records(new))
                records[6]["observation"] = c.observation(a, old["requests"][1])
                self.assertEqual(c.evaluate(new, records)["first_failure"], 2)

    def test_same_board_changed_wiring_or_image(self):
        p = c.optional_profile("phy-9253")
        original = c.freeze(p)
        old_trace = c.observation(p, original["requests"][1])
        for change in (dict(pins=dict(p["pins"], sck=18)), dict(image=p["image"][:-2] + "cc")):
            with self.subTest(field=next(iter(change))):
                b = c.freeze(dict(p, **change))
                records = list(c.model_records(b))
                report = c.evaluate(b, records)
                self.assertIsNone(report["first_failure"])
                self.assertEqual(records[6]["observation"]["capture"]["profile_ref"], report["profile_ref"])
                records[6]["observation"] = old_trace
                self.assertEqual(c.evaluate(b, records)["first_failure"], 2)

    def test_single_latch_address_pins(self):
        for variant, last in (("hbi-9252-88-fixed", 11), ("hbi-9254-90-open-drain", 14)):
            p = c.optional_profile(variant)
            for bit in range(8, last + 1):
                key = f"ad{bit}"
                with self.subTest(variant=variant, pin=key):
                    self.assertEqual(p["directions"][key], "out")
                    missing = deepcopy(p)
                    del missing["pins"][key]
                    with self.assertRaises(ValueError):
                        c.freeze(missing)
                    reversed_pin = deepcopy(p)
                    reversed_pin["directions"][key] = "in"
                    with self.assertRaises(ValueError):
                        c.freeze(reversed_pin)

    def test_isolation_and_permission(self):
        for variant, name, permission in (
                ("phy-9253", "phy-0-force-100-full-partner", "link"),
                ("word-9252", "eeprom-write-once", "eeprom"),
                ("word-9254", "eeprom-write-once", "power"),
                ("wake-9253-irq", "wake-1-d1-link-down", "link"),
                ("beckhoff-9253-000-5", "beckhoff-event", "irq"),
                ("beckhoff-9253-000", "beckhoff-missing-final-ff", "bench"),
                ("emulation-9254-0", "emulation-missing-answer", "bus-fault"),
                ("digital-9254", "digital-link-loss", "link"),
                ("board-9252-fiber", "board-power-loss", "power"),
                ("board-9254-mii", "board-scan", "scan")):
            p = c.optional_profile(variant)
            p["approvals"].remove(permission)
            b = c.freeze(p)
            t = next(t for t in b["requests"] if t["name"] == name)
            with self.subTest(variant=variant):
                self.assertEqual(t["blocked"], "not-authorized")
                self.assertNotIn("send", t)
                self.assertNotIn(name, b["vectors"])
                if p["adapter"].startswith("s3-"):
                    table = board_header(b).split("campaignTrials[]{")[1].splitlines()
                    self.assertEqual(table[t["request"]].strip(), "{},")
                if permission == "bench":
                    self.assertNotIn("LAN925X_BENCH_FRAME=ON", option_flags(p))
                if variant == "phy-9253":
                    self.assertEqual(b["requests"][-1]["blocked"], "unknown")
                if variant == "emulation-9254-0":
                    self.assertFalse(any(t.get("send") for t in b["requests"]
                                         if "retire-revalidate" in t["name"]))
                    self.assertEqual(c.evaluate(b, c.model_records(b))["baseline"], "blocked")
        for variant in ("direct-9253-10", "emulation-9254-5", "lanes-9252-80-sqi"):
            p = c.optional_profile(variant)
            image = bytearray.fromhex(p["image"])
            image[6] = 1
            image[14] = c.image_crc(image)
            p["image"] = image.hex()
            with self.assertRaises(ValueError):
                c.freeze(p)

    def test_preflight_interlocks(self):
        for variant, name, condition in (
                ("word-9254", "eeprom-write-once", "sacrificial_media"),
                ("word-9254", "eeprom-write-once", "backup_restore_verified"),
                ("direct-9254-10", "direct-manager", "peer_handoff_complete"),
                ("rates-9253-waitack", "rate-waitack-transfer", "wait_margin_measured"),
                ("hbi-9254-93-push-pull", "hbi-first-read", "strobes_inactive_during_boot"),
                ("emulation-9253-0", "emulation-initial", "csr_tail_at_most_2us_verified"),
                ("board-9254-mii", "board-scan", "test_mode_isolated"),
                ("board-9254-mii", "board-scan-boot", "scan_disconnected")):
            b = c.freeze(c.optional_profile(variant))
            records = list(c.model_records(b))
            i = next(i for i, r in enumerate(records) if r["tag"]["name"] == name)
            with self.subTest(variant=variant, condition=condition):
                self.assertEqual(c.evaluate(b, records[:i+1], issue=True), records[i+1])
                self.assertTrue(records[i]["preflight"][condition])
                records[i]["preflight"][condition] = False
                with self.assertRaises(ValueError):
                    c.evaluate(b, records[:i+1], issue=True)
        b = c.freeze(c.optional_profile("rates-9253-waitack"))
        for key, bad in (("idle_mv", 2500), ("asserted_mv", 400), ("margin_ns", 5)):
            records = list(c.model_records(b))
            records[4]["setup"]["option_setup"]["wait_electrical"][key] = bad
            with self.assertRaises(ValueError):
                c.evaluate(b, records[:5], issue=True)
        records = list(c.model_records(b))
        records[6]["observation"]["pull_ohms"] = 9000
        self.assertEqual(c.evaluate(b, records)["first_failure"], 2)

    def test_no_selector_before_setup(self):
        for name, key, wrong in (("rates-9254-waitack", "wait_electrical", {}),
                                 ("direct-9254-10", "pin_directions", {"miso": "out"}),
                                 ("word-9254", "supply_limit_ua", 180001),
                                 ("beckhoff-9253-000", "reader_hex", "00")):
            b = c.freeze(c.optional_profile(name))
            records = list(c.model_records(b))
            with self.subTest(variant=name):
                self.assertTrue(c.evaluate(b, records[:5], issue=True)["commands"])
                records[4]["setup"]["option_setup"][key] = wrong
                with self.assertRaises(ValueError):
                    c.evaluate(b, records[:5], issue=True)
        for key, value in (("equipment", "programmer"), ("approvals", "eeprom-change")):
            p = c.optional_profile("word-9254")
            p[key].remove(value)
            b = c.freeze(p)
            self.assertTrue(all("send" not in t for t in b["requests"][1:]))
            self.assertEqual(b["requests"][1]["blocked"], "not-fitted" if key == "equipment" else "not-authorized")

    def test_exact_word_bounds(self):
        p = c.optional_profile("word-9254")
        opt = p["option"]
        end = len(p["image"]) // 4
        for word in (opt["protected_words"], end - 1):
            opt["word"] = word
            b = c.freeze(p)
            t = next(t for t in b["requests"] if t["name"] == "eeprom-write-once")
            data = c.observation(p, t)
            before = bytes.fromhex(p["image"])
            at = 2 * word
            self.assertEqual(bytes.fromhex(data["readback_hex"]),
                             before[:at] + b"\xa5\x5a" + before[at + 2:])
        for key, bad in (("word", end), ("word", 31), ("word", -1), ("protected_words", 0),
                         ("protected_words", end), ("replacement", 0), ("replacement", 65536)):
            with self.subTest(field=key, bad=bad), self.assertRaises(ValueError):
                c.freeze(dict(p, option=dict(opt, **{key: bad})))

    def test_pme_output_conflicts(self):
        for part in (9253, 9254):
            for output, byte, mask in (("errled", 11, 0x40), ("sync0", 3, 0x04), ("sync1", 3, 0x40)):
                for route in ("irq", "errled", "sync0", "sync1"):
                    p = c.optional_profile(f"wake-{part}-{route}")
                    image = bytearray.fromhex(p["image"])
                    image[byte] |= mask
                    image[14] = c.image_crc(image)
                    p["image"] = image.hex()
                    with self.subTest(part=part, output=output, route=route):
                        if route == output:
                            with self.assertRaises(ValueError):
                                c.freeze(p)
                        else:
                            c.freeze(p)

    def test_direct_wire(self):
        for variant, (case, _, _, selection) in c.VARIANTS.items():
            if case not in (78, 79):
                continue
            p = c.optional_profile(variant)
            for t in c.freeze(p)["requests"]:
                if t["case"] != case:
                    continue
                data = c.observation(p, t)
                ram = t["name"] == "direct-process-ram" or t["name"] == f"rate-{selection}-transfer"
                with self.subTest(variant=variant, trial=t["name"]):
                    if ram:
                        frame = "0b5100800100" + "00" * 128 if selection == "long" else "0b51001000" + "00" * 16
                        self.assertEqual(data["mosi"], frame)
                        self.assertTrue(data["write_hex"].startswith("02d1001f304152"))
                        self.assertEqual(len(data["following_wait_ps"]), 31 if selection == "long" else 3)
                    elif t["name"] == "rate-waitack-stuck":
                        self.assertEqual(data["mosi"], "0b51001000")
                        self.assertEqual((data["payload_hex"], data["peer_hex"], data["wait_ack_ns"]), ("", "", -1))
                    elif t["name"] == "direct-interrupt-transfer":
                        self.assertEqual(data["mosi"], "0b51001000" + "00" * 16)
                    elif t["name"] == "direct-interrupt-write":
                        self.assertEqual(data["mosi"], "02d1001f30415263748596a7b8c9daebfc0d1e")
                    else:
                        self.assertEqual(data["mosi"], "033064000000ff")
                        self.assertEqual((data["internal_wait_ps"], data["write_to_read_ns"]), (0, 0))
                        self.assertNotIn("wait_assert_ns", data)
                # The declared measurement uncertainty leaves no margin at the exact limits.
                bad = [("setup_ns", 0), ("hold_ns", 0), ("setup_ns", 10**9), ("hold_ns", 10**9)]
                if ram:
                    waits = data["following_wait_ps"]
                    bad.extend([("following_wait_ps", waits[:-1]), ("following_wait_ps", [*waits[:-1], 610000]),
                                ("write_hex", "025100" + data["payload_hex"])])
                    bad.extend([("internal_wait_ps", 450_000), ("internal_wait_ps", 610_000),
                                ("internal_wait_ps", 620_000), ("write_to_read_ns", 490),
                                ("write_to_read_ns", 10**10), ("mosi", "0b41" + data["mosi"][4:])])
                    if selection in ("pause", "waitack"):
                        bad.extend([("internal_wait_ps", 900_000), ("active_ps", 16_800_000)])
                    else:
                        bad.append(("internal_wait_ps", 1_500_000))
                    if selection == "waitack":
                        with self.assertRaisesRegex(ValueError, "before ACK"):
                            c.compare_capture(p, t, dict(data, internal_wait_ps=1_905_000, wait_ack_ns=1998))
                        # A pulse still active after the GPIO guard can be observed.
                        c.compare_capture(p, t, dict(data, internal_wait_ps=2_200_000, wait_ack_ns=1850))
                        with self.assertRaisesRegex(ValueError, "missed WAIT"):
                            c.compare_capture(p, t, dict(data, internal_wait_ps=1_905_000, wait_ack_ns=800))
                else:
                    bad.append(("internal_wait_ps", 650_000))
                if t["name"] == "rate-waitack-stuck":
                    bad.extend([("mosi", "0b5100100000"), ("payload_hex", "00"), ("wait_ack_ns", 800)])
                if "wait_assert_ns" in data:
                    bad.extend([("wait_assert_ns", 15), ("wait_ack_ns", p["option"]["limits"]["wait_max_ns"])])
                for key, value in bad:
                    with self.subTest(variant=variant, trial=t["name"], field=key, value=value):
                        with self.assertRaises(ValueError):
                            c.compare_capture(p, t, dict(data, **{key: value}))

    def test_direct_clock_ceiling_and_port_delays(self):
        for variant, short in (("direct-9253-10", 895), ("direct-9254-12", 745), ("rates-9254-higher", 670)):
            p = c.optional_profile(variant)
            p["limits"]["clock_error_ppm"] = 10000
            t = next(t for t in c.freeze(p)["requests"] if t["name"] in ("direct-process-ram", "rate-higher-transfer"))
            data = c.observation(p, t)
            c.compare_capture(p, t, data)
            with self.subTest(variant=variant), self.assertRaises(ValueError):
                c.compare_capture(p, t, dict(data, internal_wait_ps=short * 1000))
            if p["adapter"] == "s3-spi2":
                with self.assertRaises(ValueError):
                    c.compare_capture(p, t, dict(data, write_to_read_ns=500))
                with self.assertRaises(ValueError):
                    c.compare_capture(p, t, dict(data, active_ps=len(data["mosi"]) * 4 * 10**12 // p["hz"]))
            else:
                c.compare_capture(p, t, dict(data, write_to_read_ns=500))
            if variant == "direct-9253-10":
                # The same 895 ns is within 1% when the board admits a faster clock.
                p["ceiling_hz"] = 12_000_000
                with self.assertRaises(ValueError):
                    c.compare_capture(p, t, data)
                t = next(t for t in c.freeze(p)["requests"] if t["name"] == "direct-process-ram")
                faster = dict(c.observation(p, t), internal_wait_ps=895_000,
                              measured_hz=10_055_866, shortest_half_ps=49_722)
                c.compare_capture(p, t, faster)

    def test_direct_interval_admission(self):
        # The largest uncertainty that leaves one passing value of the nine-clock interval.
        for variant, largest, first, last in (
                ("direct-9253-12", 187, 750374, 750376), ("direct-9254-12", 187, 750374, 750376),
                ("rates-9253-higher", 168, 675337, 675339), ("rates-9254-higher", 168, 675337, 675339),
                ("direct-9253-10", 225, 900450, 900450), ("direct-9254-10", 225, 900450, 900450)):
            p = c.optional_profile(variant)
            p["limits"]["uncertainty_ps"] = largest
            ram = next(t for t in c.freeze(p)["requests"] if t["args"][:1] == [8])
            data = c.observation(p, ram)
            for value in (first, last):
                c.compare_capture(p, ram, dict(data, internal_wait_ps=value))
            for value in (first - 1, last + 1):
                with self.subTest(variant=variant, value=value), self.assertRaisesRegex(ValueError, "first sample"):
                    c.compare_capture(p, ram, dict(data, internal_wait_ps=value))
            p["limits"]["uncertainty_ps"] = largest + 1
            with self.subTest(variant=variant), self.assertRaisesRegex(
                    ValueError, f"{ram['name']}: no first sample interval .*the largest that works is {largest}$"):
                c.freeze(p)
            if variant == "direct-9253-12":
                p["limits"]["uncertainty_ps"] = largest
                for value, reason in ((2667041, ""), (2668962, ""), (2667040, "early following"),
                                      (2668963, "unexpected clock stop")):
                    capture = dict(data, following_wait_ps=[data["following_wait_ps"][0], value, value])
                    if not reason:
                        c.compare_capture(p, ram, capture)
                    else:
                        with self.subTest(value=value), self.assertRaisesRegex(ValueError, reason):
                            c.compare_capture(p, ram, capture)
        # A higher admitted clock lowers the bound, so more uncertainty fits.
        p = c.optional_profile("direct-9254-10")
        p["ceiling_hz"] = 12_000_000
        p["limits"]["uncertainty_ps"] = 449
        c.freeze(p)
        p["limits"]["uncertainty_ps"] = 450
        with self.assertRaisesRegex(ValueError, "the largest that works is 449$"):
            c.freeze(p)
        p["limits"].update(uncertainty_ps=1, clock_error_ppm=1)
        p["ceiling_hz"] = 10_000_000
        with self.assertRaisesRegex(ValueError, "no uncertainty works$"):
            c.freeze(p)
        # Declared clock stops have no upper bound, and register frames have no such interval.
        for variant in ("rates-9254-pause", "rates-9254-waitack", "lanes-9254-82-sqi", "word-9254"):
            p = c.optional_profile(variant)
            p["limits"]["uncertainty_ps"] = 400
            with self.subTest(variant=variant):
                c.freeze(p)

    def test_direct_interval_agreement(self):
        # Admission refuses exactly the profiles for which the comparison accepts no interval.
        for variant in ("direct-9253-12", "rates-9254-long", "rates-9254-higher"):
            for ppm, uncertainty in product((1, 50, 1000), (1, 9, 10, 187, 188, 999)):
                p = c.optional_profile(variant)
                p["limits"].update(uncertainty_ps=uncertainty, clock_error_ppm=ppm)
                with patch("campaign.check_intervals"):
                    t = next(t for t in c.freeze(p)["requests"] if t["args"][:1] == [8])
                data = c.observation(p, t)
                shortest = 9 * 10**12 // p["hz"]
                accepted = 0
                for value in range(shortest, shortest + 2010):
                    try:
                        check_direct_frame(p, t, dict(data, internal_wait_ps=value), "", 2 * uncertainty / 1000)
                        accepted += 1
                    except ValueError:
                        pass
                with self.subTest(variant=variant, ppm=ppm, uncertainty=uncertainty):
                    if accepted:
                        c.admit(p)
                    else:
                        with self.assertRaisesRegex(ValueError, "no first sample interval"):
                            c.admit(p)

    def test_direct_transcripts(self):
        wait = "rates-9253-waitack"
        for variant, name, op, address, count, code in (
                (wait, "rate-waitack-transfer", 17, 0x1100, 21, 1),
                (wait, "rate-waitack-stuck", 17, 0x1100, 5, 12),
                (wait, "rate-waitack-retire-revalidate", 92, 0x0E04, 120, 1),
                ("rates-9254-setcfg", "rate-setcfg-reset-defaults", 92, 0x0E04, 113, 1),
                ("rates-9254-long", "rate-long-transfer", 17, 0x1100, 134, 1),
                ("direct-9254-10", "direct-interrupt-transfer", 17, 0x1100, 21, 6)):
            p = c.optional_profile(variant)
            b = c.freeze(p)
            t = next(t for t in b["requests"] if t["name"] == name)
            tag = dict(c.identity(b, t), boot=87000, generation=0)
            data = c.observation(p, t)
            lines = [f"campaign {b['seal']} {p['firmware']} 87000 0", "SPI2 init=0 actual=10000 kHz",
                     f"request {t['request']}"]
            if code != 1:
                lines.append("cut armed")
            elif op == 17:
                lines.append("data " + data["payload_hex"])
            def check(operation=op, phase=21, status=code, offset=address, size=count, effect=1,
                      deadline=int(code == 6), generation=0, flags="0000000000"):
                result = (f"op={operation} phase={phase} code={status} offset={offset} tx={size} rx={size} "
                          f"native=0 cleanup=0 late={deadline} effect={effect} generationChanged={generation} "
                          f"invalidTime=0 deadlineReached={deadline} open={flags}")
                transcript(p, t, tag, data, lines + [result])

            check()
            bad = [dict(offset=4096), dict(operation=18), dict(size=6), dict(effect=0), dict(status=16, size=0)]
            if op == 92:
                # Extra BYTE_TEST/HW_CFG reads and DL/EEPROM pairs are bounded.
                for extra in (7, 16, 210):
                    check(size=count + extra)
                bad.extend([dict(size=count + 1), dict(size=count + 217)])
            if code == 6:
                write = dict(operation=18, phase=22, size=19)
                with self.assertRaises(ValueError):
                    check(**write, flags="0000010000")
                write_trial = next(r for r in b["requests"] if r["name"] == "direct-interrupt-write")
                old_t, old_lines = t, lines
                t = write_trial
                lines = [*lines[:2], f"request {t['request']}", "cut armed"]
                check(**write, flags="0000010000")
                with self.assertRaises(ValueError):
                    check(**write)
                t, lines = old_t, old_lines
                bad.extend([write, dict(status=9), dict(status=7, generation=1, deadline=0), dict(deadline=0)])
            for changes in bad:
                with self.subTest(trial=name, changes=changes), self.assertRaises(ValueError):
                    check(**changes)

    def test_word_readback_repeats(self):
        p = c.optional_profile("word-9254")
        b = c.freeze(p)
        t = next(t for t in b["requests"] if t["name"] == "eeprom-write-once")
        tag = dict(c.identity(b,t), boot=53, generation=0)
        data = c.observation(p,t)
        def lines(count):
            return [f"campaign {b['seal']} {p['firmware']} 53 0", "SPI2 init=0 actual=20000 kHz",
                    f"request {t['request']}", f"word 48 0 23205 2 {count}",
                    "op=65 phase=7 code=1 offset=768 tx=8400 rx=8400 native=0 cleanup=0 late=0 effect=1 "
                    "generationChanged=0 invalidTime=0 deadlineReached=0 open=0000000000"]
        for count in (0, 1, 15):
            trace = dict(data,commands=[1, 2] + [1] * (1 + count))
            with self.subTest(count=count):
                c.compare_capture(p,t,trace)
                transcript(p,t,tag,trace,lines(count))
                with self.assertRaises(ValueError):
                    transcript(p,t,tag,trace,lines(count ^ 1))
        for commands in ([1, 2], [1, 2, 1, 2, 1], [1, 2, 1, 4], [1, 2] + [1] * 17, [1, 1, 2, 1],
                         [1, 2, True]):
            trace = dict(data,commands=commands)
            with self.subTest(commands=commands):
                with self.assertRaises(ValueError):
                    c.compare_capture(p,t,trace)
                with self.assertRaises(ValueError):
                    transcript(p,t,tag,trace,lines(len(commands)-3))

    def test_partial_lost_and_restoration(self):
        b = c.freeze(c.optional_profile("word-9254"))
        records = list(c.model_records(b))
        idx = next(i for i, r in enumerate(records)
                   if r["event"] == "request" and r["tag"]["name"] == "eeprom-write-once")
        for cut in (idx + 1, idx + 2):
            with self.subTest(cut=cut):
                self.assertEqual(c.evaluate(b, records[:cut])["first_failure"], records[idx]["tag"]["request"])
                with self.assertRaises(ValueError):
                    c.evaluate(b, records[:cut], issue=True)
        for key, wrong in (("retries", 1), ("effect_state", "possible"),
                           ("readback_hex", "00"), ("commands", [1, 2, 2, 1])):
            altered = deepcopy(records)
            altered[idx + 1]["observation"][key] = wrong
            self.assertEqual(c.evaluate(b, altered)["first_failure"], records[idx]["tag"]["request"])
        altered = deepcopy(records)
        altered[idx + 2]["after"]["eeprom_image"] = "00"
        self.assertEqual(c.evaluate(b, altered)["first_failure"], records[idx]["tag"]["request"])
        for key in ("equipment_backup_hex", "readback_hex", "restored_hex"):
            altered = deepcopy(records)
            observation = altered[idx + 1]["observation"]
            dump = bytearray.fromhex(observation[key])
            dump[2 * b["profile"]["option"]["word"] + 2] ^= 1
            observation[key] = dump.hex()
            with self.subTest(corruption=key):
                self.assertEqual(c.evaluate(b, altered)["first_failure"], records[idx]["tag"]["request"])

    def test_retirement_link_and_uncertain_mode(self):
        for variant in ("direct-9254-10", "rates-9253-waitack", "lanes-9252-80-sqi",
                        "hbi-9254-93-fixed", "emulation-9254-5"):
            b = c.freeze(c.optional_profile(variant))
            records = list(c.model_records(b))
            index = next(i for i, r in enumerate(records) if r["event"] == "result"
                         and r["observation"].get("terminal") == "interrupted")
            for offset, key, bad in ((0, "last_edge_us", 1200), (0, "retries", 1),
                                     (0, "release_failures", 1), (4, "previous_boot", 1),
                                     (4, "reset_us", 1000)):
                altered = deepcopy(records)
                altered[index+offset]["observation"][key] = bad
                result = c.evaluate(b, altered)
                self.assertEqual(result["first_failure"], altered[index+offset]["tag"]["request"])

    def test_peer_zero_activity(self):
        b = c.freeze(c.optional_profile("digital-9254"))
        records = list(c.model_records(b))
        records[6]["observation"]["host_edges"] = 1
        self.assertEqual(c.evaluate(b, records)["first_failure"], 2)
        with self.assertRaises(ValueError):
            transcript(b["profile"],b["requests"][1],records[6]["tag"],{},["unexpected HOST write"])

    def test_equipment_import(self):
        # Exercise the serial evidence schema entirely in memory. An
        # equipment-only trial has an issued record but no host lines.
        p = c.optional_profile("digital-9254")
        p.update(source="serial", order="LAN9254-TEST", errata="test-review", partner="test-peer-A")
        for key in ("board", "assembly", "schematic", "build", "profile", "run",
                    "marking", "calibration", "recovery"):
            p[key] = "test-only-" + key
        with self.assertRaises(ValueError):
            c.freeze(p)  # The pin map and medium are still synthetic.
        p["option"].update(pin_map_ref="test-only-map", medium_ref="test-only-medium")
        with self.assertRaises(ValueError):
            c.freeze(dict(p, board=" Synthetic-A"))
        b = c.freeze(p)
        with self.assertRaises(ValueError):
            list(c.model_records(b))
        ledger, rows = {}, []
        for t in b["requests"]:
            tag = dict(c.identity(b, t), boot=10000 + t["request"], generation=0)
            saved = c.saved_state(p, t)
            rows.append(dict(event="admit", tag=tag, setup=c.observation(p, b["requests"][0]),
                             preflight=t["preflight"], greeting="", saved=saved))
            request = c.evaluate(b, rows, issue=True, issued=ledger.get)
            self.assertEqual(request["commands"], [])
            ledger[t["request"]] = request
            rows.extend([request, dict(event="result", tag=tag, observation=c.observation(p, t),
                                       elapsed_ms=7000, transcript=[]),
                         dict(event="restore", tag=tag, before=saved, after=saved, isolated=True,
                              retired=True, owner_released=True)])
        report = c.evaluate(b, rows, issued=ledger.get)
        self.assertEqual(report["baseline"], "compared")
        self.assertFalse(report["physical_credit"])
        rows[-2]["transcript"] = ["unexpected target activity"]
        self.assertEqual(c.evaluate(b, rows, issued=ledger.get)["first_failure"], len(ledger))
        rows[-2]["transcript"] = []
        del ledger[2]
        self.assertEqual(c.evaluate(b, rows, issued=ledger.get)["first_failure"], 2)

    def test_optional_transcript(self):
        printed = []
        if EXERCISER:
            run = subprocess.run([EXERCISER, "--refusal-replay"], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stderr)
            printed = run.stdout.splitlines()
        tail = ("offset=0 tx=0 rx=0 native=0 cleanup=0 late=0 effect=0 "
                "generationChanged=0 invalidTime=0 deadlineReached=0 open=0000000000")
        for variant in c.VARIANTS:
            if not variant.startswith(("beckhoff-", "emulation-")):
                continue
            p = c.optional_profile(variant)
            if not p["adapter"].startswith("s3-"):
                continue
            b = c.freeze(p)
            op, code = (1, 3) if variant.startswith("beckhoff-") else (93, 0)
            t = next(t for t in b["requests"] if t["name"].endswith(("wrong-interface", "external-straps")))
            tag = dict(c.identity(b,t), boot=87000, generation=0)
            data = c.observation(p,t)
            prefix = [f"campaign {b['seal']} {p['firmware']} 87000 0", f"request {t['request']}"]
            result = f"op={op} phase=0 code={code} {tail}"
            with self.subTest(variant=variant):
                if len(printed) == 3:
                    actual = printed[0 if op == 1 else 2 if p["adapter"] == "s3-hbi" else 1]
                    # The all-features host build inserts LaneMode before EmulationPoll.
                    if op == 93 and actual.startswith("op=94 "):
                        self.assertEqual(actual, f"op=94 phase=0 code=0 {tail}")
                        with self.assertRaises(ValueError):
                            transcript(p,t,tag,data,[*prefix, actual])
                    else:
                        self.assertEqual(actual, result)
                        transcript(p,t,tag,data,[*prefix, actual])
                transcript(p,t,tag,data,[*prefix, result])
                traffic = tail.replace("tx=0 rx=0", "tx=28 rx=28").replace("effect=0", "effect=1")
                accepted = f"op={op} phase=7 code=1 {traffic}"
                with self.assertRaises(ValueError):
                    transcript(p,t,tag,dict(data,terminal="completed"),[*prefix, accepted])
                for bad in (prefix, prefix[:1] + ["SPI2 init=0 actual=10000 kHz", prefix[-1], result],
                            [*prefix, "op=0 phase=0 code=0 " + tail],
                            [*prefix, f"op={op} phase=0 code=1 {tail}"],
                            [*prefix, result.replace("tx=0", "tx=8")],
                            [*prefix, result.replace("cleanup=0", "cleanup=-4")]):
                    with self.assertRaises(ValueError):
                        transcript(p,t,tag,data,bad)
                if op == 93:
                    stopped = next(t for t in b["requests"] if t["name"] == "emulation-host-stopped")
                    quiet = c.observation(p,stopped)
                    self.assertEqual(stopped["action"], "External")
                    self.assertEqual(quiet["terminal"], "completed")
                    transcript(p,stopped,{},quiet,[])
                    with self.assertRaises(ValueError):
                        transcript(p,stopped,{},quiet,[result])

    def test_missing_answer_keeps_outstanding_command(self):
        p = c.optional_profile("emulation-9254-0")
        b = c.freeze(p)
        t = next(t for t in b["requests"] if t["name"] == "emulation-missing-answer")
        tag = dict(c.identity(b,t), boot=87000, generation=0)
        data = c.observation(p,t)
        lines = [f"campaign {b['seal']} {p['firmware']} 87000 0", "SPI2 init=0 actual=20000 kHz",
                 f"request {t['request']}", "eeprom 4 0", "eeprom 4 4", "peer ready", "eeprom 1 16",
                 "op=93 phase=7 code=6 offset=768 tx=84 rx=84 native=0 cleanup=0 late=0 effect=1 "
                 "generationChanged=0 invalidTime=0 deadlineReached=1 open=0000000100"]
        transcript(p,t,tag,data,lines)
        for before, after in (("open=0000000100", "open=0000000000"),
                              ("deadlineReached=1", "deadlineReached=0"),
                              ("code=6", "code=9"), ("native=0", "native=-1")):
            with self.assertRaises(ValueError):
                transcript(p,t,tag,data,[*lines[:-1], lines[-1].replace(before,after)])

    @unittest.skipUnless(EXERCISER, "requires registered exerciser target")
    def test_dispatcher_replay(self):
        run = subprocess.run([EXERCISER, "--option-replay"], capture_output=True, text=True, timeout=10)
        self.assertEqual(run.returncode, 0, run.stderr)
        if DIRECT == "0":
            self.assertEqual(run.stdout, "")
            return
        p = c.optional_profile("direct-9254-10")
        b = c.freeze(p)
        bodies = run.stdout.split("trial ")[1:]
        self.assertEqual(len(bodies), 5)
        for body, name in zip(bodies, ("startup-blocking", "user-ram", "process-ram",
                                       "interrupt-transfer", "interrupt-write")):
            t = next(t for t in b["requests"] if t["name"] == "direct-" + name)
            tag = dict(c.identity(b, t), boot=87000, generation=0)
            data = c.observation(p, t)
            transcript(p, t, tag, data, [f"campaign {b['seal']} {p['firmware']} 87000 0",
                                       "SPI2 init=0 actual=10000 kHz", f"request {t['request']}",
                                       *body.splitlines()[1:]])

    @unittest.skipUnless(EXERCISER, "requires registered exerciser target")
    def test_word_dispatcher_replay(self):
        run = subprocess.run([EXERCISER, "--word-replay"], capture_output=True, text=True, timeout=10)
        self.assertEqual(run.returncode, 0, run.stderr)
        if run.stdout == "EEPROM write disabled\n":
            return
        p = c.optional_profile("word-9254")
        b = c.freeze(p)
        bodies = run.stdout.split("trial ")[1:]
        self.assertEqual(len(bodies), 5)
        for body, name in zip(bodies, ("unowned", "write-once", "reload-once", "protected", "busy")):
            t = next(t for t in b["requests"] if t["name"] == "eeprom-" + name)
            tag = dict(c.identity(b,t), boot=87000, generation=0)
            data = c.observation(p,t)
            if name == "write-once":
                data["commands"] = [1, 2, 1, 1, 1, 1]
            lines = [f"campaign {b['seal']} {p['firmware']} 87000 0", "SPI2 init=0 actual=20000 kHz",
                     f"request {t['request']}", *body.splitlines()[1:]]
            with self.subTest(name=name):
                self.assertEqual(len(lines[3].split()), 6)
                transcript(p,t,tag,data,lines)
                short = lines[-1].split("tx=")[0] + "tx=7 rx=7 native=" + lines[-1].split("native=")[1]
                with self.assertRaises(ValueError):
                    transcript(p,t,tag,data,[*lines[:-1], short])

    def test_recovery_refused_before_issue(self):
        b = c.freeze(c.optional_profile("direct-9254-10"))
        records = list(c.model_records(b))
        idx = next(i for i, record in enumerate(records)
                   if record["event"] == "admit" and "previous_boot" in record)
        prefix = records[:idx+1]
        self.assertEqual(c.evaluate(b, prefix, issue=True), records[idx+1])
        for key, bad in (("previous_boot", 1), ("reset_us", 1000)):
            altered = deepcopy(prefix)
            altered[-1][key] = bad
            with self.assertRaises(ValueError):
                c.evaluate(b, altered, issue=True)

    def test_equipment_vectors(self):
        for variant, name, key, wrong in (
                ("phy-9253", "phy-0-near-10-partner", "core_control_writes", [0x3300]),
                ("phy-9253", "phy-0-near-10-partner", "decoded_cm", -1),
                ("word-9253", "eeprom-busy", "validation_begins_us", -1),
                ("phy-9252", "phy-1-refuse-link-up", "pdi_test_launches", 1),
                ("wake-9252-irq", "wake-d3-access-reset-ctl", "mosi", "0300f800000000"),
                ("digital-9254", "digital-walking-out", "peer_patterns", [0, 1, 2, 0]),
                ("digital-9253", "digital-reset", "pads_after_reset_or_link", []),
                ("digital-9252", "digital-link-loss", "active_ps", 1),
                ("board-9254-copper", "board-boot", "active_ps", 500),
                ("direct-9254-12", "direct-manager", "peer_image_hex", "00" * 16),
                ("beckhoff-9253-010", "beckhoff-no-wait-byte", "address_to_data_ns", 240),
                ("beckhoff-9253-010", "beckhoff-no-wait-byte", "mosi", "832624000000ff"),
                ("beckhoff-9253-000-5", "beckhoff-event", "event_hex", "000000"),
                ("lanes-9252-80-sqi", "lane-sqi-ambiguous", "transitions_hex", ["38", "ff"]),
                ("lanes-9253-82-sqi", "lane-sqi-transfer-restore", "active_ps", 100000),
                ("lanes-9253-82-sqi", "lane-sqi-transfer-restore", "shortest_half_ps", 5500),
                ("direct-9253-10", "direct-wire", "receiver_margin_ps", 1000),
                ("beckhoff-9254-000-5", "beckhoff-event", "cs_idle_ps", 50000),
                ("hbi-9254-95-open-drain", "hbi-byte-enables", "index_words", [0xf80, 0xf81]),
                ("hbi-9254-95-open-drain", "hbi-startup", "bootstrap_index_write_ns", 560),
                ("hbi-9254-92-open-drain", "hbi-first-read", "bootstrap_strobe_ns", 240),
                ("hbi-9254-93-open-drain", "hbi-first-read", "handshake", [1, 0]),
                ("hbi-9254-93-open-drain", "hbi-first-write", "strobe_ns", 100),
                ("hbi-9254-93-open-drain", "hbi-ram", "host_release_ns", 9),
                ("hbi-9254-93-push-pull", "hbi-byte-enables", "user_ram", [[1, 0x10, 0xa5, 0x10]]),
                ("wake-9253-irq", "wake-0-d1-near-match", "wake_edge_us", 1800),
                ("emulation-9254-0", "emulation-reload", "bootstrap_commands", []),
                ("emulation-9254-3", "emulation-reload", "payload_end_us", 105),
                ("emulation-9254-5", "emulation-external-straps", "active_ps", -1),
                ("emulation-9253-2", "emulation-reset-mid-load", "reset_during_load_us", 1),
                ("board-9254-mii", "board-reset", "reset_hold_us", 1),
                ("board-9252-fiber", "board-boot", "fx_strap_mv", [1500, 3300, 3300])):
            p = c.optional_profile(variant)
            b = c.freeze(p)
            t = next(t for t in b["requests"] if t["name"] == name)
            data = c.observation(p, t)
            with self.subTest(variant=variant, trial=name):
                c.compare_capture(p, t, data)
                self.assertIn(name, b["vectors"])
                with self.assertRaises(ValueError):
                    c.compare_capture(p, t, dict(data, **{key: wrong}))
        p = c.optional_profile("hbi-9254-93-push-pull")
        b = c.freeze(p)
        records = list(c.model_records(b))
        records[4]["setup"]["option_setup"]["wait_electrical"]["active_high"] = False
        with self.assertRaises(ValueError):
            c.evaluate(b, records[:5], issue=True)
        for variant, offset, bit in (("digital-9254", 1, 1), ("board-9252-fiber", 11, 0x80)):
            p = c.optional_profile(variant)
            image = bytearray.fromhex(p["image"])
            image[offset] ^= bit
            image[14] = c.image_crc(image)
            p["image"] = image.hex()
            with self.assertRaises(ValueError):
                c.freeze(p)

    def test_extended_phy_defaults(self):
        for variant in ("wake-9252-irq", "wake-9253-irq", "wake-9254-irq"):
            p = c.optional_profile(variant)
            for t in (t for t in c.freeze(p)["requests"] if t["name"].startswith("wake-extended")):
                data = c.observation(p, t)
                self.assertEqual(data["mmd"][:7], [[3, 5, 136], [3, 6, 16384],
                                 [7, 5, 136], [7, 6, 16384], [30, 5, 136],
                                 [30, 6, 16384], [30, 8, 32768]])
                self.assertEqual(data["mmd"][7:], [] if p["part"] == 9252 else
                                 [[3, 20, 0], [7, 60, 0], [7, 61, 0], [3, 22, 0]])
                raw = deepcopy(data)
                raw["mmd"][0][2] |= 0x8000
                c.compare_capture(p, t, raw)
                raw["mmd"][0][2] ^= 8
                with self.assertRaises(ValueError):
                    c.compare_capture(p, t, raw)


if __name__ == "__main__":
    unittest.main()
