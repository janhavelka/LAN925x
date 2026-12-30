"""Exercise the operator steps with scripted decisions and independent fake captures."""

from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import test_campaign_transport as fixture_transport
from test_campaign_equipment import export_samples, readings
from campaign_fixture import DECLARATION, prepare
from test_campaign_fixture import declaration

import campaign as c
import campaign_bundle as cb
import campaign_operator as op
from lan925x_hil import main


class Decision:
    def __init__(self, clock, delay=1.5, answer=True, overrun=0, on_answer=None):
        self.clock, self.delay, self.answer, self.overrun = clock, delay, answer, overrun
        self.on_answer = on_answer
        self.shown = []

    def begin(self, challenge):
        self.shown.append(challenge)
        delay = self.delay(challenge) if callable(self.delay) else self.delay
        self.ready = self.clock() + delay

    def poll(self):
        if self.clock() < self.ready:
            return None
        self.clock.now += self.overrun
        if self.on_answer:
            self.on_answer()
        return self.answer


class OperatorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = cb.recipe_plan()
        fixture_transport.Transport.setUpClass()

    def initial(self, directory):
        data = declaration(directory, "compat-9254-40")
        data["board"]["firmware"] = 86
        (directory / DECLARATION).write_text(c.encode(data), encoding="utf-8")
        with patch.object(cb, "recipe_plan", return_value=self.cases):
            prepare(directory)
        bundle = cb.prepared(directory, self.cases)
        auth = dict(c.authorization_template(bundle), bundle="reviewed", operator="private-operator")
        c.write(directory / "authorization.json", auth)
        clock = fixture_transport.Clock()
        work = op.Workflow(directory, bundle, auth, self.cases, clock=clock, sleep=clock.sleep)
        c.write(directory / "operator-admission.json", self.admission(bundle, 1, 52, ""))
        return work, clock

    def admission(self, bundle, n, boot, greeting):
        p = bundle["profile"]
        trial = bundle["requests"][n-1]
        setup = c.observation(p, bundle["requests"][0])
        setup["safety"]["permission"] = True
        return dict(event="admit", tag=dict(c.identity(bundle, trial), boot=boot, generation=0),
                    setup=setup, preflight=trial["preflight"], saved=c.saved_state(p, trial), greeting=greeting)

    def collect(self, work, scenario):
        admission, request = work.records()[-2:]
        def observed(name, profile, n):
            values = readings(name, profile, n)
            if name == "admission":
                values["safety"] = dict(values["safety"], permission=True)
            return values
        with patch("test_campaign_equipment.readings", side_effect=observed):
            folder = export_samples(work.directory, scenario, work.bundle, admission, request, mode="recorded")
        supervisor = folder / "supervisor.json"
        restored = supervisor.read_bytes()
        acquired = c.read(supervisor)
        acquired["lifecycle"].update(restored_ps=None, isolated=None, retired=None, owner_released=None, after=None)
        supervisor.write_text(c.encode(acquired), encoding="utf-8")
        work.run("measure")
        self.assertEqual(work.status()["state"], "restoration")
        supervisor.write_bytes(restored)
        work.run("collect")

    def attach(self, work, clock, faults=()):
        root = work.directory
        c.write(root / "serial-admission.json", self.admission(work.bundle, 2, None, None))
        c.write(root / "serial-endpoint.json",
                dict(endpoint="fake-endpoint", fixture_ref=work.auth["fixture_ref"], reset_lines_isolated=True))
        hello = f"campaign {work.bundle['seal']} 86 53 0\r\n".encode()
        return fixture_transport.Peer(hello, clock, root, set(faults))

    def after_admission(self, path, *, faults=(), profile="compat-9254-40"):
        directory, bundle, auth, peer, _ = fixture_transport.Transport().fixture(
            path, faults=frozenset(faults), permit=False, profile=profile)
        claim, owner = cb.fixture_claim(directory, bundle, auth)
        claim.parent.mkdir()
        c.write(claim, owner)
        clock = peer.clock
        work = op.Workflow(directory, bundle, auth, self.cases, clock=clock, sleep=clock.sleep)
        work.run("review", reviewer="private-reviewer")
        return work, clock, peer

    def serial(self, work, peer, terminal):
        work.run("run", endpoint="fake-endpoint", terminal=terminal, factory=lambda _: peer)

    def test_external_then_serial_and_reviewed_pause_resume(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work, clock = self.initial(root)
            self.assertEqual(work.status()["state"], "admission")
            external = Decision(clock, delay=2.)
            args = ["--campaign", "operator", "--workspace", str(root), "--bundle", "synthetic-bundle",
                    "--bundle-digest", "a" * 64]
            with (patch.object(cb, "session_paths", return_value=(root, {}, self.cases)),
                  patch.object(cb, "binding", return_value=(work.bundle, work.auth)),
                  patch.object(op, "Workflow", return_value=work), patch.object(op, "Terminal", return_value=external),
                  patch.object(op, "serial_trial", side_effect=AssertionError("external step opened a port")),
                  redirect_stdout(StringIO())):
                self.assertEqual(main([*args, "--step", "admit"]), 0)
                self.assertEqual(main([*args, "--step", "run", "--live"]), 0)
            self.assertEqual(c.read(root/"request-1.json")["commands"], [])
            self.assertEqual(work.status()["state"], "measurement")
            with self.assertRaisesRegex(ValueError, "evidence step"):
                work.run("collect")
            self.collect(work, "admission")
            self.assertEqual(work.status()["state"], "review-restoration")
            with self.assertRaisesRegex(ValueError, "distinct"):
                work.run("review", reviewer="PRIVATE-OPERATOR")
            with self.assertRaisesRegex(ValueError, "independent review"):
                work.run("pause")
            work.run("review", reviewer="private-reviewer")
            work.run("pause")
            self.assertEqual(work.status()["state"], "paused")
            with self.assertRaisesRegex(ValueError, "paused"):
                work.run("admit")
            work.run("resume")
            peer = self.attach(work, clock)
            work.run("admit")
            choice = Decision(clock, delay=3.35)
            self.serial(work, peer, choice)
            self.assertEqual(peer.tx, [b"campaign\n", b"86 53 2 CONFIRM\n"])
            self.assertEqual(choice.shown[0]["boot"], 53)
            permit = c.read(root / "permit-2.json")
            request = c.read(root / "request-2.json")
            self.assertEqual(permit["request"], c.digest(request))
            self.assertEqual(permit["through_admission"], op.history_digest(work.records()[:-1]))
            self.assertEqual(choice.shown[0]["permit"], c.digest(permit))
            self.assertEqual(choice.shown[0]["commands"], ["campaign", "86 53 2 CONFIRM"])
            self.assertEqual(choice.shown[0]["fixture"], work.auth["fixture_ref"])
            timing = c.read(root / "operator-decision-2.json")
            journal = list(c.import_records(root / "transport-2.jsonl"))
            writes = [r["monotonic_ns"] for r in journal if r["event"] == "write"]
            delay = timing["decision_ns"] - timing["displayed_ns"]
            self.assertGreaterEqual(delay, 3_350_000_000)
            self.assertLessEqual(delay, 3_360_000_001)  # One bounded keyboard poll of quantization.
            self.assertGreaterEqual((writes[1]-writes[0])/1e9, 3.35)
            self.assertLess((writes[1]-writes[0])/1e9, 8)
            self.collect(work, "scope-probe")
            report, _ = cb.attended_result(root, work.bundle, work.auth, self.cases)
            self.assertEqual([row["status"] for row in report["rows"][:2]], ["compared"]*2)
            self.assertEqual(work.status()["completed"], [1, 2])
            self.assertFalse(report["physical_credit"])
            for label in ("private-operator", "private-reviewer", "fake-endpoint", "private-source"):
                self.assertNotIn(label, c.encode(report))
            self.assertTrue((root / "operator-review-1.json").is_file())
            self.assertTrue((root / "operator-resume-2.json").is_file())
            public = cb.reports_for([report], work.cases, "compared")
            self.assertEqual(public["case-65.json"]["profiles"][0]["trials"], report["rows"][:1])
            self.assertEqual(public["case-66.json"]["profiles"][0]["trials"][0], report["rows"][1])
            for label in ("private-operator", "private-reviewer", "fake-endpoint", "private-source", "displayed_ns"):
                self.assertNotIn(label, c.encode(public))

    def test_file_approval_cannot_outlive_its_draft_or_window(self):
        for fault in ("draft", "expired", "replay"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as temp:
                root = Path(temp).resolve() / "session"
                work, clock = self.initial(root)
                work.run("admit")

                def edit():
                    path = root / "operator-admission.json"
                    changed = c.read(path)
                    changed["setup"]["rail_mv"] += 1
                    path.write_text(c.encode(changed), encoding="utf-8")

                if fault == "replay":
                    work.run("run", terminal=Decision(clock))
                    self.collect(work, "admission")
                    path = root / "operator-decision-1.json"
                    row = c.read(path)
                    row.update(decision_ns=500_000_000_000, deadline_ns=501_000_000_000)
                    path.write_text(c.encode(row), encoding="utf-8")
                    self.assertEqual(work.status()["completed"], [])
                else:
                    choice = Decision(clock, delay=60 if fault == "expired" else 1,
                                      on_answer=edit if fault == "draft" else None)
                    with self.assertRaises(ValueError):
                        work.run("run", terminal=choice)
                    self.assertFalse((root / "request-1.json").exists())
                self.assertEqual(work.status()["first_failure"], 1)

    def test_review_cannot_be_skipped_by_switching_to_manual_issuance(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work, clock = self.initial(root)
            work.run("admit")
            work.run("run", terminal=Decision(clock))
            self.collect(work, "admission")
            self.assertEqual(work.status()["review_request"], 1)
            peer = self.attach(work, clock)
            claim, owner = cb.fixture_claim(root, work.bundle, work.auth)
            with self.assertRaisesRegex(ValueError, "guided"):
                op.serial_trial(root, work.bundle, work.auth, work.cases, claim, owner, "fake-endpoint",
                                factory=lambda _: peer, clock=clock, sleep=clock.sleep)
            self.assertEqual(peer.opened, 0)
            admission = self.admission(work.bundle, 2, 53, peer.greeting.decode("ascii").strip())
            op.append_private(root, admission)
            req, prefix = cb.attended_result(root, work.bundle, work.auth, work.cases, issue=True)
            c.write(root / "permit-2.json", cb.permit_for(work.auth, work.bundle, req, prefix))
            with self.assertRaisesRegex(ValueError, "guided"):
                cb.issue_request(root, work.bundle, work.auth, claim, owner, req, prefix)
            self.assertFalse((root / "request-2.json").exists())

    def test_change_during_durable_issuance_never_confirms(self):
        for change in ("decision", "history", "pause"):
            with self.subTest(change=change), tempfile.TemporaryDirectory() as temp:
                work, clock, peer = self.after_admission(Path(temp).resolve())
                work.run("admit")
                issue = cb.issue_request

                def alter(*args):
                    issue(*args)
                    if change == "history":
                        records = work.records()
                        records[-1]["setup"]["rail_mv"] += 1
                        work.raw.write_text("".join(c.encode(r)+"\n" for r in records), encoding="utf-8")
                    elif change == "decision":
                        path = work.directory / "operator-decision-2.json"
                        row = dict(c.read(path), displayed_ns=0, decision_ns=1)
                        path.write_text(c.encode(row), encoding="utf-8")
                    else:
                        c.write(work.directory / "operator-pause-2.json", {})

                with patch.object(cb, "issue_request", side_effect=alter), self.assertRaises(ValueError):
                    self.serial(work, peer, Decision(clock))
                self.assertEqual(peer.tx, [b"campaign\n"])
                self.assertEqual(work.status()["first_failure"], 2)
                self.assertEqual(peer.closed, 1)

    def test_restart_rechecks_claim_pause_draft_and_stop(self):
        for fault in ("missing-claim", "resume", "draft", "cancel", "truncated"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as temp:
                work, clock, peer = self.after_admission(Path(temp).resolve())
                root = work.directory
                work.run("pause")
                work.run("resume")
                work.run("admit")
                self.assertEqual(work.status()["state"], "action-approval")
                if fault == "missing-claim":
                    claim, _ = cb.fixture_claim(root, work.bundle, work.auth)
                    claim.rename(root / "lost-claim.json")
                elif fault == "draft":
                    path = root / "serial-admission.json"
                    row = c.read(path)
                    row["setup"]["rail_mv"] += 1
                    path.write_text(c.encode(row), encoding="utf-8")
                elif fault == "resume":
                    for step in ("pause", "resume"):
                        path = root / f"operator-{step}-2.json"
                        path.write_text(c.encode(dict(c.read(path), evidence="0"*64)), encoding="utf-8")
                elif fault == "cancel":
                    (root / "serial-stop").touch()
                else:
                    with work.raw.open("a", encoding="utf-8") as out:
                        out.write('{"event":')
                restart = op.Workflow(root, work.bundle, work.auth, self.cases, clock=clock, sleep=clock.sleep)
                status = restart.status()
                self.assertEqual(status["state"], "stopped")
                self.assertFalse(status["permission_granted"])
                self.assertEqual(status["first_failure"], 2)
                self.assertTrue(status["recovery"]["independent_checks"])
                with self.assertRaises(ValueError):
                    self.serial(restart, peer, Decision(clock))
                self.assertEqual(peer.opened, 0)

    def test_measurement_preserves_original_and_rejects_known_failure(self):
        for fault in ("failed", "changed", "malformed"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as temp:
                work, clock, peer = self.after_admission(Path(temp).resolve())
                work.run("admit")
                self.serial(work, peer, Decision(clock))
                folder = export_samples(work.directory, "scope-probe", work.bundle,
                                        *work.records()[-2:], mode="recorded")
                path = folder / "supervisor.json"
                original = c.read(path)
                if fault == "failed":
                    original["lifecycle"]["retired"] = False
                if fault == "malformed":
                    original["lifecycle"] = None
                path.write_text(c.encode(original), encoding="utf-8")
                raw = path.read_bytes()
                if fault == "changed":
                    work.run("measure")
                    original["lifecycle"]["restored_ps"] += 1
                    path.write_text(c.encode(original), encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "recovery"):
                    work.run("collect" if fault == "changed" else "measure")
                self.assertEqual((work.directory / "operator-supervisor-2.json").read_bytes(), raw)
                self.assertEqual(work.status()["first_failure"], 2)
                self.assertEqual(len(work.records()), 6)

    def test_fresh_decisions_on_both_sides_of_expiry(self):
        for late in (False, True):
            with self.subTest(late=late), tempfile.TemporaryDirectory() as temp:
                work, clock, peer = self.after_admission(Path(temp).resolve())
                work.run("admit")
                choice = Decision(clock, delay=lambda row: row["available_s"]-.025, overrun=.06 if late else 0)
                if late:
                    with self.assertRaises(ValueError):
                        self.serial(work, peer, choice)
                    self.assertEqual(peer.tx, [b"campaign\n"])
                else:
                    self.serial(work, peer, choice)
                    self.assertEqual(peer.tx, [b"campaign\n", b"86 53 2 CONFIRM\n"])
                self.assertEqual(peer.closed, 1)
                n = c.read(work.directory/"operator-decision-2.json")
                self.assertEqual(n["outcome"], "expired" if late else "approved")
                self.assertEqual((work.directory / "permit-2.json").exists(), not late)
                self.assertEqual((work.directory / "request-2.json").exists(), not late)

    def test_intrusive_denial_and_incomplete_prerequisite(self):
        with tempfile.TemporaryDirectory() as temp:
            work, clock, _ = self.after_admission(Path(temp).resolve(), profile="digital-9254")
            c.write(work.directory / "operator-admission.json", self.admission(work.bundle, 2, 53, ""))
            work.run("admit")
            choice = Decision(clock, answer=False)
            with self.assertRaisesRegex(ValueError, "denied"):
                work.run("run", terminal=choice, factory=lambda _: self.fail("opened a port"))
            self.assertIn("pins", choice.shown[0]["actions"])
            self.assertFalse((work.directory / "permit-2.json").exists())
            self.assertEqual(work.status()["first_failure"], 2)
            with self.assertRaisesRegex(ValueError, "safe boundary"):
                work.run("resume")
        with tempfile.TemporaryDirectory() as temp:
            work, _, _ = self.after_admission(Path(temp).resolve(), profile="phy-9254")
            with (patch.object(cb, "session_paths", return_value=(work.directory, {}, self.cases)),
                  patch.object(cb, "binding", return_value=(work.bundle, work.auth)),
                  patch.object(op, "serial_trial") as serial):
                out = StringIO()
                with redirect_stdout(out):
                    op.command(work.directory, work.directory, "reviewed", "status")
                state = c.decode(out.getvalue())
                self.assertEqual(state["prerequisite_cases"], [72])
                self.assertEqual(state["state"], "blocked")
                with self.assertRaisesRegex(ValueError, "prior case review"):
                    op.command(work.directory, work.directory, "reviewed", "run", endpoint="fake-endpoint")
                serial.assert_not_called()

    def test_cancellation_changed_admission_lost_reply_and_failed_restoration(self):
        for fault in ("cancel", "edited", "review-edited", "lost", "restore", "evidence-edited"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as temp:
                work, clock, peer = self.after_admission(Path(temp).resolve(), faults={"lost"} if fault == "lost" else ())
                root = work.directory
                work.run("admit")

                def edit():
                    records = work.records()
                    records[-1]["setup"]["rail_mv"] += 1
                    (root/"private.jsonl").write_text("".join(c.encode(row)+"\n" for row in records), encoding="utf-8")

                def edit_review():
                    path = root / "operator-review-1.json"
                    record = c.read(path)
                    path.write_text(c.encode(dict(record, reviewer="changed-reviewer")), encoding="utf-8")

                if fault == "cancel":
                    clock.wake = lambda: (root / "serial-stop").touch() if len(peer.tx) == 2 else None
                choice = Decision(clock, on_answer={"edited": edit, "review-edited": edit_review}.get(fault))
                if fault in ("restore", "evidence-edited"):
                    self.serial(work, peer, choice)
                    admission, request = work.records()[-2:]
                    folder = export_samples(root, "scope-probe", work.bundle, admission, request, mode="recorded")
                    work.run("measure")
                    if fault == "restore":
                        exported = c.read(folder / "supervisor.json")
                        exported["lifecycle"]["retired"] = False
                        (folder / "supervisor.json").write_text(c.encode(exported), encoding="utf-8")
                    else:
                        exported = c.read(folder / "supervisor.json")
                        next(sample for sample in exported["samples"] if sample["field"] == "power_ps")["value"] -= 100
                        (folder / "supervisor.json").write_text(c.encode(exported), encoding="utf-8")
                    with self.assertRaisesRegex(ValueError, "restoration"):
                        work.run("collect")
                else:
                    with self.assertRaises(ValueError):
                        self.serial(work, peer, choice)
                self.assertEqual(len(peer.tx), 1 if fault in ("edited", "review-edited") else 2)
                restart = op.Workflow(root, work.bundle, work.auth, self.cases, clock=clock, sleep=clock.sleep)
                status = restart.status()
                self.assertEqual(status["first_failure"], 2)
                self.assertEqual(status["outstanding"], [2])
                self.assertTrue(status["recovery"]["checks"])
                with self.assertRaisesRegex(ValueError, "safe boundary"):
                    self.serial(restart, peer, Decision(clock))
                self.assertEqual(peer.opened, 1)
                claim, _ = cb.fixture_claim(root, work.bundle, work.auth)
                self.assertTrue(claim.is_file())

    def test_cli_live_selection_and_step_arguments(self):
        args = ["--campaign", "operator", "--workspace", "unused", "--bundle", "unused",
                "--bundle-digest", "0"*64]
        with patch.object(op, "command") as command, redirect_stderr(StringIO()):
            for options in (["--step", "run"], ["--step", "status", "--port", "fake"], ["--step", "review"]):
                with self.assertRaises(SystemExit):
                    main([*args, *options])
            command.assert_not_called()
            self.assertEqual(main([*args, "--step", "run", "--live", "--port", "fake"]), 0)
            self.assertEqual(command.call_args.kwargs["endpoint"], "fake")


if __name__ == "__main__":
    unittest.main()
