"""Rehearse the public campaign interface without creating a transport."""
from contextlib import redirect_stdout, redirect_stderr
from copy import deepcopy
from io import StringIO
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
import campaign_bundle as cb
from lan925x_hil import main


class BundleTests(unittest.TestCase):
    def invoke(self, args, status):
        out, err = StringIO(), StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            if status == 2:
                with self.assertRaises(SystemExit) as error:
                    main(args)
                self.assertEqual(error.exception.code, 2)
            else:
                self.assertEqual(main(args), status, err.getvalue())
        return out.getvalue()

    def fixture(self, path, name, cases, variant=None):
        session = path / "sessions" / name
        session.mkdir(parents=True)
        p = c.optional_profile(variant) if variant else c.sample_profile()
        p.update(source="serial", order=f"LAN{p['part']}-TEST", errata="test-A",
                 partner="test peer", run=name)
        for key in ("board", "assembly", "schematic", "build", "profile", "marking", "calibration", "recovery"):
            p[key] = "test-fixture-" + key
        if variant:
            p["option"].update(pin_map_ref="test-map", medium_ref="test-medium")
        c.write(session / "profile.json", p)
        c.campaign("prepare", session, cases=cases)
        return session, c.read(session / "frozen.json")

    def authorize(self, manifest, seal, session, image, prerequisites=None):
        firmware = session / "firmware.bin"
        firmware.write_bytes(image)
        auth = dict(c.read(session / "authorization-template.json"), operator="test only",
                    bundle=seal, firmware_sha256=cb.file_hash(firmware),
                    prerequisites=prerequisites or {})
        c.write(session / "authorization.json", auth)
        return ["--campaign", "attend", "--workspace", str(session), "--bundle", str(manifest),
                "--bundle-digest", seal]

    def manifest(self, path, cases, fixtures):
        body = dict(format=2, sources=cb.source_inputs(), plan=c.digest(cases),
                    recipes={}, toolchains={}, images={},
                    fixtures={seal: dict(sha256=cb.sha256(image).hexdigest())
                              for seal, image in fixtures.items()})
        seal = c.digest(body)
        manifest = path / "campaign-bundle.json"
        c.write(manifest, dict(body, seal=seal))
        return manifest, seal, body

    def test_rehearsal_and_redaction(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / "rehearsal"
            args = ["--campaign", "rehearse", "--workspace", str(path)]
            with redirect_stdout(StringIO()):
                self.assertEqual(main(args), 0)
            summary = c.read(path / "campaign-summary.json")
            self.assertTrue(summary["complete"])
            self.assertFalse(summary["physical_credit"])
            self.assertEqual(set(summary["cases"]), {str(i) for i in cb.CASES})
            for n in cb.CASES:
                report = c.read(path / f"case-{n}.json")
                self.assertEqual(report["status"], "simulated")
                self.assertFalse(report["physical_credit"])
                self.assertNotIn("synthetic-A", c.encode(report))
                self.assertNotIn("reader_hex", c.encode(report))
            setup = c.read(path / "rehearsal.json")
            self.assertEqual(setup["profiles"], len(cb.BASELINES) + len(c.VARIANTS))
            self.assertIn("restart after possible effect", setup["negatives"])
            inventory = c.read(path / "trial-inventory.json")
            self.assertEqual(len(inventory), len({(r["profile"], r["request"]) for r in inventory}))
            self.assertTrue(all((r["status"] == "simulated") == bool(r["evidence"]) for r in inventory))
            clock_trials = {r["trial"] for r in inventory if r["case"] == 71 and r["status"] == "simulated"}
            self.assertTrue({"ch0-ack", "ch1-ack", "ch1-pulse", "ch1-missing", "ch1-reference-loss",
                             "ch0-rise", "ch1-fall", "ch0-pending", "clock-0910"} <= clock_trials)
            single = args[:-1] + [str(Path(work) / "single"), "--variant", "board-9252-fiber"]
            with redirect_stdout(StringIO()):
                self.assertEqual(main(single), 0)
            self.assertFalse(c.read(Path(work) / "single/campaign-summary.json")["complete"])

    def test_attended_gate_and_restart(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            cases = cb.recipe_plan()
            session, b = self.fixture(path, "synthetic-gate", cases)
            other, b2 = self.fixture(path, "new-session", cases)
            p = b["profile"]
            image = b"\xe9campaign %s %lu" + b["seal"].encode()
            other_image = b"\xe9campaign %s %lu" + b2["seal"].encode()
            manifest, seal, body = self.manifest(path, cases, {b["seal"]: image, b2["seal"]: other_image})
            cmd = self.authorize(manifest, seal, session, image)
            t = b["requests"][0]
            tag = dict(c.identity(b, t), boot=52, generation=0)
            request = c.request_for(t, tag)
            setup = dict(event="admit", tag=tag, setup=c.observation(p,t), saved=c.saved_state(p,t),
                         preflight=t["preflight"], greeting="")
            raw = session / "private.jsonl"
            cb.records_to(raw, [setup])
            invoke = self.invoke

            invoke(cmd, 2)
            invoke(cmd + ["--live", "--port", "unused"], 2)
            invoke(cmd + ["--live"], 1)
            changed = deepcopy(body)
            changed["toolchains"]["synthetic"] = True
            manifest.write_text(c.encode(dict(changed, seal=c.digest(changed))), encoding="utf-8")
            invoke(cmd + ["--live", "--inspect"], 1)
            manifest.write_text(c.encode(dict(body, seal=seal)), encoding="utf-8")
            wrong_image = image + b"changed"
            auth = c.read(session / "authorization.json")
            (session / "firmware.bin").write_bytes(wrong_image)
            (session / "authorization.json").write_text(
                c.encode(dict(auth, firmware_sha256=cb.sha256(wrong_image).hexdigest())), encoding="utf-8")
            invoke(cmd + ["--live", "--inspect"], 1)
            (session / "firmware.bin").write_bytes(image)
            (session / "authorization.json").write_text(c.encode(auth), encoding="utf-8")
            inspected = c.decode(invoke(cmd + ["--live", "--inspect"], 0))
            self.assertNotIn("commands", inspected)
            self.assertFalse((session / "request-1.json").exists())
            c.write(session / inspected["file"], inspected["authorization"])
            self.assertEqual(c.decode(invoke(cmd + ["--live"], 0)), request)
            invoke(cmd + ["--live"], 1)
            saved = setup["saved"]
            effect = b["requests"][1]
            tag = dict(c.identity(b, effect), boot=53, generation=0)
            next_setup = dict(event="admit", tag=tag, setup=setup["setup"],
                              saved=c.saved_state(p,effect), preflight=effect["preflight"],
                              greeting=f"campaign {b['seal']} {p['firmware']} 53 0")
            with raw.open("a", encoding="utf-8") as target:
                for row in (request, dict(event="result", tag=setup["tag"], elapsed_ms=7000,
                                          observation=setup["setup"], transcript=[]),
                            dict(event="restore", tag=setup["tag"], isolated=True, before=saved,
                                 after=saved, retired=True, owner_released=True), next_setup):
                    target.write(c.encode(row) + "\n")
            inspected = c.decode(invoke(cmd + ["--live", "--inspect"], 0))
            c.write(session / inspected["file"], inspected["authorization"])
            request = c.decode(invoke(cmd + ["--live"], 0))
            self.assertEqual(request["commands"], ["campaign", "86 53 2 CONFIRM"])
            # Simulate restarting the owner after a possible effect and
            # before its reply. A new boot cannot replace the lost result.
            with raw.open("a", encoding="utf-8") as target:
                for row in (request, dict(next_setup, tag=dict(tag, boot=54))):
                    target.write(c.encode(row) + "\n")
            invoke(cmd + ["--live"], 1)
            invoke(cmd + ["--live", "--finish"], 1)
            self.assertFalse(c.read(session / "case-65.json")["physical_credit"])
            self.assertEqual(c.read(session / "case-65.json")["status"], "compared")
            self.assertEqual(c.read(session / "case-66.json")["status"], "blocked")
            self.assertFalse(c.read(session / "campaign-review/campaign-summary.json")["complete"])
            new_cmd = self.authorize(manifest, seal, other, other_image)
            cb.records_to(other / "private.jsonl", [
                dict(setup, tag=dict(c.identity(b2, b2["requests"][0]), boot=54, generation=0))])
            self.assertTrue((other.parent / ".fixture-claims" / (auth["fixture_ref"] + ".json")).is_file())
            invoke(new_cmd + ["--live", "--inspect"], 1)
            self.assertFalse((other / "request-1.json").exists())

    def test_external_case_dependency(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            cases = cb.recipe_plan()
            prior, b = self.fixture(path, "prior", cases, "direct-9254-12")
            dependent, next_bundle = self.fixture(path, "dependent", cases, "rates-9254-setcfg")
            p = b["profile"]
            equipment = b"\xe9equipment test"
            image = b"\xe9campaign %s %lu" + next_bundle["seal"].encode()
            manifest, seal, _ = self.manifest(path, cases, {b["seal"]: equipment, next_bundle["seal"]: image})
            cmd = self.authorize(manifest, seal, prior, equipment) + ["--live"]
            next_cmd = self.authorize(manifest, seal, dependent, image, {"78": prior.name}) + ["--live"]
            raw = prior / "private.jsonl"
            rows = []
            auth = c.read(prior / "authorization.json")
            active = [t for t in b["requests"] if not t.get("blocked")]
            for t in active:
                self.assertEqual(t["send"], [])
                number = t["request"]
                tag = dict(c.identity(b, t), boot=10000 + number, generation=0)
                saved = c.saved_state(p, t)
                admit = dict(event="admit", tag=tag, setup=c.observation(p, b["requests"][0]),
                             preflight=t["preflight"], greeting="", saved=saved)
                if c.needs_fresh_boot(t):
                    admit.update(previous_boot=tag["boot"] - 1, reset_us=1200)
                rows.append(admit)
                request = c.request_for(t, tag)
                c.write(prior / f"permit-{number}.json", cb.permit_for(auth, b, request))
                if number == 1:
                    cb.records_to(raw, rows)
                    self.assertEqual(c.decode(self.invoke(cmd, 0)), request)
                else:
                    # The prior session is a replay input. Its evidence and
                    # every ledger entry are checked when the profile closes.
                    c.write(prior / f"request-{number}.json", request)
                rows.extend([request, dict(event="result", tag=tag, elapsed_ms=7000,
                                          transcript=[], observation=c.observation(p, t)),
                             dict(event="restore", tag=tag, isolated=True, before=saved, after=saved,
                                  retired=True, owner_released=True)])
            raw.write_text("".join(c.encode(row) + "\n" for row in rows), encoding="utf-8")
            self.invoke(cmd + ["--finish"], 0)
            self.assertEqual(c.read(prior / "case-78.json")["status"], "compared")
            self.assertFalse(c.read(prior / "case-78.json")["physical_credit"])
            new_trial = next_bundle["requests"][0]
            new_profile = next_bundle["profile"]
            cb.records_to(dependent / "private.jsonl", [dict(
                event="admit", tag=dict(c.identity(next_bundle, new_trial), boot=47, generation=0),
                setup=c.observation(new_profile, new_trial), preflight=new_trial["preflight"],
                greeting="", saved=c.saved_state(new_profile, new_trial))])
            self.invoke(next_cmd + ["--inspect"], 1)
            review = c.read(prior / "review.json")
            c.write(prior / "case-78-review.json", dict(review, reviewer="independent test reviewer"))
            self.assertIn("permit-1.json", self.invoke(next_cmd + ["--inspect"], 0))
            self.assertFalse((dependent / "request-1.json").exists())


if __name__ == "__main__":
    unittest.main()
