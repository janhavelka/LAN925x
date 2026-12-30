#!/usr/bin/env python3
"""Offline regression checks for documentation and the package boundary."""

import csv
import io
import json
from pathlib import Path
from shutil import copyfile
import sys
import tarfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from check_package import verify
import check_inventory
import check_promptset
import check_repository
import check_standalone
from check_repository import check_docs, check_manifests, check_reference_index
from fetch_references import read_sources
from generate_version import render


class InventoryTests(unittest.TestCase):
    def setUp(self):
        self.document = check_inventory.read_json(check_inventory.INVENTORY)

    def test_inventory_and_rejection_cases(self):
        arguments = check_inventory.inputs()
        check_inventory.check_inventory(self.document, *arguments)
        check_inventory.mutation_checks(self.document, arguments)

    def test_standalone_symbols(self):
        baseline = "_ZN7lan925x10Controller11readFreeRunEx T 0\nabort U\n.data d 0\n"
        self.assertEqual(check_standalone.check_symbols(baseline), ["abort"])
        for symbol in ("malloc U", "_Znwy U", "bus b 0", "read_gpio T 0",
                       "_ZN7lan925x3busE u 0 8", "bus V 0 8",
                       "_ZN7lan925x8examples11Lan925xCli4feedEc T 0",
                       "_ZN7fixture9ChipModel4readEv t 0"):
            with self.subTest(symbol=symbol), self.assertRaises(ValueError):
                check_standalone.check_symbols(baseline + symbol)
        with self.assertRaisesRegex(ValueError, "host timer"):
            check_standalone.check_symbols(baseline.replace(" T ", " R "))

    def test_standalone_package_inputs(self):
        with TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            library = root / "extraction"
            files = ("src/Controller.cpp", "include/LAN925x/Controller.h", "examples/consumer/src/main.cpp")
            for name in files:
                path = library / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            deps = "".join(f"    ../extraction/{name}\n" for name in files)
            with patch.object(check_standalone, "ROOT", root / "checkout"), \
                    patch.object(check_standalone.subprocess, "check_output") as ninja:
                ninja.return_value = deps
                check_standalone.check_isolation(root / "build", library)
                for name in files:
                    ninja.return_value = deps.replace("extraction/" + name, "other/" + name)
                    with self.subTest(name=name), self.assertRaisesRegex(ValueError, "missing extracted"):
                        check_standalone.check_isolation(root / "build", library)
                ninja.return_value = deps + "    ../checkout/include/LAN925x/Version.h\n"
                with self.assertRaisesRegex(ValueError, "checkout dependency"):
                    check_standalone.check_isolation(root / "build", library)

    def test_standalone_evidence(self):
        tests = {name for row in self.document["rows"] for name in row["test_names"]}
        tests.update(("portable_independent", "portable_refusal", "portable_release", "console_wire",
                      "console_transcript", "fixture_runner", "probe_compatibility", "compatibility_startup"))
        output = io.StringIO()
        counts = check_standalone.reconcile(self.document, tests, output)
        output.seek(0)
        statuses = {(row["part"], row["space"], row["address"]): row["status"]
                    for row in csv.DictReader(output)}
        for part in check_inventory.PARTS:
            self.assertGreater(counts[part]["open"], 0)
            self.assertEqual(counts[part].total(), sum(check_inventory.MAP_COUNTS[part].values()))
            self.assertEqual(statuses[part, "core", "0x030E"],
                             "excluded" if part == "LAN9252" else "observation")
            self.assertEqual(statuses[part, "core", "0x0139"],
                             "excluded" if part == "LAN9252" else "operation")
            self.assertEqual(statuses[part, "core", "0x0144"], "open")
        complete_output = io.StringIO()
        complete = check_standalone.reconcile(self.document, tests, complete_output, all_features=True)
        complete_output.seek(0)
        for row in csv.DictReader(complete_output):
            self.assertEqual(bool(row["bench_cases"]), row["status"] != "excluded")
            if row["address"] == "PDI:0x05":
                self.assertEqual(row["bench_cases"], "82")
            if row["address"] == "0x0152":
                self.assertEqual(row["bench_cases"], "67 72 81 83")
        for part in check_inventory.PARTS:
            self.assertEqual(complete[part]["open"], 0)
            self.assertGreater(complete[part]["board"], 0)
            self.assertGreater(complete[part]["peer"], 0)
        with self.assertRaisesRegex(ValueError, "beckhoff-spi"):
            check_standalone.reconcile(self.document, tests - {"beckhoff-spi"}, io.StringIO(),
                                       all_features=True)
        for name in ("diagnostic_view", "host_timers", "stack_access", "portable_release", "console_transcript"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                check_standalone.reconcile(self.document, tests - {name}, io.StringIO())

    def test_standalone_requires_a_completed_run(self):
        test = '<testcase name="host_timers" status="{}">{}</testcase>'
        for status, body in (("notrun", ""), ("run", "<failure/>"), ("run", "<skipped/>")):
            with self.subTest(status=status, body=body), self.assertRaises(ValueError):
                check_standalone.passed_tests(io.StringIO(test.format(status, body)))

    def test_part_specific_defaults_and_rights(self):
        registers = {(r["space"], r["address"]): r["variants"] for r in self.document["rows"]}
        for part, product, mode in (
                ("LAN9252", "0x0000_00ss_9252_rrrr", None),
                ("LAN9253", "0x0000_ssss_9253_rrrr", "0x95"),
                ("LAN9254", "0x0000_ssss_9254_rrrr", "0x97")):
            with self.subTest(part=part):
                # Product ID notes 40/44 and EEPROM emulation table 13-3.
                identity = registers["core", "0x0E00"][part]
                self.assertEqual(identity["reset_default"], product)
                self.assertEqual(identity["fields"][0][3], product)
                boot = registers["pin", "PDI:emulation-modes"]
                if mode:
                    self.assertIn("001=" + mode, boot[part]["reset_default"])
                else:
                    self.assertNotIn(part, boot)
                for address in ("0x0504", "0x0508"):
                    self.assertEqual(registers["core", address][part]["pdi_write"], "conditional")
                # The next-page message codes span three lines in each PDF.
                for address, code in (("0x0007", "00000000001b"), ("0x0008", "00000000000b")):
                    fields = registers["phy", address][part]["fields"]
                    self.assertEqual(next(f[3] for f in fields if f[0] == "10:0"), code)


class DocumentationTests(unittest.TestCase):
    def test_reference_rows_stay_with_their_editions(self):
        index = (ROOT / "docs/reference/README.md").read_text(encoding="utf-8")
        sources = read_sources()
        check_reference_index(index, sources)
        first, second = list(sources.values())[:2]
        for bad in (index.replace(first["url"], second["url"], 1),
                    index.replace(first["edition"], second["edition"], 1),
                    index.replace(first["use"], "Wrong source.", 1),
                    index.replace(" MiB", " bytes", 1), index + index):
            with self.assertRaises(ValueError):
                check_reference_index(bad, sources)

    def test_local_headings_and_external_revisions(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "docs").mkdir()
            (root / "examples").mkdir()
            (root / "examples/demo").mkdir()
            (root / "examples/README.md").touch()
            generated = root / "examples/demo/managed_components/dependency"
            generated.mkdir(parents=True)
            (generated / "README.md").write_text("[External](missing.md)", encoding="utf-8")
            (root / "docs/guide.md").write_text(
                "## SPI access\n```sh\n# Hidden\n```\n## SPI access\n[Second](#spi-access-1)\n",
                encoding="utf-8")
            source = "https://github.com/vendor/project/blob/"
            pdf = next(iter(read_sources().values()))
            page = root / "README.md"
            with patch.multiple(check_repository, ROOT=root, DOCS=root / "docs"):
                page.write_text("[Guide](docs/guide.md#spi-access)\n"
                                f"[PDF]({pdf['url']}#page={pdf['pages']})\n"
                                f"[Code]({source}{'a' * 40}/driver.c#L8)\n", encoding="utf-8")
                self.assertEqual(check_docs(), 2)
                nested = root / "examples/demo/README.md"
                nested.write_text("[Guide](../../docs/guide.md#missing)\n", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "invalid heading"):
                    check_docs()
                nested.unlink()
                for bad in ("docs/guide.md#hidden", "#missing", source + "main/driver.c",
                            pdf["url"] + "#page=0", f"{pdf['url']}#page={pdf['pages'] + 1}",
                            "https://ww1.microchip.com/downloads/unknown.pdf"):
                    page.write_text(f"[Bad]({bad})", encoding="utf-8")
                    with self.assertRaises(ValueError):
                        check_docs()


class PromptSetTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.plan = root / "prompts"
        self.reports = root / "reports"
        self.plan.mkdir()
        self.reports.mkdir(parents=True)

    def fixture(self, states, kinds=("software", "software", "software")):
        # Prompt 2 needs 1. Prompt 3 can proceed independently.
        index, prompts = [], []
        for n, (state, kind) in enumerate(zip(states, kinds), 1):
            name, title, output = f"{n}_test.md", f"Check {n}", f"out-{n}"
            prompts.append(dict(id=n, title=title, file=name, kind=kind, phase="Review",
                               depends_on=[1] if n == 2 else [], produces=[output],
                               consumes=["out-1"] if n == 2 else []))
            inputs = "[1](1_test.md)" if n == 2 else "None"
            body = (f"# {n} — {title}\nPrerequisites in [sequence](SEQUENCE.json) · {inputs}\n"
                    f"`{output}` [report](../reports/index.md) [ledger](PROGRESS.md)\n")
            if kind == "physical":
                body += "[bench rules](COMMON.md#physical-work)\n"
            (self.plan / name).write_text(body, encoding="utf-8")
            prefix = f"| [{n}]({name}) | {title} | "
            index.append(prefix + ("1" if n == 2 else "None") + " |")
        (self.plan / "SEQUENCE.json").write_text(
            json.dumps(dict(version=2, runner_ci="deferred", prompts=prompts)), encoding="utf-8")
        (self.plan / "README.md").write_text("\n".join(index), encoding="utf-8")
        self.progress(prompts, states)

    def progress(self, prompts, states, reports=None):
        ledger, reports = [], list(reports or [])
        for prompt, state in zip(prompts, states, strict=True):
            n, title, output = prompt["id"], prompt["title"], prompt["produces"][0]
            prefix = f"| [{n}]({prompt['file']}) | {title} | "
            link = ""
            if state != "NOT_STARTED":
                report, sha = f"prompt_{n}.md", "a" * 40
                link = f" [report](../reports/{report})"
                reports.append(f"| {n} | [{title}]({report}) | `{output}` | {sha} | {state} |")
                (self.reports / report).write_text(
                    f"# Prompt {n} — {title}\nStatus: {state}\nRevision: {sha}\n"
                    f"Output: {output}\nChecks: PASS\n\n## Evidence\nReviewed.\n",
                    encoding="utf-8")
            ledger.append(f"{prefix}{state}{link} |")
        (self.plan / "PROGRESS.md").write_text("\n".join(ledger), encoding="utf-8")
        (self.reports / "index.md").write_text("\n".join(reports), encoding="utf-8")

    def campaign(self, states):
        # Retain the completed reports. Generate campaign evidence only here.
        for path in check_promptset.PLAN.glob("[0-9]*.md"):
            copyfile(path, self.plan / path.name)
        for name in ("SEQUENCE.json", "README.md"):
            copyfile(check_promptset.PLAN / name, self.plan / name)
        data = json.loads((self.plan / "SEQUENCE.json").read_text(encoding="utf-8"))
        prior = []
        for n in check_promptset.BASELINE:
            name = f"prompt_{n}.md"
            copyfile(check_promptset.REPORTS / name, self.reports / name)
            row, _ = check_promptset.report_row(self.reports, n, "COMPLETE")
            prior.append(row)
        records = data["prompts"] + data["hil_cases"]
        self.progress(records, [states.get(p["id"], "COMPLETE" if p["kind"] == "software"
                                           else "NOT_STARTED") for p in records], prior)
        return data

    def test_completed_work_only_supplies_evidence(self):
        self.campaign({87: "PARTIAL"} | dict.fromkeys(range(88, 94), "NOT_STARTED"))
        self.assertEqual(check_promptset.check(self.plan, self.reports), ("87_campaign-options.md", 0, 8))
        for n in (1, 39, 64, 86):
            self.assertIsNone(check_promptset.check(self.plan, self.reports, n)[0])
        obsolete = self.plan / "86_campaign-baseline.md"
        obsolete.touch()
        with self.assertRaisesRegex(ValueError, "Prompt file mismatch"):
            check_promptset.check(self.plan, self.reports)
        obsolete.unlink()
        report = self.reports / "prompt_86.md"
        original = report.read_text(encoding="utf-8")
        for old, new, error in (("Checks: PASS", "Checks: FAIL", "passing checks"),
                                ("| 65 |", "| 64 | 65 |", "Missing offline coverage"),
                                ("Output: campaign-baseline", "Output: wrong", "Report index mismatch")):
            with self.subTest(old=old), self.assertRaisesRegex(ValueError, error):
                report.write_text(original.replace(old, new), encoding="utf-8")
                check_promptset.check(self.plan, self.reports)
        report.unlink()
        with self.assertRaises(FileNotFoundError):
            check_promptset.check(self.plan, self.reports)

    def test_implementation_precedes_every_case(self):
        states = dict.fromkeys(range(89, 94), "NOT_STARTED")
        data = self.campaign(states)
        plan = check_promptset.check(self.plan, self.reports, campaign=True)
        self.assertEqual(plan["unfinished_software"], list(range(89, 94)))
        self.assertEqual(plan["campaign"], "94_hil-campaign.md")
        for case in plan["cases"]:
            self.assertTrue(case["file"].startswith(f"94_case-{case['id']}-"))
        for prompt in data["prompts"][2:-1]:
            n = prompt["id"]
            for target in (None, 65, 85, 93, 94):
                self.assertEqual(check_promptset.check(self.plan, self.reports, target)[0], prompt["file"])
            states[n] = "COMPLETE"
            self.campaign(states)
        self.assertIsNone(check_promptset.check(self.plan, self.reports, 93)[0])

    def test_only_the_campaign_is_runnable_after_rehearsal(self):
        self.campaign({93: "BLOCKED"})
        self.assertIsNone(check_promptset.check(self.plan, self.reports, 94)[0])
        self.campaign({93: "PARTIAL", 94: "PARTIAL"})
        with self.assertRaisesRegex(ValueError, "Finish software"):
            check_promptset.check(self.plan, self.reports)
        self.campaign({94: "PARTIAL", 65: "BLOCKED"})
        for target in (None, 65, 85, 94):
            self.assertEqual(check_promptset.check(self.plan, self.reports, target),
                             ("94_hil-campaign.md", 7, 8))

    def test_require_the_individual_case_evidence(self):
        self.campaign({65: "COMPLETE"})
        with self.assertRaisesRegex(ValueError, "needs a campaign record"):
            check_promptset.check(self.plan, self.reports)
        states = dict.fromkeys(range(65, 85), "COMPLETE")
        states[94] = "COMPLETE"
        self.campaign(states)
        with self.assertRaisesRegex(ValueError, "Incomplete HIL"):
            check_promptset.check(self.plan, self.reports)
        states[85] = "COMPLETE"
        self.campaign(states)
        self.assertEqual(check_promptset.check(self.plan, self.reports), (None, 8, 8))

    def test_suspend_measurements_during_a_software_repair(self):
        states = {93: "PARTIAL", 94: "BLOCKED", 65: "BLOCKED"}
        self.campaign(states)
        self.assertEqual(check_promptset.check(self.plan, self.reports, 65)[0],
                         "93_integrated-rehearsal.md")
        states[65] = "COMPLETE"
        self.campaign(states)
        with self.assertRaisesRegex(ValueError, "Finish software"):
            check_promptset.check(self.plan, self.reports)

    def test_protect_case_coverage_and_dispatch_order(self):
        data = self.campaign({})
        sequence = self.plan / "SEQUENCE.json"
        for row, key, value, error in (
                (data, "hil_cases", [], "Expected HIL cases"),
                (data["hil_cases"][0], "prepare", 87, "Wrong preparation"),
                (data["hil_cases"][0], "file", "65_fixture-admission.md", "Invalid prompt 65"),
                (data["prompts"][4], "depends_on", [88], "requires all preparation"),
                (data["prompts"][-2], "kind", "physical", "Only the final campaign"),
                (data["prompts"][-1], "depends_on", [64], "requires all preparation")):
            original = row[key]
            row[key] = value
            sequence.write_text(json.dumps(data), encoding="utf-8")
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, error):
                check_promptset.check(self.plan, self.reports)
            row[key] = original

    def test_skip_blocked_and_resume_partial(self):
        self.fixture(["BLOCKED", "NOT_STARTED", "PARTIAL"])
        self.assertEqual(check_promptset.check(self.plan, self.reports), ("3_test.md", 0, 3))
        self.fixture(["COMPLETE", "NOT_STARTED", "PARTIAL"])
        self.assertEqual(check_promptset.check(self.plan, self.reports), ("2_test.md", 1, 3))
        self.fixture(["COMPLETE"] * 3)
        self.assertEqual(check_promptset.check(self.plan, self.reports), (None, 3, 3))

    def test_select_only_the_requested_path(self):
        self.fixture(["NOT_STARTED"] * 3)
        self.assertEqual(check_promptset.check(self.plan, self.reports, 2)[0], "1_test.md")
        self.assertEqual(check_promptset.check(self.plan, self.reports, 3)[0], "3_test.md")
        with self.assertRaisesRegex(ValueError, "Unknown target"):
            check_promptset.check(self.plan, self.reports, 4)
        self.fixture(["BLOCKED", "NOT_STARTED", "PARTIAL"])
        self.assertIsNone(check_promptset.check(self.plan, self.reports, 2)[0])

    def test_dependencies_and_evidence(self):
        self.fixture(["BLOCKED", "COMPLETE", "NOT_STARTED"])
        with self.assertRaisesRegex(ValueError, "Missing prerequisite"):
            check_promptset.check(self.plan, self.reports)
        self.fixture(["COMPLETE"] * 3)
        for file, old, new, error in (
                (self.plan / "SEQUENCE.json", '"depends_on": [1]', '"depends_on": [3]', "forward"),
                (self.plan / "2_test.md", "[1](1_test.md)", "None", "Prerequisite links"),
                (self.plan / "2_test.md", "../reports/", "../other/", "checkpoint links"),
                (self.plan / "PROGRESS.md", "../reports/", "../other/", "progress row"),
                (self.reports / "prompt_1.md", "Status:", "Status: BLOCKED\nStatus:", "exactly one"),
                (self.reports / "prompt_1.md", "PASS", "NOT RUN", "passing checks")):
            with self.subTest(file=file, error=error):
                original = file.read_text(encoding="utf-8")
                file.write_text(original.replace(old, new), encoding="utf-8")
                with self.assertRaisesRegex(ValueError, error):
                    check_promptset.check(self.plan, self.reports)
                file.write_text(original, encoding="utf-8")

    def test_software_never_requires_physical_evidence(self):
        self.fixture(["NOT_STARTED"] * 3, ("physical", "software", "software"))
        with self.assertRaisesRegex(ValueError, "requires a physical prompt"):
            check_promptset.check(self.plan, self.reports)

    def test_ci_deferral_covers_software_and_physical_prompts(self):
        self.fixture(["COMPLETE", "COMPLETE", "PARTIAL"], ("software", "software", "physical"))
        self.assertEqual(check_promptset.check(self.plan, self.reports, 3), ("3_test.md", 2, 3))
        sequence = self.plan / "SEQUENCE.json"
        data = json.loads(sequence.read_text(encoding="utf-8"))
        for index in (0, 2):
            data["prompts"][index]["runner_ci"] = "required"
            sequence.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "cannot override runner_ci"):
                check_promptset.check(self.plan, self.reports)
            del data["prompts"][index]["runner_ci"]
        del data["runner_ci"]
        sequence.write_text(json.dumps(data), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "runner_ci"):
            check_promptset.check(self.plan, self.reports)


class PackageTests(unittest.TestCase):
    def setUp(self):
        self.pio = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
        self.idf = (ROOT / "idf_component.yml").read_text(encoding="utf-8")

    def test_idf_requires_explicit_exclusion_and_inclusion(self):
        check_manifests(self.pio, self.idf)
        exclusion = '  exclude: ["**/*"]\n'
        for malformed in (self.idf.replace(exclusion, ""),
                          self.idf.replace(exclusion, exclusion * 2),
                          self.idf.replace("  include:", "  other:"),
                          self.idf.replace("**/*", "docs/*")):
            with self.assertRaises(ValueError):
                check_manifests(self.pio, malformed)

    def test_same_unreviewed_path_in_both_lists(self):
        self.pio["export"]["include"].append("tests/local.cpp")
        with self.assertRaises(ValueError):
            check_manifests(self.pio, self.idf + '    - "tests/local.cpp"\n')

    def test_public_header_and_version(self):
        self.pio["headers"] = ["LAN925x.h"]
        with self.assertRaises(ValueError):
            check_manifests(self.pio, self.idf)
        generated = render("10.2.3-rc.4+local")
        self.assertIn(b'VERSION[] = "10.2.3-rc.4+local"', generated)
        self.assertIn(b'VERSION_MAJOR = 10', generated)
        for invalid in ("01.2.3", "1.2.3-01", "1.2.3-", "1.2.4294967296", None):
            with self.assertRaises(ValueError):
                render(invalid)

    def test_check_archive_uses_original_inventory_and_bytes(self):
        original = ("src/file.cpp", b"reviewed")
        expected = dict([original])
        with TemporaryDirectory() as temp:
            archive = Path(temp) / "library.tar.gz"
            for entries in ([], [original, original], [(original[0], b"changed")],
                            [original, ("../outside", b"")], [original, ("notes.md", b"")]):
                with tarfile.open(archive, "w:gz") as package:
                    for name, data in entries:
                        info = tarfile.TarInfo(name)
                        info.size = len(data)
                        package.addfile(info, io.BytesIO(data))
                with self.assertRaises(ValueError):
                    verify(archive, expected, component=False)


if __name__ == "__main__":
    unittest.main()
