"""Generate example exports and exercise the equipment CLI with synthetic sources."""

from contextlib import redirect_stderr, redirect_stdout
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


PROFILES = {"admission": (None, 1), "scope-probe": (None, 2), "silent-range": (None, 104),
            "difference": (None, 222), "peer": ("digital-9254", 2), "sleep-access": ("wake-9254-irq", 76),
            "external-host": ("direct-9254-12", 2), "external-abort": ("direct-9254-12", 10)}


def readings(scenario, p, number):
    """Fixed test instruments, independent of the model's trial result and vectors."""
    if scenario == "admission":
        identity = {k: p[k] for k in (
            "part", "design", "silicon", "pins", "order", "board", "assembly", "package", "marking",
            "schematic", "errata", "directions", "irq_drive", "recovery", "adapter", "occupied",
            "service_pads", "address_bytes", "chip_mode", "pdi", "idle_levels", "sync_active_high",
            "straps", "debugger", "calibration", "safety")}
        return dict(identity, idle_cs=1, idle_sck=0, edges=0, rail_mv=3291, reset_us=987, clock_start_us=497,
                    rails_to_release_us=26000, analog_mv=3297, core_mv=1194, magnetics_mv=3310,
                    strap_setup_ns=305, strap_hold_ns=42, uncertainty_mv=3, loading_pf=7,
                    levels_mv=dict(cs=3289, sck=19, jtag=16, reserved=22, test=14))
    if scenario == "scope-probe":
        frames = []
        for i, (offset, word) in enumerate((("64", "21436587"), ("74", "00000008"), ("50", "34125492"))):
            low = 2_000_000 + i * 5_000_000
            edges = [low + 450_000 + n * 12500 for n in range(144)]
            samples = edges[80::2]
            frames.append(dict(mosi="0b00" + offset + "040000000000", miso=word,
                               cs_low_ps=low, cs_high_ps=edges[-1]+420000, edges_ps=edges,
                               valid_ps=[s-4300 for s in samples], sample_ps=samples,
                               input_setup_ps=4800, input_hold_ps=5700))
        return dict(requested_hz=40000000, task_load=False, irq_load=False, rejected=False, writes=0,
                    edges=432, frames=frames, power_ps=-25700000000, reset_exit_ps=0)
    if scenario == "silent-range":
        return dict(rejected=True, edges=0, peer_writes=0)
    if scenario == "difference":
        return dict(peer_ns=100, raw=0x80000064, offset_ns=100)

    capture = {k: p[k] for k in ("source", "run", "profile", "board", "assembly", "part", "design",
                                 "silicon", "adapter", "build", "firmware", "pdi", "hz")}
    capture.update(profile_ref=c.digest(p), request=number, **{k: p["option"][k] for k in
                                                            ("variant", "pin_map_ref", "medium_ref")})
    data = dict(capture=capture, terminal="completed", elapsed_us=199870, fault_us=0, retired_us=0,
                last_edge_us=0, retries=0, release_failures=0, unexpected_effects=0, effect_state="none",
                current_peak_ua=151234, pad_contention_ps=0, outputs_inhibited=True)
    if scenario == "peer":
        return dict(data, stage="walking-in", active_ps=0, setup_ns=0, hold_ns=0, host_edges=0,
                    config_hex="04010000000002000000000000001f00", device_emulation=True,
                    package_pins=[49, 52, 53, 62, 63], inactive_during_fault=False,
                    peer_after_reset_or_link=[], pads_after_reset_or_link=[], peer_address=4096,
                    peer_patterns=[0, 1, 2, 0], pad_patterns=[0, 1, 2, 0], input_mask=3, output_mask=12,
                    input_event="frame", output_event="frame-end", outvalid_active_high=True, update_us=0,
                    input_sample_us=11, watchdog_us=0, outvalid_edges=0, output_final=0, restore_drives=0)
    if scenario == "sleep-access":
        return dict(data, stage="sleep-access", mode=3, register="byte-test", active_ps=3100000,
                    setup_ns=23, hold_ns=22, mosi="030064000000ff", miso_hex="00000000",
                    response="silent", cs_wake=True, other_stimuli=0, pre_access_ua=89731,
                    wake_time_us=1531, host_edges=0, frames=1, reset_confirmed=True,
                    sleep_gate_us=1000, sleep_cycles=0, measured_hz=20000000, shortest_half_ps=25000,
                    receiver_margin_ps=5100, cs_setup_ps=900000, cs_hold_ps=950000, cs_idle_ps=975000,
                    startup=[[320, 1, 128], [321, 1, 0], [336, 1, 0], [272, 2, 1], [1282, 2, 64],
                             [0, 1, 192], [1, 1, 3], [2, 2, 0], [4, 1, 8], [5, 1, 8], [6, 1, 8],
                             [3584, 2, 22136], [3588, 2, 192]],
                    preflight_image_hex="80" + "00"*13 + "e9" + "00"*113)
    data.update(stage="wire", address=0, active_ps=4850000, setup_ns=23, hold_ns=22,
                mosi="033064000000ff", payload_hex="21436587", peer_hex="21436587", setcfg_hex="",
                write_hex="", following_wait_ps=[], internal_wait_ps=0, write_to_read_ns=0,
                extra_clock_edges=0, fallback_frames=0, region=0x3064, user_ram=[], sm0=[], peer_sm0=[],
                peer_image_hex="", released_once=False, irq_causes=[], clock_pairs_ns=[],
                measured_hz=12000000, shortest_half_ps=41666, receiver_margin_ps=5100,
                cs_setup_ps=900000, cs_hold_ps=950000, cs_idle_ps=975000,
                startup=[[320, 1, 130], [321, 1, 0], [336, 1, 0], [272, 2, 1], [1282, 2, 64],
                         [0, 1, 192], [1, 1, 3], [2, 2, 0], [4, 1, 8], [5, 1, 8], [6, 1, 8],
                         [3584, 2, 22136], [3588, 2, 192]],
                preflight_image_hex="82" + "00"*13 + "24" + "00"*113)
    if scenario == "external-abort":
        data.update(stage="interrupt-transfer", address=0x1100, region=0x1100, terminal="interrupted",
                    fault_us=1000, last_edge_us=1040, retired_us=1105, effect_state="possible",
                    active_ps=14200000, mosi="0b510010" + "00"*17, payload_hex="", peer_hex="")
    return data


def example(directory, scenario, cases):
    variant, number = PROFILES[scenario]
    c.campaign("sample", directory, variant)
    c.campaign("prepare", directory, cases=cases)
    bundle = cb.prepared(directory, cases)
    records = []
    for row in c.model_records(bundle):
        records.append(row)
        if row["event"] == "admit" and row["tag"]["request"] == number:
            break
    admission = records[-1]
    cb.records_to(directory / "private.jsonl", records)
    with redirect_stdout(StringIO()):
        c.campaign("issue", directory, cases=cases, equipment=True)
    request = c.read(directory / f"request-{number}.json")
    with (directory / "private.jsonl").open("a", encoding="utf-8") as output:
        output.write(c.encode(request) + "\n")
    folder = export_samples(directory, scenario, bundle, admission, request)
    return bundle, number, folder, request


def export_samples(directory, scenario, bundle, admission, request, mode="simulated"):
    number = request["tag"]["request"]
    observed = readings(scenario, bundle["profile"], number)
    plan = eq.contract(bundle, number)
    folder = directory / f"equipment-{number}"
    folder.mkdir()
    common = dict(format=1, tag=request["tag"], fixture=c.digest(bundle["profile"]),
                  origin="fake-common-trigger-91", mode=mode)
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
            samples.append(dict(seq=seq, at_ps=markers["start"]+seq*eq.US, field=field, unit=unit, value=value))
        record = dict(common, **instrument, role=role, adapter=spec["adapter"], markers_ps=markers,
                      samples=samples, original_sha256=None)
        if role == "scope":
            raw = c.encode(samples).encode()
            (folder / "scope.raw").write_bytes(raw)
            record["original_sha256"] = cb.sha256(raw).hexdigest()
        if role == "supervisor":
            abort = trigger + observed["fault_us"] * eq.US if scenario == "external-abort" else None
            stimuli = []
            if scenario == "peer":
                stimuli.append(dict(action="pins", at_ps=trigger+eq.US))
            if scenario == "difference":
                stimuli.append(dict(action="clock", at_ps=trigger+eq.US))
            if scenario in ("external-host", "external-abort", "sleep-access"):
                stimuli.append(dict(action="external-host", at_ps=trigger+1100*eq.US if scenario == "sleep-access"
                                    else trigger+eq.US))
            if abort:
                stimuli.append(dict(action="bus-fault", at_ps=abort))
            record["lifecycle"] = dict(setup_ps=1000*eq.US, abort_ps=abort, restored_ps=end+500*eq.US,
                                       stop_available=True, isolated=True, retired=True, owner_released=True,
                                       stimuli=stimuli,
                                       before=admission["saved"], after=admission["saved"])
        c.write(folder / (role + ".json"), record)
    c.write(folder / "setup.json", dict(common, calibration_set=bundle["profile"]["calibration"], instruments=instruments))
    if plan["actions"]:
        c.write(folder / "authority.json", dict(operator="private-operator", origin=common["origin"],
                                                actions=plan["actions"], approved_ps=armed,
                                                request=c.digest(request), admission=c.digest(admission)))
    return folder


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
                if scenario in ("scope-probe", "difference", "silent-range"):
                    self.assertEqual(request["commands"], ["campaign", f"86 {10000+number} {number} CONFIRM"])
                else:
                    self.assertEqual(request["commands"], [])
                if scenario == "peer" or scenario.startswith("external-"):
                    self.assertIn("peer", plan["roles"])
                if scenario.startswith("external-"):
                    self.assertTrue(plan["roles"]["external-host"]["fields"])
                    self.assertEqual(plan["roles"]["reader"]["fields"], {"preflight_image_hex": "hex"})
                before = {p.name: p.read_bytes() for p in folder.iterdir()}
                self.assertEqual(self.invoke(directory, number)[0], "Equipment capture compared offline\n")
                self.assertEqual(before, {p.name: p.read_bytes() for p in folder.iterdir()})
                candidate = c.read(directory / f"equipment-records-{number}.json")
                report = self.compare(directory, bundle, candidate)
                self.assertEqual(report["rows"][number-1]["status"], "simulated")
                self.assertFalse(report["physical_credit"])
                if scenario == "admission":
                    self.assertEqual(report["rows"][0]["metrics"]["rail_mv"], 3291)
                elif scenario == "scope-probe":
                    self.assertEqual(report["rows"][1]["metrics"]["margin_ps"], 4100)
                elif scenario == "silent-range":
                    self.assertEqual(candidate[0]["observation"], dict(rejected=True, edges=0))
                elif scenario == "difference":
                    self.assertEqual(candidate[0]["observation"], dict(peer_ns=100, raw=0x80000064))
                else:
                    self.assertEqual(report["rows"][number-1]["metrics"]["current_peak_ua"], 151234)
                exported = c.encode(cb.reports_for([report], self.cases, "simulated"))
                for private in ("private-source", "private-cal-", "fake-common-trigger", "private-operator",
                                "markers_ps", "equipment-", "peer_patterns", "valid_ps", "0b00640400"):
                    self.assertNotIn(private, exported)

    def test_supplemental_instrument_disagreements(self):
        for scenario, role, field, wrong in (("silent-range", "peer", "peer_writes", 1),
                                              ("difference", "pulse", "offset_ns", -100),
                                              ("sleep-access", "counter", "sleep_cycles", 1)):
            with self.subTest(scenario=scenario), tempfile.TemporaryDirectory() as work:
                directory = Path(work).resolve() / scenario
                _, number, folder, _ = example(directory, scenario, self.cases)
                self.replace(folder / (role + ".json"),
                             lambda d: next(s for s in d["samples"] if s["field"] == field).update(value=wrong))
                self.invoke(directory, number, status=1)

    def test_supervisor_calibration_includes_lifecycle_uncertainty(self):
        with tempfile.TemporaryDirectory() as work:
            directory = Path(work).resolve() / "admission"
            bundle, _, folder, request = example(directory, "admission", self.cases)
            admission = next(cb.checked_records(directory / "private.jsonl"))
            path = folder / "supervisor.json"
            supervisor = c.read(path)
            timing = supervisor["lifecycle"]
            restored = timing["restored_ps"]
            setup = c.read(folder / "setup.json")
            instrument = setup["instruments"]["supervisor"]
            self.assertEqual(instrument["uncertainty_ps"], 100)
            self.assertNotEqual(instrument["offset_ps"], 0)
            for phase in ("open", "measured", "collect"):
                timing["restored_ps"] = None if phase == "open" else restored
                path.write_text(c.encode(supervisor), encoding="utf-8")
                for edge in ("setup", "restore"):
                    for margin in (0, 99, 100):
                        with self.subTest(phase=phase, edge=edge, margin=margin):
                            instrument["valid_ps"] = [timing["setup_ps"] - (margin if edge == "setup" else 1000),
                                                      restored + (margin if edge == "restore" else 1000)]
                            (folder / "setup.json").write_text(c.encode(setup), encoding="utf-8")
                            args = (directory, bundle, bundle["requests"][0], admission, request)
                            if margin < 100 and (edge == "setup" or phase != "open"):
                                with self.assertRaisesRegex(ValueError, "setup|restoration"):
                                    eq.evidence(*args, measurement=phase != "collect")
                            else:
                                eq.evidence(*args, measurement=phase != "collect")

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
            ("expired supervisor", "setup.json",
             lambda d: d["instruments"]["supervisor"].update(valid_ps=[0, 301200*eq.US])),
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
                self.assertNotIn(2, report["proof"]["66"]["exclusions"])
                self.assertFalse(cb.case_passed(report, 66, "simulated"))

    def test_capture_must_span_admission_and_bind_original_sources(self):
        for fault in ("short", "duplicate-source", "empty-raw", "missing-ledger", "ambiguous", "oversize"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as work:
                directory = Path(work).resolve() / "admission"
                _, number, folder, _ = example(directory, "admission", self.cases)
                if fault == "short":
                    for role in ("scope", "supervisor"):
                        self.replace(folder / (role + ".json"),
                                     lambda d: d["markers_ps"].update(end=d["markers_ps"]["start"]+10000*eq.US))
                    self.replace(folder / "supervisor.json", lambda d: d["lifecycle"].update(restored_ps=11400*eq.US))
                elif fault == "duplicate-source":
                    self.replace(folder / "setup.json",
                                 lambda d: d["instruments"]["scope"].update(instrument="private-source-supervisor"))
                    self.replace(folder / "scope.json", lambda d: d.update(instrument="private-source-supervisor"))
                elif fault == "ambiguous":
                    for role in ("scope", "supervisor"):
                        self.replace(folder / (role + ".json"),
                                     lambda d: d["markers_ps"].update(armed=d["markers_ps"]["start"]))
                elif fault == "missing-ledger":
                    (directory / "request-1.json").unlink()
                else:
                    raw = b"" if fault == "empty-raw" else b"x" * (eq.MAX_EXPORT + 1)
                    (folder / "scope.raw").write_bytes(raw)
                    self.replace(folder / "scope.json", lambda d: d.update(original_sha256=cb.sha256(raw).hexdigest()))
                self.invoke(directory, number, status=1)
                self.assertFalse((directory / "equipment-records-1.json").exists())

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

    def test_out_of_window_and_unexpected_activity(self):
        for scenario in ("external-abort", "scope-probe", "peer"):
            with self.subTest(scenario=scenario), tempfile.TemporaryDirectory() as work:
                directory = Path(work).resolve() / scenario
                _, number, folder, _ = example(directory, scenario, self.cases)
                if scenario == "external-abort":
                    self.replace(folder / "supervisor.json", lambda d: d["lifecycle"]["stimuli"][-1]
                                 .update(at_ps=d["lifecycle"]["abort_ps"] + eq.US))
                elif scenario == "scope-probe":
                    # Preserve every timing difference, including power to CS,
                    # but displace the entire trace from the reset reference.
                    def displace(row):
                        for sample in row["samples"]:
                            if sample["field"] in ("power_ps", "reset_exit_ps"):
                                sample["value"] += 10**14
                            if sample["field"] == "frames":
                                for frame in sample["value"]:
                                    for key in ("cs_low_ps", "cs_high_ps"):
                                        frame[key] += 10**14
                                    for key in ("edges_ps", "sample_ps", "valid_ps"):
                                        frame[key] = [v + 10**14 for v in frame[key]]
                    for role in ("scope", "supervisor"):
                        self.replace(folder / (role + ".json"), displace)
                else:
                    c.write(folder / "console.json", ["unexpected activity"])
                self.invoke(directory, number, status=1)
                self.assertFalse((directory / f"equipment-records-{number}.json").exists())

    def test_repeated_request_cannot_reuse_an_earlier_success(self):
        with tempfile.TemporaryDirectory() as work:
            directory = Path(work).resolve() / "admission"
            bundle, number, _, _ = example(directory, "admission", self.cases)
            log = directory / "private.jsonl"
            admission, request = cb.checked_records(log)
            result = eq.evidence(directory, bundle, bundle["requests"][0], admission, request)
            with log.open("a", encoding="utf-8") as out:
                for row in (*result, admission, request):
                    out.write(c.encode(row) + "\n")
            self.invoke(directory, number, status=1)
            self.assertFalse((directory / "equipment-records-1.json").exists())

    def test_only_one_external_drive_during_sleep_access(self):
        for scenario in ("sleep-access", "external-host"):
            with self.subTest(scenario=scenario), tempfile.TemporaryDirectory() as work:
                directory = Path(work).resolve() / scenario
                _, number, folder, _ = example(directory, scenario, self.cases)
                path = folder / "supervisor.json"
                original = path.read_bytes()
                supervisor = c.read(path)
                drives = supervisor["lifecycle"]["stimuli"]
                self.assertEqual([d["action"] for d in drives], ["external-host"])
                drives.append(dict(drives[0], at_ps=drives[0]["at_ps"] + eq.US))
                path.write_text(c.encode(supervisor), encoding="utf-8")
                if scenario == "sleep-access":
                    self.invoke(directory, number, status=1)
                    self.assertFalse((directory / f"equipment-records-{number}.json").exists())
                    path.write_bytes(original)
                self.invoke(directory, number)

    def test_active_drive_and_reader_are_independent_inputs(self):
        for fault in ("missing-drive", "duplicate-drive", "wrong-image", "bad-fault-time"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as work:
                directory = Path(work).resolve() / "abort"
                _, number, folder, _ = example(directory, "external-abort", self.cases)
                if fault == "wrong-image":
                    self.replace(folder / "reader.json", lambda d: d["samples"][0].update(value="00"*128))
                elif fault == "bad-fault-time":
                    self.replace(folder / "fault_injector.json",
                                 lambda d: next(s for s in d["samples"] if s["field"] == "fault_us")
                                 .update(value="1000"))
                else:
                    self.replace(folder / "supervisor.json",
                                 lambda d: d["lifecycle"].update(
                                     stimuli=d["lifecycle"]["stimuli"] * (0 if fault == "missing-drive" else 2)))
                self.invoke(directory, number, status=1)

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
                    for role, schema in plan["roles"].items():
                        if role != "supervisor":
                            self.assertTrue(schema["fields"], (role, trial["name"]))
                    if trial["expected"].get("stage") in ("sleep-access", "no-wait-byte"):
                        self.assertIn("mosi", plan["roles"]["external-host"]["fields"])
                        self.assertIn("external-host", plan["required_stimuli"])
                    self.assertEqual(plan["target_commands"], trial["action"] != "External")
                    self.assertTrue(set(plan["required_stimuli"]) <= set(plan["actions"]))
                    if trial["action"] == "Refresh":
                        self.assertTrue({"expiry_us", "pdi_counters", "process_counters"} <=
                                        plan["roles"]["peer"]["fields"].keys())
                    if "counter" in plan["roles"] and trial["action"] == "IrqClock":
                        self.assertIn("cycles", plan["roles"]["counter"]["fields"])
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
