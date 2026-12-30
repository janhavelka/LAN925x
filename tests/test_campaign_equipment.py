"""Generate example exports and exercise the equipment CLI with synthetic sources."""

from contextlib import redirect_stderr, redirect_stdout
from copy import deepcopy
from io import StringIO
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
import campaign_bundle as cb
import campaign_equipment as eq
from campaign_fixture import workspace
from lan925x_hil import main
from test_campaign_fixture import declaration


PROFILES = {"admission": (None, 1), "peer": ("digital-9254", 2),
            "external-host": ("direct-9254-12", 2), "external-abort": ("direct-9254-12", 10)}


def example(directory, scenario, cases):
    variant, number = PROFILES[scenario]
    c.campaign("sample", directory, variant)
    c.campaign("prepare", directory, cases=cases)
    bundle = cb.prepared(directory, cases)
    trial = bundle["requests"][number-1]
    records = list(c.model_records(bundle))
    start = next(i for i, row in enumerate(records)
                 if row["event"] == "admit" and row["tag"]["request"] == number)
    admission = records[start]
    cb.records_to(directory / "private.jsonl", records[:start+1])
    with redirect_stdout(StringIO()):
        c.campaign("issue", directory, cases=cases, equipment=True)
    request = c.read(directory / f"request-{number}.json")
    with (directory / "private.jsonl").open("a", encoding="utf-8") as output:
        output.write(c.encode(request) + "\n")
    observed = deepcopy(records[start+2]["observation"])
    # Independent readings chosen within the declared limits.
    if scenario == "admission":
        observed.update(rail_mv=3291, reset_us=987)
    else:
        observed["current_peak_ua"] = 151234
    plan = eq.contract(bundle, number)
    folder = directory / f"equipment-{number}"
    folder.mkdir()
    common = dict(format=1, tag=request["tag"], fixture=c.digest(bundle["profile"]),
                  origin="fake-common-trigger-91", mode="simulated")
    armed, trigger = (i * eq.US for i in (1100, 1200))
    end = trigger + (200000 if scenario == "external-abort" else 300000) * eq.US
    instruments = {}
    for index, (role, spec) in enumerate(plan["roles"].items(), 1):
        offset = index * 4000
        # Exercise the inclusive uncertainty boundary between two sources.
        skew = 200 if role == "scope" else 0
        markers = dict(armed=armed-offset+skew, start=trigger-offset+skew, end=end-offset+skew)
        instrument = dict(instrument=f"private-source-{role}", calibration=f"private-cal-{role}", uncertainty_ps=100)
        instruments[role] = dict(instrument, offset_ps=offset, valid_ps=[0, end + 1000*eq.US])
        samples = []
        for seq, (field, unit) in enumerate(spec["fields"].items(), 1):
            base, _, member = field.partition(".")
            value = observed[base][member] if member else observed[base]
            samples.append(dict(seq=seq, at_ps=markers["start"]+seq, field=field, unit=unit, value=value))
        record = dict(common, **instrument, role=role, adapter=spec["adapter"], markers_ps=markers,
                      samples=samples, original_sha256=None)
        if role == "scope":
            raw = c.encode(samples).encode()
            (folder / "scope.raw").write_bytes(raw)
            record["original_sha256"] = cb.sha256(raw).hexdigest()
        if role == "supervisor":
            abort = trigger + observed["fault_us"] * eq.US if scenario == "external-abort" else None
            record["lifecycle"] = dict(setup_ps=1000*eq.US, abort_ps=abort, restored_ps=end+500*eq.US,
                                       stop_available=True, isolated=True, retired=True, owner_released=True,
                                       stimuli=[dict(action=plan["actions"][0], at_ps=trigger+eq.US)]
                                       if plan["actions"] else [], before=admission["saved"], after=admission["saved"])
        c.write(folder / (role + ".json"), record)
    c.write(folder / "setup.json", dict(common, calibration_set=bundle["profile"]["calibration"], instruments=instruments))
    if plan["actions"]:
        c.write(folder / "authority.json", dict(operator="private-operator", origin=common["origin"],
                                                actions=plan["actions"], approved_ps=armed,
                                                request=c.digest(request), admission=c.digest(admission)))
    return bundle, number, folder, request


class Equipment(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = cb.recipe_plan()

    def invoke(self, directory, number, command="equipment-import", status=0):
        stdout, stderr = StringIO(), StringIO()
        with redirect_stdout(stdout), redirect_stderr(stderr):
            actual = main(["--campaign", command, "--workspace", str(directory), "--request", str(number)])
        self.assertEqual(actual, status, stderr.getvalue())
        return stdout.getvalue(), stderr.getvalue()

    def replace(self, path, transform):
        row = c.read(path)
        transform(row)
        path.write_text(c.encode(row), encoding="utf-8")

    def compare(self, directory, bundle, candidates=()):
        raw = list(cb.checked_records(directory / "private.jsonl"))
        return c.evaluate(bundle, raw + list(candidates), cases=self.cases, capture_directory=directory)

    def test_examples_and_replay(self):
        for scenario in PROFILES:
            with self.subTest(scenario=scenario), tempfile.TemporaryDirectory() as work:
                directory = Path(work).resolve() / scenario
                bundle, number, folder, request = example(directory, scenario, self.cases)
                plan = c.decode(self.invoke(directory, number, "equipment-plan")[0])
                self.assertEqual(set(plan["roles"]), {p.stem for p in folder.glob("*.json")} - {"setup", "authority"})
                self.assertEqual(plan["target_commands"], bool(request["commands"]))
                self.assertEqual(request["commands"], [])
                if scenario != "admission":
                    self.assertIn("peer", plan["roles"])
                if scenario.startswith("external-"):
                    self.assertTrue(plan["roles"]["external-host"]["fields"])
                before = {p.name: p.read_bytes() for p in folder.iterdir()}
                self.assertEqual(self.invoke(directory, number)[0], "Equipment capture compared offline\n")
                self.assertEqual(before, {p.name: p.read_bytes() for p in folder.iterdir()})
                candidate = c.read(directory / f"equipment-records-{number}.json")
                report = self.compare(directory, bundle, candidate)
                self.assertEqual(report["rows"][number-1]["status"], "simulated")
                self.assertFalse(report["physical_credit"])
                exported = c.encode(report)
                for private in ("private-source", "private-cal-", "fake-common-trigger", "private-operator",
                                "markers_ps", "equipment-"):
                    self.assertNotIn(private, exported)

    def test_wrong_inputs_stop_the_trial(self):
        mutations = (
            ("missing", "scope.json", None),
            ("unit", "scope.json", lambda d: d["samples"][0].update(unit="seconds")),
            ("calibration", "scope.json", lambda d: d.update(calibration="wrong-cal")),
            ("fixture", "scope.json", lambda d: d.update(fixture="wrong-fixture")),
            ("origin", "scope.json", lambda d: d.update(origin="wrong-trigger")),
            ("skew", "scope.json", lambda d: d["markers_ps"].update(armed=d["markers_ps"]["armed"]+1)),
            ("stale", "scope.json", lambda d: d["samples"][0].update(at_ps=d["markers_ps"]["start"]-1)),
            ("duplicate", "scope.json", lambda d: d["samples"][1].update(field=d["samples"][0]["field"])),
            ("corrupted", "scope.json", lambda d: d["samples"][0].update(value=None)),
            ("restore", "supervisor.json", lambda d: d["lifecycle"].update(owner_released=False)),
            ("stop path", "supervisor.json", lambda d: d["lifecycle"].update(stop_available=False)),
            ("setup budget", "supervisor.json", lambda d: d["lifecycle"].update(setup_ps=d["lifecycle"]["restored_ps"])),
            ("unavailable", "setup.json", lambda d: d["instruments"].pop("scope")),
            ("mode", "setup.json", lambda d: d.update(mode="recorded")),
        )
        for label, file, alter in mutations:
            with self.subTest(label=label), tempfile.TemporaryDirectory() as work:
                directory = Path(work).resolve() / "admission"
                bundle, number, folder, _ = example(directory, "admission", self.cases)
                self.invoke(directory, number)
                candidate = c.read(directory / "equipment-records-1.json")
                (directory / "equipment-records-1.json").unlink()
                if alter is None:
                    (folder / file).unlink()
                else:
                    self.replace(folder / file, alter)
                self.invoke(directory, number, status=1)
                self.assertFalse((directory / "equipment-records-1.json").exists())
                report = self.compare(directory, bundle, candidate)
                self.assertEqual(report["first_failure"], number)
                self.assertEqual(report["rows"][0]["status"], "failed")
                self.assertEqual(report["rows"][1]["status"], "stopped")

    def test_stimulus_and_immutable_inputs(self):
        for fault in ("authority", "wrong-action", "authority-late", "raw-changed", "missing-all", "original", "not-silent"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as work:
                directory = Path(work).resolve() / "peer"
                bundle, number, folder, _ = example(directory, "peer", self.cases)
                self.invoke(directory, number)
                candidate = c.read(directory / f"equipment-records-{number}.json")
                if fault == "authority":
                    (folder / "authority.json").unlink()
                elif fault == "wrong-action":
                    self.replace(folder / "supervisor.json",
                                 lambda d: d["lifecycle"]["stimuli"][0].update(action="unapproved"))
                elif fault == "authority-late":
                    self.replace(folder / "authority.json", lambda d: d.update(approved_ps=1200*eq.US))
                elif fault == "raw-changed":
                    # Even a valid alternate reading invalidates the previously extracted record.
                    self.replace(folder / "supervisor.json",
                                 lambda d: next(s for s in d["samples"] if s["field"] == "current_peak_ua")
                                 .update(value=151235))
                elif fault == "original":
                    (folder / "scope.raw").write_bytes(b"substituted")
                elif fault == "not-silent":
                    self.replace(folder / "scope.json",
                                 lambda d: next(s for s in d["samples"] if s["field"] == "active_ps")
                                 .update(value=1))
                else:
                    folder.rename(folder.with_name("held-equipment"))
                    candidate[0].pop("equipment")
                report = self.compare(directory, bundle, candidate)
                self.assertEqual(report["first_failure"], number)

    def test_abort_must_match_the_observed_fault(self):
        with tempfile.TemporaryDirectory() as work:
            directory = Path(work).resolve() / "abort"
            _, number, folder, _ = example(directory, "external-abort", self.cases)
            self.replace(folder / "supervisor.json",
                         lambda d: d["lifecycle"].update(abort_ps=d["lifecycle"]["abort_ps"] + eq.US + 201))
            self.assertIn("abort", self.invoke(directory, number, status=1)[1])

    def test_simulation_cannot_supply_a_fixture_measurement(self):
        from campaign_fixture import prepare
        with tempfile.TemporaryDirectory() as work:
            root = Path(work).resolve()
            _, _, folder, _ = example(root / "model", "admission", self.cases)
            session = root / "fixture"
            declaration(session, "compat-9254-40")
            prepare(session)
            bundle = cb.prepared(session, self.cases)
            trial = bundle["requests"][0]
            tag = dict(c.identity(bundle, trial), boot=17, generation=0)
            request = c.request_for(trial, tag)
            exports = folder.rename(session / "equipment-1")
            p = bundle["profile"]
            self.replace(exports / "setup.json", lambda d: d.update(tag=tag, fixture=c.digest(p),
                                                                     calibration_set=p["calibration"]))
            with self.assertRaisesRegex(ValueError, "evidence mode"):
                eq.evidence(session, bundle, trial, {}, request)

    def test_channels_cover_the_full_matrix_and_preserve_exclusions(self):
        cases = set()
        blocked = 0
        for _, p in cb.profiles():
            bundle = c.freeze(p, self.cases)
            for trial in bundle["requests"]:
                plan = eq.contract(bundle, trial["request"])
                if trial.get("blocked"):
                    blocked += 1
                    self.assertEqual(plan["excluded"], trial["blocked"])
                    self.assertNotIn("roles", plan)
                else:
                    cases.add(trial["case"])
                    self.assertTrue(set(trial["equipment"]) <= plan["roles"].keys())
                    self.assertEqual(plan["target_commands"], trial["action"] != "External")
        self.assertEqual(cases, set(range(65, 86)) - {74})
        self.assertEqual(blocked, 397)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--samples":
        destination = workspace(Path(sys.argv[2]))
        destination.mkdir(parents=True)
        cases = cb.recipe_plan()
        for scenario in PROFILES:
            example(destination / scenario, scenario, cases)
    else:
        unittest.main()
