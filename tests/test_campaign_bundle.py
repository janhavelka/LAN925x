"""Rehearse the public campaign interface without creating a transport."""
from contextlib import redirect_stdout, redirect_stderr
from copy import deepcopy
from io import StringIO
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
import campaign_bundle as cb
from lan925x_hil import main


def stub_image(data):
    header = bytearray(208)
    header[0] = 0xe9
    header[32:36] = bytes.fromhex("3254cdab")
    header[176:208] = cb.sha256(b"\x7fELFtest").digest()
    return bytes(header) + data


INERT = b"Offline. No host probe."


class SourceTests(unittest.TestCase):
    def test_freeze_covers_the_queue_and_all_case_instructions(self):
        plan = c.read(c.ROOT / "docs/prompts/SEQUENCE.json")
        inputs = cb.source_inputs()
        for item in plan["prompts"] + plan["hil_cases"]:
            self.assertIn("docs/prompts/" + item["file"], inputs)
        for number in range(88, 93):
            self.assertIn(f"docs/reports/prompt_{number}.md", inputs)


class BundleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(work.cleanup)
        path = Path(work.name) / "rehearsal"
        cls.full = path
        with redirect_stdout(StringIO()):
            if main(["--campaign", "rehearse", "--workspace", str(path)]):
                raise ValueError("full rehearsal failed")

        # File-format stubs only. The independent clean-copy run uses the
        # actual pinned SDK binaries and link maps.
        tools = dict.fromkeys(("compiler", "linker", "python", "cmake", "ninja", "platformio",
                               "sdk_python"), "test only")
        tools.update(source_revision="0"*40, esp_idf="051e4c4eb20346e043cdd47bc388fde75ff8af63")
        provenance = {}
        for field in ("sdk_config_sha256", "sdk_dependencies_sha256", "component_sha256"):
            source = path / field
            source.write_bytes(field.encode())
            provenance[field] = str(source)
            tools[field] = cb.sha256(field.encode()).hexdigest()
        images = {}
        for name in [*cb.BASELINES, *c.VARIANTS, *cb.CONTROLS]:
            if name in cb.CONTROLS:
                data, flags = {"default": (INERT, []),
                               "driver-absent": (INERT, ["LAN925X_NO_DRIVER=ON"]),
                               "diagnostic": (b"CONFIRM selftest", ["LAN925X_EXERCISER=ON"])}[name]
            else:
                b = c.read(path / name / "frozen.json")
                flags = (path / name / "build-flags.txt").read_text().splitlines()
                data = (b"campaign %s %lu" + b["seal"].encode() if b["profile"]["adapter"].startswith("s3-")
                        else INERT)
            binary, elf = stub_image(data), b"\x7fELFtest"
            (path / (name + ".bin")).write_bytes(binary)
            (path / (name + ".elf")).write_bytes(elf)
            images[name] = dict(path=name, flags=flags, sha256=cb.sha256(binary).hexdigest(),
                                elf_sha256=cb.sha256(elf).hexdigest())
        catalogue = path / "test-catalogue.json"
        c.write(catalogue, dict(images=images, toolchains=tools, fixtures=[], provenance=provenance))
        with redirect_stdout(StringIO()):
            if main(["--campaign", "freeze", "--workspace", str(path), "--artifacts", str(catalogue)]):
                raise ValueError("test freeze failed")
        cls.frozen = c.read(path / "campaign-bundle.json")

    def test_verify_rederives_private_inputs_and_refuses_synthetic_attendance(self):
        body = {key: value for key, value in deepcopy(self.frozen).items() if key != "seal"}
        cases = cb.recipe_plan()
        catalogue = self.full / "test-catalogue.json"
        # Exercise the actual CLI and complete input reconstruction before
        # isolating the synthetic gate with a file-format stub.
        verify = ["--campaign", "verify", "--workspace", str(self.full), "--artifacts", str(catalogue),
                  "--bundle-digest", self.frozen["seal"]]
        self.assertEqual(self.invoke(verify, 0).strip(), self.frozen["seal"])
        self.invoke(verify + ["--live"], 2)
        self.invoke(verify + ["--port", "unused"], 2)
        self.invoke(verify + ["--synthetic"], 2)
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            for name in cb.REPORTS:
                shutil.copyfile(self.full / name, path / name)
            body["synthetic"] = True
            body["fixtures"]["1" * 64] = body["images"]["default"]
            body["fixture_receipts"]["1" * 64] = "2" * 64
            seal = c.digest(body)
            manifest = path / "campaign-bundle.json"
            c.write(manifest, dict(body, seal=seal))
            self.assertTrue(cb.verify_manifest(manifest, seal, cases)["synthetic"])
            with self.assertRaisesRegex(ValueError, "synthetic bundle cannot authorize"):
                cb.session_paths(path / "sessions" / "test", manifest, seal)
            args = ["--campaign", "verify", "--workspace", str(path),
                    "--artifacts", str(catalogue), "--bundle-digest", seal]
            with patch.object(cb, "bundle_inputs", return_value=deepcopy(body)) as inputs:
                self.assertEqual(self.invoke(args, 0).strip(), seal)
                inputs.assert_called_once_with(path, catalogue, synthetic=True)
                body["recipes"]["compat-9254-40"]["evidence_sha256"] = "0" * 64
                inputs.return_value = body
                self.invoke(args, 1)

    def test_catalogue_requires_provenance_and_explicit_fixture_scope(self):
        catalog = c.read(self.full / "test-catalogue.json")
        catalog["images"] = {name: dict(catalog["images"][name], path=str(self.full / name))
                             for name in cb.CONTROLS}
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / "catalogue.json"

            def inputs(**options):
                path.write_text(c.encode(catalog), encoding="utf-8")
                return cb.firmware_inputs(path, {}, [], **options)

            provenance = catalog.pop("provenance")
            with self.assertRaisesRegex(ValueError, "firmware catalogue"):
                inputs()
            catalog["provenance"] = dict(provenance, component_sha256=provenance["sdk_config_sha256"])
            with self.assertRaisesRegex(ValueError, "changed firmware provenance"):
                inputs()
            catalog["provenance"] = provenance
            with self.assertRaisesRegex(ValueError, "requires a verified fixture"):
                inputs(synthetic=True)
            catalog["fixtures"] = [{}]
            with self.assertRaisesRegex(ValueError, "firmware catalogue"):
                inputs()
            catalog["fixture_scope"] = "synthetic"
            with self.assertRaisesRegex(ValueError, "fixture scope"):
                inputs()
            catalog["fixture_scope"] = "attended"
            with self.assertRaisesRegex(ValueError, "fixture scope"):
                inputs(synthetic=True)

    def test_operator_cli_checks_frozen_receipt_before_admission(self):
        import campaign_fixture as fixture
        import campaign_operator as op
        import test_campaign_operator as scripted

        with tempfile.TemporaryDirectory() as work:
            path = Path(work).resolve()
            (path / "sessions").mkdir()
            session = path / "sessions" / "test"
            scenario = scripted.OperatorTests()
            scenario.cases = cb.recipe_plan()
            flow, clock = scenario.initial(session, observe_only=True)
            body = deepcopy(self.frozen)
            del body["seal"]
            for name in cb.REPORTS:
                shutil.copyfile(self.full / name, path / name)
            control = body["images"]["driver-absent"]
            key = flow.bundle["seal"]
            compiled = dict(image=control, sdk=dict(dependencies="a" * 64))
            body["fixtures"][key] = control
            body["fixture_receipts"][key] = c.digest(compiled)
            seal = c.digest(body)
            manifest = path / "campaign-bundle.json"
            c.write(manifest, dict(body, seal=seal))
            for suffix in (".bin", ".elf"):
                shutil.copyfile(self.full / ("driver-absent" + suffix), session / ("firmware" + suffix))
            flow.auth.update(bundle=seal, firmware_sha256=control["sha256"])
            (session / "authorization.json").write_text(c.encode(flow.auth), encoding="utf-8")

            def bind_receipt():
                binding = dict(format=1, profile_seal=key, control=str(path), compile=c.digest(compiled))
                (session / "fixture-build.json").write_text(c.encode(binding), encoding="utf-8")

            args = ["--campaign", "operator", "--workspace", str(session), "--bundle", str(manifest),
                    "--bundle-digest", seal, "--step"]
            workflow = op.Workflow

            def timed(*inputs):
                return workflow(*inputs, clock=clock, sleep=clock.sleep)

            # Stub only the SDK artifact check and operator peripherals. Keep
            # the real manifest, receipt, authorization and session gates.
            with (patch.object(fixture, "verified_compile", return_value=compiled),
                  patch.object(fixture, "check_catalogue_sdk"),
                  patch.object(op, "Workflow", side_effect=timed),
                  patch.object(op, "Terminal", return_value=scripted.Decision(clock)),
                  patch.object(op, "serial_trial", side_effect=AssertionError("unexpected console"))):
                compiled["sdk"]["dependencies"] = "b" * 64
                bind_receipt()
                self.invoke(args + ["admit"], 1, "changed frozen fixture receipt")
                self.assertFalse((session / "operator-admission-1.json").exists())
                compiled["sdk"]["dependencies"] = "a" * 64
                bind_receipt()
                self.invoke(args + ["admit"], 0)
                self.invoke(args + ["run", "--live"], 0)
                with patch.object(flow, "run", side_effect=lambda step: self.invoke(args + [step], 0)):
                    scenario.collect(flow, "admission")
                self.invoke(args + ["review", "--reviewer", "independent"], 0)
                self.invoke(args + ["finish"], 0)
                self.assertEqual(c.decode(self.invoke(args + ["status"], 0))["state"], "closed")
                summary = c.read(session / "campaign-review/campaign-summary.json")
                self.assertFalse(summary["complete"])
                self.assertFalse(summary["physical_credit"])

    def invoke(self, args, status, message=None):
        out, err = StringIO(), StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            if status == 2:
                with self.assertRaises(SystemExit) as error:
                    main(args)
                self.assertEqual(error.exception.code, 2)
            else:
                self.assertEqual(main(args), status, err.getvalue())
        if message:
            self.assertIn(message, err.getvalue())
        return out.getvalue()

    def fixture(self, path, name, cases, variant=None):
        import campaign_fixture as fixture
        from test_campaign_fixture import declaration

        session = path / "sessions" / name
        session.parent.mkdir(exist_ok=True)
        data = declaration(session, variant or "compat-9254-40")
        data["board"]["firmware"] = 86
        (session / fixture.DECLARATION).write_text(c.encode(data), encoding="utf-8")
        fixture.prepare(session)
        return session, cb.prepared(session, cases)

    def approved_setup(self, bundle):
        setup = c.observation(bundle["profile"], bundle["requests"][0])
        self.assertFalse(setup["safety"]["permission"])
        setup["safety"]["permission"] = True
        return setup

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
        import campaign_fixture as fixture

        body = deepcopy(self.frozen)
        del body["seal"]
        for name in cb.REPORTS:
            shutil.copyfile(self.full / name, path / name)
        for session in (path / "sessions").iterdir():
            bundle = cb.prepared(session, cases)
            key = bundle["seal"]
            flags = (session / "build-flags.txt").read_text().splitlines()
            body["fixtures"][key] = dict(sha256=cb.sha256(fixtures[key]).hexdigest(), flags=flags,
                                         elf_sha256=cb.sha256(b"\x7fELFtest").hexdigest())
            compiled = dict(image=body["fixtures"][key])
            body["fixture_receipts"][key] = c.digest(compiled)
            control = None if bundle["profile"]["adapter"].startswith("s3-") else str(session)
            c.write(session / "fixture-build.json", dict(format=1, profile_seal=key, control=control,
                                                         compile=c.digest(compiled)))
            c.write(session / "compile-receipt.json", compiled)
            (session / "firmware.elf").write_bytes(b"\x7fELFtest")
        # Substitute the SDK build only. Exercise declaration, receipt, image
        # and ELF verification on every manual issuance and prerequisite.
        def compile_stub(directory, *args):
            return c.read(directory / "compile-receipt.json")

        for stub in (patch.object(fixture, "verified_compile", side_effect=compile_stub),
                     patch.object(fixture, "check_catalogue_sdk")):
            stub.start()
            self.addCleanup(stub.stop)
        seal = c.digest(body)
        manifest = path / "campaign-bundle.json"
        c.write(manifest, dict(body, seal=seal))
        return manifest, seal, body

    def test_rehearsal_and_redaction(self):
        with tempfile.TemporaryDirectory() as work:
            path = self.full
            args = ["--campaign", "rehearse", "--workspace", str(path)]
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
                if n == 74:
                    for row in report["profiles"]:
                        self.assertTrue(row["passed"] and row["measured_hz"])
                        self.assertEqual(row["consumer_qualification"], "none")
                        self.assertEqual(set(map(int, row["evidence_by_case"])), set(report["dependencies"]))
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

    def test_incomplete_or_stopped_evidence(self):
        cases = cb.recipe_plan()
        cb.verify_manifest(self.full / "campaign-bundle.json", self.frozen["seal"], cases)
        for key in ("images", "reports", "recipes", "toolchains", "provenance"):
            with self.subTest(key=key), tempfile.TemporaryDirectory() as work:
                body = dict(self.frozen, **{key: {}})
                del body["seal"]
                path = Path(work) / "manifest.json"
                seal = c.digest(body)
                c.write(path, dict(body, seal=seal))
                with self.assertRaises(ValueError):
                    cb.verify_manifest(path, seal, cases)
        report = c.read(self.full / "phy-9253/summary.json")
        self.assertTrue(cb.case_passed(report, 75, "simulated"))
        row = next(r for r in report["rows"] if r["optional"])
        row["status"] = "stopped"
        self.assertFalse(cb.case_passed(report, 75, "simulated"))
        self.assertFalse(cb.case_passed(report, 75, "compared"))
        self.assertFalse(cb.publish(None, [report], cases, "simulated")["complete"])

    def test_freeze_inputs(self):
        outputs = {key: c.read(self.full / key) for key in sorted(cb.REPORTS)}
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            for name in outputs:
                shutil.copyfile(self.full / name, path / name)
            for name in ("case-85.json", "campaign-summary.json", "trial-inventory.json", "rehearsal.json"):
                with self.subTest(name=name):
                    (path / name).write_bytes(b"{}")
                    with self.assertRaisesRegex(ValueError, "changed rehearsal report"):
                        cb.check_reports(path, outputs)
                    shutil.copyfile(self.full / name, path / name)
            # A different ELF can have a valid catalogue digest of its own.
            catalog = c.read(self.full / "test-catalogue.json")
            catalog["images"] = {name: catalog["images"][name] for name in cb.CONTROLS}
            for name in cb.CONTROLS:
                for suffix in (".elf", ".bin"):
                    shutil.copyfile(self.full / (name + suffix), path / (name + suffix))
            (path / "default.elf").write_bytes(b"\x7fELFanother build")
            catalog["images"]["default"]["elf_sha256"] = cb.file_hash(path / "default.elf")
            c.write(path / "test.json", catalog)
            with self.assertRaisesRegex(ValueError, "ELF do not match"):
                cb.firmware_inputs(path / "test.json", {}, [])

    def test_new_fixture_freeze_requires_declaration(self):
        cases = cb.recipe_plan()
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            session = path / "sessions" / "old-session"
            session.mkdir(parents=True)
            p = c.optional_profile("direct-9254-12")
            p.update(source="serial", order="LAN9254-TEST", errata="test-A",
                     partner="test peer", run=session.name)
            for key in ("board", "assembly", "schematic", "build", "profile", "marking", "calibration", "recovery"):
                p[key] = "test-fixture-" + key
            p["option"].update(pin_map_ref="test-map", medium_ref="test-medium")
            c.write(session / "profile.json", p)
            c.campaign("prepare", session, cases=cases)
            bundle = cb.prepared(session, cases)
            catalog = c.read(self.full / "test-catalogue.json")
            catalog["images"] = {name: dict(catalog["images"][name], path=str(self.full / name))
                                 for name in cb.CONTROLS}
            control = catalog["images"]["driver-absent"]
            (session / "firmware.bin").write_bytes(stub_image(INERT))
            self.assertEqual(bundle["profile"]["source"], "serial")
            catalog["fixture_scope"] = "attended"
            catalog["fixtures"].append(dict(workspace=str(session), image=control))
            c.write(path / "test.json", catalog)
            with self.assertRaisesRegex(ValueError, "invalid fixture declaration"):
                cb.firmware_inputs(path / "test.json", {}, cases)
            # A hand-assembled manifest with a placeholder receipt must not
            # make the legacy worksheet eligible for manual file issuance.
            body = deepcopy(self.frozen)
            del body["seal"]
            for name in cb.REPORTS:
                shutil.copyfile(self.full / name, path / name)
            body["fixtures"][bundle["seal"]] = body["images"]["driver-absent"]
            body["fixture_receipts"][bundle["seal"]] = "a" * 64
            seal = c.digest(body)
            manifest = path / "campaign-bundle.json"
            c.write(manifest, dict(body, seal=seal))
            args = self.authorize(manifest, seal, session, stub_image(INERT))
            self.invoke(args + ["--live", "--inspect"], 1, "missing private fixture declaration")
            self.assertFalse((session / "request-1.json").exists())

    def test_attended_gate_and_restart(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            cases = cb.recipe_plan()
            session, b = self.fixture(path, "synthetic-gate", cases)
            other, b2 = self.fixture(path, "new-session", cases)
            p = b["profile"]
            image = stub_image(b"campaign %s %lu" + b["seal"].encode())
            other_image = stub_image(b"campaign %s %lu" + b2["seal"].encode())
            manifest, seal, body = self.manifest(path, cases, {b["seal"]: image, b2["seal"]: other_image})
            cmd = self.authorize(manifest, seal, session, image)
            t = b["requests"][0]
            tag = dict(c.identity(b, t), boot=52, generation=0)
            request = c.request_for(t, tag)
            setup = dict(event="admit", tag=tag, setup=self.approved_setup(b), saved=c.saved_state(p,t),
                         preflight=t["preflight"], greeting="")
            raw = session / "private.jsonl"
            cb.records_to(raw, [setup])
            invoke = self.invoke

            invoke(cmd, 2)
            invoke(cmd + ["--live", "--port", "unused"], 1)
            invoke(cmd + ["--live"], 1)
            changed = deepcopy(body)
            changed["toolchains"]["synthetic"] = True
            manifest.write_text(c.encode(dict(changed, seal=c.digest(changed))), encoding="utf-8")
            invoke(cmd + ["--live", "--inspect"], 1)
            manifest.write_text(c.encode(dict(body, seal=seal)), encoding="utf-8")
            for file in (session / "worksheet.jsonl", session / "build-flags.txt",
                         path / "case-85.json", path / "trial-inventory.json"):
                old = file.read_bytes()
                file.write_bytes(b"{}\n")
                invoke(cmd + ["--live", "--inspect"], 1)
                file.write_bytes(old)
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
            # A different valid rail reading cannot use the old permission.
            changed = deepcopy(setup)
            changed["setup"]["rail_mv"] += 1
            c.compare_capture(p, t, changed["setup"])
            raw.write_text(c.encode(changed) + "\n", encoding="utf-8")
            invoke(cmd + ["--live"], 1)
            self.assertFalse((session / "request-1.json").exists())
            raw.write_text(c.encode(setup) + "\n", encoding="utf-8")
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
            # The stopped profile keeps its claim, so finish still repairs the aggregate.
            closed = (session / "review.json").read_bytes()
            aggregate = session / "campaign-review/campaign-summary.json"
            published = aggregate.read_bytes()
            aggregate.write_bytes(published[:20])
            invoke(cmd + ["--live", "--finish"], 1)
            self.assertEqual(aggregate.read_bytes(), published)
            self.assertEqual((session / "review.json").read_bytes(), closed)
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
            equipment = stub_image(INERT)
            image = stub_image(b"campaign %s %lu" + next_bundle["seal"].encode())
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
                admit = dict(event="admit", tag=tag, setup=self.approved_setup(b),
                             preflight=t["preflight"], greeting="", saved=saved)
                if c.needs_fresh_boot(t):
                    admit.update(previous_boot=tag["boot"] - 1, reset_us=1200)
                rows.append(admit)
                request = c.request_for(t, tag)
                prefix = cb.sha256("".join(c.encode(r) + "\n" for r in rows).encode()).hexdigest()
                c.write(prior / f"permit-{number}.json", cb.permit_for(auth, b, request, prefix))
                if number == 1:
                    cb.records_to(raw, rows)
                    self.assertEqual(c.decode(self.invoke(cmd, 0)), request)
                else:
                    # The prior session is a replay input. Its evidence and
                    # every ledger entry are checked when the profile closes.
                    c.write(prior / f"request-{number}.json", request)
                rows.extend([request, dict(event="result", tag=tag, elapsed_ms=7000, transcript=[],
                                          observation=admit["setup"] if number == 1 else c.observation(p, t)),
                             dict(event="restore", tag=tag, isolated=True, before=saved, after=saved,
                                  retired=True, owner_released=True)])
            raw.write_text("".join(c.encode(row) + "\n" for row in rows), encoding="utf-8")
            self.invoke(cmd + ["--finish"], 0)
            self.assertEqual(c.read(prior / "case-78.json")["status"], "compared")
            self.assertFalse(c.read(prior / "campaign-summary.json")["complete"])
            self.assertFalse(c.read(prior / "case-78.json")["physical_credit"])
            new_trial = next_bundle["requests"][0]
            new_profile = next_bundle["profile"]
            cb.records_to(dependent / "private.jsonl", [dict(
                event="admit", tag=dict(c.identity(next_bundle, new_trial), boot=47, generation=0),
                setup=self.approved_setup(next_bundle), preflight=new_trial["preflight"],
                greeting="", saved=c.saved_state(new_profile, new_trial))])
            self.invoke(next_cmd + ["--inspect"], 1)
            review = c.read(prior / "review.json")
            c.write(prior / "case-78-review.json", dict(review, reviewer="independent test reviewer"))
            self.assertIn("permit-1.json", self.invoke(next_cmd + ["--inspect"], 0))
            self.assertFalse((dependent / "request-1.json").exists())


if __name__ == "__main__":
    unittest.main()
