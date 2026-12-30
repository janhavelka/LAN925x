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
            single = args[:-1] + [str(Path(work) / "single"), "--variant", "board-9252-fiber"]
            with redirect_stdout(StringIO()):
                self.assertEqual(main(single), 0)
            self.assertFalse(c.read(Path(work) / "single/campaign-summary.json")["complete"])

    def test_attended_gate_and_restart(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            session = path / "sessions" / "synthetic-gate"
            session.mkdir(parents=True)
            cases = cb.recipe_plan()
            p = dict(c.sample_profile(), source="serial", order="LAN9254-TEST", errata="test-A",
                     partner="simulated peer", run=session.name)
            for key in ("board", "assembly", "schematic", "build", "profile", "marking", "calibration", "recovery"):
                p[key] = "synthetic-gate-" + key
            c.write(session / "profile.json", p)
            c.campaign("prepare", session, cases=cases)
            b = c.freeze(p, cases)
            body = dict(format=1, sources=cb.source_inputs(), plan=c.digest(cases),
                        recipes={}, toolchains={}, images={})
            manifest = path / "campaign-bundle.json"
            seal = c.digest(body)
            c.write(manifest, dict(body, seal=seal))
            image = session / "firmware.bin"
            # Deliberately fake image exercises the gate with no compiled or
            # connected device. The result remains a file-only comparison.
            image.write_bytes(b"\xe9campaign %s %lu" + b["seal"].encode())
            auth = dict(c.read(session / "authorization-template.json"), operator="test only",
                        bundle=seal, firmware_sha256=cb.file_hash(image))
            c.write(session / "authorization.json", auth)
            t = b["requests"][0]
            tag = dict(c.identity(b, t), boot=52, generation=0)
            request = c.request_for(t, tag)
            setup = dict(event="admit", tag=tag, setup=c.observation(p,t), saved=c.saved_state(p,t),
                         preflight=t["preflight"], greeting="")
            raw = session / "private.jsonl"
            cb.records_to(raw, [setup])
            cmd = ["--campaign", "attend", "--workspace", str(session), "--bundle", str(manifest),
                   "--bundle-digest", seal]

            def invoke(args, status):
                out = StringIO()
                with redirect_stdout(out), redirect_stderr(StringIO()):
                    if status == 2:
                        with self.assertRaises(SystemExit) as error:
                            main(args)
                        self.assertEqual(error.exception.code, 2)
                    else:
                        self.assertEqual(main(args), status)
                return out.getvalue()

            invoke(cmd, 2)
            invoke(cmd + ["--live", "--port", "unused"], 2)
            invoke(cmd + ["--live"], 1)
            changed = deepcopy(body)
            changed["toolchains"]["synthetic"] = True
            manifest.write_text(c.encode(dict(changed, seal=c.digest(changed))), encoding="utf-8")
            invoke(cmd + ["--live", "--inspect"], 1)
            manifest.write_text(c.encode(dict(body, seal=seal)), encoding="utf-8")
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


if __name__ == "__main__":
    unittest.main()
