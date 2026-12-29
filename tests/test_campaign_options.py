"""Offline case 75–85 coverage and independent rejection controls."""
from collections import Counter
from copy import deepcopy
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
from campaign_capture import transcript
from campaign_firmware import board_header, option_flags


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
                report = c.evaluate(b, c.model_records(b))
                self.assertEqual((report["variant"], report["part"], report["pdi"]), (name, part, pdi))
                self.assertEqual(report["baseline"], "simulated")
                self.assertFalse(report["physical_credit"])
                self.assertEqual(set(report["proof"]), {"65", str(case)})
                self.assertTrue(all(r["status"] in ("simulated", "unknown", "unsupported")
                                    for r in report["rows"]))
                for i, t in enumerate(b["requests"]):
                    if t.get("blocked"):
                        self.assertNotIn("send", t)
                        continue
                    data = c.observation(profile, t)
                    c.compare_capture(profile, t, data)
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
                if not profile["adapter"].startswith("s3-"):
                    self.assertEqual(option_flags(profile), ["LAN925X_NO_DRIVER=ON"])
                    self.assertFalse(any(t.get("send") for t in b["requests"]))
        self.assertEqual(set(counts), set(range(75, 86)))
        self.assertEqual(len([v for v in c.VARIANTS if v.startswith("emulation-")]), 12)
        self.assertEqual(len([v for v in c.VARIANTS if v.startswith("beckhoff-")]), 32)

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
        p = c.optional_profile("word-9254")
        p["option"]["word"] = len(p["image"]) // 4
        with self.assertRaises(ValueError):
            c.freeze(p)

    def test_errled_pme_conflict(self):
        for part in (9253, 9254):
            for route in ("irq", "errled"):
                p = c.optional_profile(f"wake-{part}-{route}")
                image = bytearray.fromhex(p["image"])
                image[11] |= 0x40  # ASIC configuration bit 14 occupies ERRLED.
                image[14] = c.image_crc(image)
                p["image"] = image.hex()
                with self.subTest(part=part, route=route):
                    if route == "errled":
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
                    else:
                        self.assertEqual(data["mosi"], "033064000000ff")
                        self.assertEqual((data["internal_wait_ns"], data["write_to_read_ns"]), (0, 0))
                # The declared measurement uncertainty leaves no margin at the exact limits.
                bad = [("setup_ns", 0), ("hold_ns", 0)]
                if ram:
                    bad.extend([("internal_wait_ns", 450), ("internal_wait_ns", 610),
                                ("internal_wait_ns", 620), ("write_to_read_ns", 490),
                                ("write_to_read_ns", 10**10), ("mosi", "0b41" + data["mosi"][4:])])
                    if selection in ("pause", "waitack"):
                        bad.extend([("internal_wait_ns", 900), ("active_ps", 16_800_000)])
                    else:
                        bad.append(("internal_wait_ns", 1500))
                    if selection == "waitack":
                        with self.assertRaisesRegex(ValueError, "before ACK"):
                            c.compare_capture(p, t, dict(data, internal_wait_ns=1905, wait_ack_ns=1998))
                        # A pulse still active after the GPIO guard can be observed.
                        c.compare_capture(p, t, dict(data, internal_wait_ns=2200, wait_ack_ns=1850))
                        with self.assertRaisesRegex(ValueError, "missed WAIT"):
                            c.compare_capture(p, t, dict(data, internal_wait_ns=1905, wait_ack_ns=800))
                else:
                    bad.append(("internal_wait_ns", 650))
                if selection == "waitack":
                    bad.extend([("wait_assert_ns", 15), ("wait_ack_ns", p["option"]["limits"]["wait_max_ns"])])
                for key, value in bad:
                    with self.subTest(variant=variant, trial=t["name"], field=key, value=value):
                        with self.assertRaises(ValueError):
                            c.compare_capture(p, t, dict(data, **{key: value}))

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

    def test_optional_transcript(self):
        b = c.freeze(c.optional_profile("beckhoff-9254-000"))
        p = b["profile"]
        trial = next(t for t in b["requests"] if t["name"] == "beckhoff-wrong-interface")
        tag = dict(c.identity(b,trial), boot=87000, generation=0)
        data = c.observation(p,trial)
        lines = [f"campaign {b['seal']} {p['firmware']} 87000 0", f"request {trial['request']}",
                 "op=0 phase=0 code=0 offset=0 tx=0 rx=0 native=0 cleanup=0 late=0 effect=0 "
                 "generationChanged=0 invalidTime=0 deadlineReached=0 open=0000000000"]
        transcript(p,trial,tag,data,lines)
        for bad in (lines[:-1], lines[:1] + ["SPI2 init=0 actual=10000 kHz"] + lines[1:],
                    lines[:-1] + [lines[-1].replace("tx=0", "tx=8")],
                    lines[:-1] + [lines[-1].replace("cleanup=0", "cleanup=-4")]):
            with self.assertRaises(ValueError):
                transcript(p,trial,tag,data,bad)


if __name__ == "__main__":
    unittest.main()
