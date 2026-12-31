"""Exercise the operator steps with scripted decisions and independent fake captures."""

from contextlib import redirect_stderr, redirect_stdout
from functools import partial
from hashlib import sha256
from io import StringIO
import json
from pathlib import Path
import shutil
import sys
import tempfile
from types import SimpleNamespace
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
    def __init__(self, clock, delay=1.5, answer=True, overrun=0, on_answer=None, skip=False):
        self.clock, self.delay, self.answer, self.overrun = clock, delay, answer, overrun
        self.on_answer, self.skip = on_answer, skip
        self.shown = []

    def begin(self, challenge):
        self.shown.append(challenge)
        delay = self.delay(challenge) if callable(self.delay) else self.delay
        self.ready = self.clock() + delay
        if self.skip:  # One long sleep instead of thousands of polls.
            self.clock.wake = lambda: setattr(self.clock, "now", max(self.clock.now, self.ready))

    def poll(self):
        if self.clock() < self.ready:
            return None
        if self.overrun:
            self.clock.now += self.overrun
        if self.on_answer:
            self.on_answer()
        return self.answer


class Console:
    """Host keyboard. `typed` arrives after the prompt, the first `y` was queued before it."""

    def __init__(self, name, clock, typed):
        self.name, self.clock, self.typed, self.buffer = name, clock, typed, "y\n"
        clock.wake = self.type

    def type(self):
        self.clock.now += 0 if self.typed else 5  # Nothing else follows.
        self.buffer, self.typed = self.buffer + self.typed, ""

    def key(self):
        key, self.buffer = self.buffer[0], self.buffer[1:]
        return key

    def flush(self, *_):
        self.buffer = ""

    def line(self, _, size):
        data, self.buffer = self.buffer[:size], self.buffer[size:]
        return data.encode()

    def patches(self):
        # A canonical POSIX terminal is readable only after a submitted line.
        stream = SimpleNamespace(isatty=lambda: True, fileno=lambda: 0)
        modules = dict(msvcrt=SimpleNamespace(kbhit=lambda: bool(self.buffer), getwch=self.key),
                       termios=SimpleNamespace(tcflush=self.flush, TCIFLUSH=0),
                       select=SimpleNamespace(select=lambda *_: ([0] if "\n" in self.buffer else [], [], [])))
        return (patch.object(op, "os", SimpleNamespace(name=self.name, read=self.line)),
                patch.object(op, "sys", SimpleNamespace(stdin=stream, stdout=stream)), patch.dict(sys.modules, modules))


class OperatorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = cb.recipe_plan()
        fixture_transport.Transport.setUpClass()

    def initial(self, directory, *, observe_only=False, board=None):
        data = declaration(directory, "digital-9254" if observe_only else "compat-9254-40")
        if observe_only:
            data["board"]["board"] = board or directory.name
            data["planned_actions"] = ["observe"]
            data["board"]["equipment"] = ["reader", "scope"]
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
                if "option" in profile:
                    values.update(pin_map_ref=profile["option"]["pin_map_ref"],
                                  medium_ref=profile["option"]["medium_ref"],
                                  idle_cs=profile["idle_levels"]["cs"], idle_sck=profile["idle_levels"]["sck"],
                                  option_setup=dict(reader_hex=profile["image"], pin_directions=profile["directions"],
                                                    pin_channels=profile["pins"], peak_current_ua=151234,
                                                    supply_limit_ua=175000, wait_electrical={}))
            return values
        with patch("test_campaign_equipment.readings", side_effect=observed):
            folder = export_samples(work.directory, scenario, work.bundle, admission, request, mode="recorded")
        authority = folder / "authority.json"
        if authority.exists():
            authority.write_text(c.encode(dict(c.read(authority), operator=work.auth["operator"])), encoding="utf-8")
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

    def check_approval(self, work, choice, commands, actions):
        def encoded(data):
            return json.dumps(data, sort_keys=True, separators=(",", ":")).encode()

        history = work.records()
        request = dict(event="request", tag=history[-2]["tag"], commands=commands,
                       workflow="operator", acquisition="equipment")
        if commands:
            request["transport"] = "serial"
        self.assertEqual(history[-1], request)
        expected = dict(bundle=work.auth["bundle"], operator=work.auth["operator"], actions=actions,
                        request=sha256(encoded(request)).hexdigest(),
                        through_admission=sha256(b"".join(encoded(row)+b"\n" for row in history[:-1])).hexdigest())
        self.assertEqual(c.read(work.directory / "permit-2.json"), expected)
        digest = sha256(encoded(expected)).hexdigest()
        self.assertEqual(choice.shown[0]["permit"], digest)
        self.assertEqual(c.read(work.directory / "operator-decision-2.json")["permit"], digest)

    def test_external_then_serial_and_reviewed_pause_resume(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work, clock = self.initial(root)
            self.assertEqual(work.status()["state"], "admission")
            with self.assertRaisesRegex(ValueError, "reviewed restoration"):
                work.run("pause")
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
            self.check_approval(work, choice, ["campaign", "86 53 2 CONFIRM"], ["observe"])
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

    def test_finish_requires_review_and_preserves_exclusions(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work, clock = self.initial(root, observe_only=True)
            status = work.status()
            self.assertEqual(status["scope"], [65, 84])
            self.assertIn("peer", status["missing_equipment"])
            self.assertEqual(status["connections"], c.read(root / DECLARATION)["wiring"])
            self.assertEqual(status["limits"], work.bundle["profile"]["limits"])
            work.run("admit")
            work.run("run", terminal=Decision(clock))
            self.collect(work, "admission")
            with self.assertRaisesRegex(ValueError, "independent review"):
                work.run("finish")
            claim, _ = cb.fixture_claim(root, work.bundle, work.auth)
            self.assertTrue(claim.is_file())
            work.run("review", reviewer="independent")
            manifest = dict(seal=work.auth["bundle"])
            with (patch.object(cb, "session_paths", return_value=(root, manifest, self.cases)),
                  patch.object(cb, "binding", return_value=(work.bundle, work.auth)), redirect_stdout(StringIO())):
                op.command(root, root, manifest["seal"], "finish")
            self.assertFalse(claim.exists())
            self.assertEqual(work.status()["state"], "closed")
            report = c.read(root / "case-84.json")
            self.assertEqual(report["profiles"][0]["proof"]["exclusions"], list(range(2, 9)))
            self.assertFalse(report["profiles"][0]["passed"])
            review = root / "operator-review-1.json"
            review.write_text(c.encode(dict(c.read(review), reviewer="substitute")), encoding="utf-8")
            self.assertEqual(work.status()["state"], "stopped")

    def reviewed_session(self, root, board=None):
        work, clock = self.initial(root, observe_only=True, board=board)
        work.run("admit")
        work.run("run", terminal=Decision(clock))
        self.collect(work, "admission")
        work.run("review", reviewer="independent")
        return work

    def finish(self, work, *others):
        root = work.directory
        manifest = dict(seal=work.auth["bundle"])
        sessions = {w.directory: (w.bundle, w.auth) for w in (work, *others)}
        with (patch.object(cb, "session_paths", return_value=(root, manifest, self.cases)),
              patch.object(cb, "binding", side_effect=lambda path, *_: sessions[path]),
              patch.object(cb, "issue_request", side_effect=AssertionError("redispatch")),
              patch.object(op, "serial_trial", side_effect=AssertionError("serial access")),
              redirect_stdout(StringIO()), redirect_stderr(StringIO())):
            op.command(root, root, manifest["seal"], "finish")

    def test_finish_resumes_at_every_publication_boundary(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work = self.reviewed_session(root)
            claim, owner = cb.fixture_claim(root, work.bundle, work.auth)
            aggregate = root / "campaign-review"
            scoped = [root / name for name in ("case-65.json", "case-84.json", "campaign-summary.json")]
            reports = [aggregate / f"case-{n}.json" for n in range(65, 86)]
            reports.append(aggregate / "campaign-summary.json")
            review = root / "review.json"

            def evidence():
                return {path.name: path.read_bytes() for pattern in ("request-*.json", "permit-*.json", "private.jsonl")
                        for path in root.glob(pattern)}

            original = evidence()
            replace, mkdir, unlink = Path.replace, Path.mkdir, Path.unlink

            def interrupt_rename(path, target):
                sync.assert_called_once()
                sync.reset_mock()
                if target == boundary:
                    self.assertEqual(path.parent, target.parent)
                    self.assertFalse(target.exists())
                    c.read(path)  # The complete report is visible only under its temporary name.
                    path.write_bytes(b"{")
                    raise OSError("interrupted publication")
                return replace(path, target)

            def interrupt_mkdir(path, *args, **kwargs):
                if path == boundary:
                    raise OSError("interrupted publication")
                return mkdir(path, *args, **kwargs)

            def interrupt_release(path, *args, **kwargs):
                if path == boundary:
                    raise OSError("interrupted publication")
                return unlink(path, *args, **kwargs)

            for boundary in (*scoped, aggregate, *reports, review, claim):
                with (patch.object(c.os, "fsync", wraps=c.os.fsync) as sync,
                      patch.object(Path, "replace", interrupt_rename), patch.object(Path, "mkdir", interrupt_mkdir),
                      patch.object(Path, "unlink", interrupt_release)):
                    with self.assertRaisesRegex(OSError, "interrupted publication"):
                        self.finish(work)
                    self.assertEqual(c.read(claim), owner)
                    self.assertEqual(review.exists(), boundary == claim)
                    self.assertEqual(work.status()["next_action"], "finish the reviewed session")
                    self.assertEqual(evidence(), original)

            self.finish(work)
            self.assertFalse(claim.exists())
            self.assertEqual(work.status()["state"], "closed")
            self.assertEqual(evidence(), original)
            for path in (*scoped, *reports, review):
                self.assertTrue(c.read(path))

    def hold_claim(self, work, *others):
        """Stop finish between the durable marker and the claim release."""
        claim, _ = cb.fixture_claim(work.directory, work.bundle, work.auth)
        unlink = Path.unlink

        def interrupt(path, *args, **kwargs):
            if path == claim:
                raise OSError("claim retained")
            return unlink(path, *args, **kwargs)

        with patch.object(Path, "unlink", interrupt), self.assertRaisesRegex(OSError, "claim retained"):
            self.finish(work, *others)
        return claim

    def test_finish_rebuilds_damaged_aggregate_before_release(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work = self.reviewed_session(root)
            claim = self.hold_claim(work)
            aggregate = root / "campaign-review"

            def reports():
                return {path.name: path.read_bytes() for path in aggregate.iterdir()}

            original, marker = reports(), (root / "review.json").read_bytes()
            self.assertEqual(len(original), 22)
            damages = {"folder deleted": lambda: shutil.rmtree(aggregate)}
            for name in ("case-65.json", "campaign-summary.json"):
                path = aggregate / name
                changed = c.encode(dict(c.read(path), complete=True)).encode()
                damages[name + " deleted"] = path.unlink
                damages[name + " cut"] = partial(path.write_bytes, original[name][:20])
                damages[name + " changed"] = partial(path.write_bytes, changed)
            for release in (False, True):
                for name, damage in damages.items():
                    with self.subTest(damage=name, release=release):
                        damage()
                        if release:
                            owner = claim.read_bytes()
                            self.finish(work)
                            self.assertFalse(claim.exists())
                            claim.write_bytes(owner)
                        else:
                            self.hold_claim(work)
                        self.assertEqual(reports(), original)
                        self.assertEqual((root / "review.json").read_bytes(), marker)

    def test_status_shows_stop_request_until_release(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work = self.reviewed_session(root)
            claim = self.hold_claim(work)
            stop = root / "serial-stop"
            stop.touch()
            for status in (work.status(), self.command_status(work)):
                self.assertEqual((status["state"], status["next_action"], status["recovery"]["reason"]),
                                 ("stopped", "isolate and retain records for independent recovery", "stop requested"))
            with self.assertRaisesRegex(ValueError, "operator stop requested"):
                self.finish(work)
            self.assertTrue(claim.is_file())
            stop.unlink()
            for status in (work.status(), self.command_status(work)):
                self.assertEqual((status["state"], status["next_action"], status["first_failure"]),
                                 ("complete", "finish the reviewed session", None))
            self.finish(work)
            stop.touch()  # Nothing is left to stop after the release.
            for status in (work.status(), self.command_status(work)):
                self.assertEqual((status["state"], status["recovery"]), ("closed", None))

    def test_stop_during_publication_keeps_the_claim(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work = self.reviewed_session(root)
            claim, owner = cb.fixture_claim(root, work.bundle, work.auth)
            stop = root / "serial-stop"
            publish = cb.publish_attended

            def interrupt(*args):
                publish(*args)
                stop.touch()

            with (patch.object(cb, "publish_attended", side_effect=interrupt),
                  self.assertRaisesRegex(ValueError, "operator stop requested")):
                self.finish(work)
            self.assertEqual(c.read(claim), owner)
            self.assertTrue((root / "review.json").exists())
            status = work.status()
            self.assertEqual((status["state"], status["recovery"]["reason"]), ("stopped", "stop requested"))
            stop.unlink()
            self.assertEqual(work.status()["next_action"], "finish the reviewed session")
            self.finish(work)
            self.assertFalse(claim.exists())
            self.assertEqual(work.status()["state"], "closed")

    def test_finish_rechecks_marker_and_claim_before_release(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work = self.reviewed_session(root)
            claim = self.hold_claim(work)
            owner = c.read(claim)
            review = root / "review.json"
            original = review.read_bytes()
            self.assertEqual(work.status()["next_action"], "finish the reviewed session")
            review.write_text(c.encode(dict(c.read(review), evidence="0"*64)), encoding="utf-8")
            self.assertEqual(work.status()["state"], "stopped")
            with self.assertRaises(ValueError):
                self.finish(work)
            self.assertEqual(c.read(claim), owner)
            review.write_bytes(original)
            other = dict(owner, session="other")
            claim.write_text(c.encode(other), encoding="utf-8")
            with self.assertRaises(ValueError):
                self.finish(work)
            self.assertEqual(c.read(claim), other)

    def test_finish_rejects_changed_or_truncated_reports(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "session"
            work = self.reviewed_session(root)
            claim, owner = cb.fixture_claim(root, work.bundle, work.auth)
            with patch.object(cb, "publish_attended", side_effect=OSError), self.assertRaises(OSError):
                self.finish(work)
            for name in ("case-65.json", "campaign-summary.json"):
                path = root / name
                original = path.read_bytes()
                for bad in (b"{}", original[:20]):
                    with self.subTest(report=name, bad=bad):
                        path.write_bytes(bad)
                        with self.assertRaisesRegex(ValueError, name):
                            self.finish(work)
                        self.assertEqual(path.read_bytes(), bad)
                        self.assertEqual(c.read(claim), owner)
                        self.assertFalse((root / "review.json").exists())
                path.write_bytes(original)
            self.finish(work)
            self.assertFalse(claim.exists())

    def test_finish_rebuilds_unclosed_aggregate_after_another_session(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "first"
            work = self.reviewed_session(root)
            aggregate = root / "campaign-review" / "case-65.json"
            publish = cb.publish_attended

            def interrupt(*args):
                publish(*args)
                raise OSError("before review")

            with patch.object(cb, "publish_attended", side_effect=interrupt), self.assertRaises(OSError):
                self.finish(work)
            self.assertEqual(len(c.read(aggregate)["profiles"]), 1)
            other = self.reviewed_session(root.parent / "second")
            self.finish(other)
            self.finish(work, other)
            self.assertEqual({row["seal"] for row in c.read(aggregate)["profiles"]},
                             {work.bundle["seal"], other.bundle["seal"]})
            self.assertEqual(work.status()["state"], "closed")

    def command_status(self, work):
        root = work.directory
        out = StringIO()
        with (patch.object(cb, "session_paths", return_value=(root, dict(seal=work.auth["bundle"]), self.cases)),
              patch.object(cb, "binding", return_value=(work.bundle, work.auth)),
              patch.object(cb, "check_prerequisites", return_value={}), redirect_stdout(out)):
            op.command(root, root, work.auth["bundle"], "status")
        return json.loads(out.getvalue())

    def test_closed_session_ignores_later_fixture_claims(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve() / "first"
            work = self.reviewed_session(root)
            self.finish(work)
            other = self.reviewed_session(root.parent / "second", board=root.name)
            claim, owner = cb.fixture_claim(other.directory, other.bundle, other.auth)
            self.assertEqual(c.read(claim), owner)
            self.assertEqual(other.auth["fixture_ref"], work.auth["fixture_ref"])
            for status in (work.status(), self.command_status(work)):
                self.assertEqual((status["state"], status["next_action"], status["blockers"]),
                                 ("closed", "review retained report", []))
            self.assertEqual(other.status()["state"], "complete")

            # A damaged claim or one in this session's own name proves no release.
            for bad in ("{", "[]", c.encode(dict(owner, session=1)), c.encode(dict(owner, session=root.name))):
                claim.write_text(bad, encoding="utf-8")
                for status in (work.status(), self.command_status(work)):
                    with self.subTest(bad=bad):
                        self.assertEqual(status["state"], "blocked")
                        self.assertEqual(len(status["blockers"]), 1)

            # An open session never becomes closed by losing its claim.
            claim.write_text(c.encode(dict(owner, session="third")), encoding="utf-8")
            for lost in (True, False):
                for status in (other.status(), self.command_status(other)):
                    with self.subTest(claim=lost):
                        self.assertEqual(status["state"], "stopped")
                        self.assertEqual(status["next_action"], "isolate and retain records for independent recovery")
                claim.unlink(missing_ok=True)

    def test_external_peer_observation_and_file_decision_integrity(self):
        for edit in (False, True):
            with self.subTest(edit=edit), tempfile.TemporaryDirectory() as temp:
                work, clock, peer = self.after_admission(Path(temp).resolve(), profile="digital-9254")
                root = work.directory
                c.write(root / "operator-admission.json", self.admission(work.bundle, 2, 53, ""))
                work.run("admit")
                choice = Decision(clock, delay=4.5)
                work.run("run", terminal=choice, factory=lambda _: self.fail("opened a port"))
                self.assertEqual(peer.tx, [])
                self.check_approval(work, choice, [], ["observe", "pins", "reset"])
                if edit:
                    # Still in the valid time range, but no longer the issued decision.
                    path = root / "operator-decision-2.json"
                    path.write_text(c.encode(dict(c.read(path), decision_ns=1)), encoding="utf-8")
                    self.assertEqual(work.status()["first_failure"], 2)
                    with self.assertRaises(ValueError):
                        work.run("measure")
                    continue
                self.collect(work, "peer")
                replay, _ = cb.attended_result(root, work.bundle, None, work.cases, offline=True)
                public = cb.reports_for([replay], work.cases, "compared")["case-84.json"]
                trial = public["profiles"][0]["trials"][0]
                self.assertEqual(trial["status"], "compared")
                self.assertEqual(trial["evidence"], c.digest(work.records()[-4:]))
                self.assertFalse(public["physical_credit"])
                self.assertNotIn("private-source", c.encode(public))
                self.assertEqual(work.records()[-2]["transcript"], [])

    def test_changed_draft_before_open_and_changed_fixture_during_decision(self):
        for fault in ("draft", "wiring", "prerequisite", "closure"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as temp:
                work, clock, peer = self.after_admission(Path(temp).resolve())
                root = work.directory
                if fault == "prerequisite":
                    prior = root.parent / "prior"
                    prior.mkdir()
                    evidence = dict(bundle=work.auth["bundle"], evidence="a"*64)
                    c.write(prior / "review.json", evidence)
                    signoff = prior / "case-72-review.json"
                    c.write(signoff, dict(evidence, reviewer="independent"))
                    work.auth["prerequisites"] = {"72": "prior"}
                    (root / "authorization.json").write_text(c.encode(work.auth), encoding="utf-8")
                work.run("admit")
                original = op.serial_trial

                def reopen(*args, **kwargs):
                    if fault == "draft":
                        path = root / "serial-admission.json"
                        row = c.read(path)
                        row["setup"]["rail_mv"] += 1
                        path.write_text(c.encode(row), encoding="utf-8")
                    return original(*args, **kwargs)

                def edit():
                    if fault == "wiring":
                        path = root / DECLARATION
                        row = c.read(path)
                        row["wiring"]["cs"]["connector"]["contact"] = "changed"
                        path.write_text(c.encode(row), encoding="utf-8")
                    elif fault == "prerequisite":
                        signoff.write_text(c.encode(dict(evidence, reviewer="replacement")), encoding="utf-8")

                choice = Decision(clock, on_answer=edit)
                if fault == "closure":
                    self.serial(work, peer, choice)
                    c.write(root / "review.json", {})
                else:
                    with patch.object(op, "serial_trial", side_effect=reopen), self.assertRaises(ValueError):
                        self.serial(work, peer, choice)
                    self.assertEqual(peer.tx, [] if fault == "draft" else [b"campaign\n"])
                    self.assertFalse((root / "request-2.json").exists())
                status = work.status()
                self.assertEqual(status["state"], "stopped")
                self.assertEqual(status["first_failure"], 2)
                self.assertTrue(status["recovery"]["reason"])
                if fault == "wiring":
                    out = StringIO()
                    manifest = dict(seal=work.auth["bundle"])
                    with (patch.object(cb, "session_paths", return_value=(root, manifest, self.cases)),
                          redirect_stdout(out)):
                        op.command(root, root, manifest["seal"], "status")
                    recovery = c.decode(out.getvalue())
                    self.assertTrue(recovery["blockers"])
                    self.assertEqual(recovery["completed"], [1])
                    self.assertEqual(recovery["outstanding"], [2])
                    self.assertEqual(recovery["first_failure"], 2)
                    self.assertFalse(recovery["permission_granted"])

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

    def test_manual_serial_rechecks_persisted_admission_before_confirmation(self):
        wire = fixture_transport.wire
        for change in (False, True):
            with self.subTest(change=change), tempfile.TemporaryDirectory() as temp:
                root, bundle, auth, peer, _ = fixture_transport.Transport().fixture(Path(temp).resolve())
                serial = wire.serial_trial
                claim, owner = cb.fixture_claim(root, bundle, auth)
                claim.parent.mkdir()
                c.write(claim, owner)
                issue = cb.issue_request

                def alter(*args):
                    issue(*args)
                    if change:
                        path = root / "private.jsonl"
                        records = list(cb.checked_records(path))
                        records[-1]["setup"]["rail_mv"] += 1
                        path.write_text("".join(c.encode(r)+"\n" for r in records), encoding="utf-8")

                args = ["--campaign", "attend", "--workspace", str(root), "--bundle", "synthetic-bundle",
                        "--bundle-digest", "a" * 64, "--live", "--port", "fake-endpoint"]
                with (patch.object(cb, "session_paths", return_value=(root, {}, self.cases)),
                      patch.object(cb, "binding", return_value=(bundle, auth)),
                      patch.object(cb, "issue_request", side_effect=alter),
                      patch.object(wire, "serial_trial", side_effect=lambda *a, **kw: serial(
                          *a, **kw, factory=lambda _: peer, clock=peer.clock, sleep=peer.clock.sleep)),
                      redirect_stdout(StringIO()), redirect_stderr(StringIO())):
                    self.assertEqual(main(args), int(change))
                    self.assertEqual(main(args), 1)
                self.assertEqual(peer.tx, [wire.SELECTOR] if change else [wire.SELECTOR, fixture_transport.CONFIRMATION])
                self.assertEqual((peer.opened, peer.closed), (1, 1))
                self.assertTrue((root / "request-2.json").is_file())
                self.assertEqual(c.read(claim), owner)
                last = list(c.import_records(root / "transport-2.jsonl"))[-1]
                self.assertEqual(last["event"], "stopped" if change else "captured")
                self.assertIs(last["possible_effect"], not change)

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
                if fault == "draft":
                    with self.assertRaises(FileExistsError):
                        restart.run("admit")
                    row["setup"]["rail_mv"] -= 1
                    path.write_text(c.encode(row), encoding="utf-8")
                    self.assertEqual(restart.status()["state"], "action-approval")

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

    def test_decision_with_the_default_clock(self):
        with tempfile.TemporaryDirectory() as temp:
            scripted, _ = self.initial(Path(temp).resolve() / "session")
            work = op.Workflow(scripted.directory, scripted.bundle, scripted.auth, self.cases)
            work.run("admit")
            choice = Decision(work.clock, delay=.4)
            work.run("run", terminal=choice)
            row = c.read(work.directory / "operator-decision-1.json")
            self.assertEqual(row["outcome"], "approved")
            self.assertGreaterEqual(row["decision_ns"] - row["displayed_ns"], 400_000_000)
            self.assertEqual(work.status()["state"], "measurement")

    def test_default_clock_advances_within_one_poll(self):
        for old in (True, False):
            with self.subTest(old=old), tempfile.TemporaryDirectory() as temp:
                scripted, _ = self.initial(Path(temp).resolve() / "session")
                clocks = fixture_transport.HostClocks()
                work = clocks.load(op).Workflow(scripted.directory, scripted.bundle, scripted.auth, self.cases,
                                                sleep=clocks.sleep, **(dict(clock=clocks.coarse) if old else {}))
                work.run("admit")
                choice = Decision(work.clock, delay=.4)
                if old:
                    with self.assertRaisesRegex(ValueError, "clock stalled"):
                        work.run("run", terminal=choice)
                else:
                    work.run("run", terminal=choice)
                self.assertEqual(work.status()["state"], "stopped" if old else "measurement")

    def test_prompt_and_keys_fit_the_terminal(self):
        cases = {"nt": {"y": "approved", "Y": "denied", "\r": "denied", " y": "denied"},
                 "posix": {"y\n": "approved", " y\t\n": "approved", "Y\n": "denied", "\n": "denied", "y": "expired",
                           # The first part of a long line looks like y.
                           " " * 63 + "yes\n": "denied", "y" + " " * 63 + "n\n": "denied"}}
        for name, keys in cases.items():
            for typed, outcome in keys.items():
                with self.subTest(name=name, typed=typed), tempfile.TemporaryDirectory() as temp:
                    work, clock = self.initial(Path(temp).resolve() / "session")
                    work.run("admit")
                    system, streams, modules = Console(name, clock, typed).patches()
                    out = StringIO()
                    with system, streams, modules, redirect_stdout(out):
                        if outcome == "approved":
                            work.run("run")
                        else:
                            with self.assertRaisesRegex(ValueError, "denied, expired"):
                                work.run("run")
                    self.assertEqual(c.read(work.directory / "operator-decision-1.json")["outcome"], outcome)
                    prompt = out.getvalue().splitlines()[1]
                    self.assertTrue(prompt.startswith("Press y to" if name == "nt" else "Type y and press Enter to"),
                                    prompt)

    def slow_replay(self, clock, seconds):
        evaluate = cb.attended_result

        def slow(*args, **kwargs):
            clock.now += seconds() if callable(seconds) else seconds
            return evaluate(*args, **kwargs)

        return patch.object(cb, "attended_result", side_effect=slow)

    def attempt(self, path, root):
        """The next request on the serial or the file path, and the call that runs it."""
        if path == "serial":
            work, clock, peer = self.after_admission(root)
            return work, clock, peer, partial(self.serial, work, peer)
        work, clock = self.initial(root / "session")
        return work, clock, None, lambda choice: work.run("run", terminal=choice)

    def test_reserve_covers_a_slower_replay_and_durable_records(self):
        # The answer comes 20 ms before the limit, so its own two records end after it.
        for first, second, record, completes in ((1.5, 3, .03, True), (.01, .01, .03, True),
                                                 (1.5, 4, .01, False), (.01, .01, .2, False)):
            for path in ("serial", "file"):
                with (self.subTest(path=path, first=first, second=second, record=record),
                      tempfile.TemporaryDirectory() as temp):
                    work, clock, peer, run = self.attempt(path, Path(temp).resolve())
                    n = work.status()["trial"]["request"]
                    work.run("admit")
                    replay = [first]
                    choice = Decision(clock, delay=lambda row: row["available_s"] - .02, skip=True,
                                      on_answer=lambda: replay.append(second))

                    def timed(_):
                        clock.now += record if len(replay) == 2 else 0

                    with self.slow_replay(clock, lambda: replay[-1]), patch.object(c.os, "fsync", side_effect=timed):
                        if completes:
                            run(choice)
                        else:
                            with self.assertRaises(ValueError):
                                run(choice)
                    root = work.directory
                    self.assertEqual(replay, [first, second])
                    self.assertEqual(c.read(root / f"operator-decision-{n}.json")["outcome"], "approved")
                    self.assertEqual(work.status()["state"], "measurement" if completes else "stopped")
                    if path == "serial":
                        self.assertEqual(len(peer.tx), 2 if completes else 1)
                    else:
                        self.assertEqual((root / "operator-issuance-1.json").exists(), completes)

    def test_file_issuance_stores_the_checked_time(self):
        for returned, result in ((59.999, 0), (60, 1), (60.001, 1)):
            with self.subTest(returned=returned), tempfile.TemporaryDirectory() as temp:
                work, clock = self.initial(Path(temp).resolve() / "session")
                root = work.directory
                work.run("admit")
                choice = Decision(clock)
                issue, stopping = cb.issue_request, work.stopping
                issued = False

                def slow_issue(*args):
                    nonlocal issued
                    issue(*args)
                    clock.now = choice.ready - choice.delay + returned
                    issued = True

                def slow_stop():
                    clock.now += .002 if issued else 0
                    return stopping()

                args = ["--campaign", "operator", "--workspace", str(root), "--bundle", "synthetic-bundle",
                        "--bundle-digest", "a" * 64, "--step", "run", "--live"]
                with (patch.object(cb, "session_paths", return_value=(root, {}, self.cases)),
                      patch.object(cb, "binding", return_value=(work.bundle, work.auth)),
                      patch.object(cb, "issue_request", side_effect=slow_issue),
                      patch.object(work, "stopping", side_effect=slow_stop),
                      patch.object(op, "Workflow", return_value=work), patch.object(op, "Terminal", return_value=choice),
                      redirect_stdout(StringIO()), redirect_stderr(StringIO())):
                    self.assertEqual(main(args), result)
                receipt = root / "operator-issuance-1.json"
                self.assertEqual(receipt.exists(), not result)
                if not result:
                    self.assertAlmostEqual(c.read(receipt)["issued_ns"] / 1e9, choice.ready - choice.delay + returned)
                self.assertEqual(work.status()["state"], "stopped" if result else "measurement")

    def test_available_time_excludes_the_replay_after_approval(self):
        for path, window in (("serial", 8), ("file", 60)):
            for late in (False, True):
                with self.subTest(path=path, late=late), tempfile.TemporaryDirectory() as temp:
                    work, clock, _, run = self.attempt(path, Path(temp).resolve())
                    n = work.status()["trial"]["request"]
                    work.run("admit")
                    choice = Decision(clock, delay=lambda row: row["available_s"] - .025, overrun=.06 if late else 0,
                                      skip=True)
                    with self.slow_replay(clock, 1.5):
                        if late:
                            with self.assertRaises(ValueError):
                                run(choice)
                        else:
                            run(choice)
                    # The serial window has already paid for the greeting.
                    shown = choice.shown[0]["available_s"]
                    self.assertTrue(window - 3.7 < shown <= window - 3.5, shown)
                    root = work.directory
                    row = c.read(root / f"operator-decision-{n}.json")
                    self.assertEqual(row["outcome"], "expired" if late else "approved")
                    self.assertEqual((root / f"request-{n}.json").exists(), not late)
                    # The recorded limit and the later issuance pass the replay.
                    self.assertEqual(work.status()["state"], "stopped" if late else "measurement")
                    if path == "file" and not late:
                        issued = c.read(root / "operator-issuance-1.json")["issued_ns"]
                        self.assertGreater(issued, row["deadline_ns"])
                        self.assertLess(issued, row["displayed_ns"] + window*10**9)

    def test_too_little_time_for_a_decision_uses_nothing_up(self):
        for path, seconds in (("serial", 2.3), ("file", 28.3)):
            with self.subTest(path=path), tempfile.TemporaryDirectory() as temp:
                work, clock, _, run = self.attempt(path, Path(temp).resolve())
                work.run("admit")
                before = {p.name: p.read_bytes() for p in work.directory.iterdir() if p.is_file()}
                choice = Decision(clock)
                with self.slow_replay(clock, seconds), self.assertRaisesRegex(ValueError, "too little time"):
                    run(choice)
                self.assertEqual(choice.shown, [])
                self.assertEqual({p.name: p.read_bytes() for p in work.directory.iterdir() if p.is_file()}, before)
                self.assertEqual(work.status()["state"], "action-approval")
                run(choice)
                self.assertEqual(work.status()["state"], "measurement")

    def test_guided_session_refuses_the_import_command(self):
        with tempfile.TemporaryDirectory() as temp:
            work, clock = self.initial(Path(temp).resolve() / "session", observe_only=True)
            root = work.directory
            work.run("admit")
            work.run("run", terminal=Decision(clock))
            args = ["--campaign", "equipment-import", "--workspace", str(root), "--request", "1"]
            run = work.run
            refused = []

            def import_first(step):
                # The import before collect has every export and would write the records.
                error = StringIO()
                with redirect_stderr(error), redirect_stdout(StringIO()):
                    self.assertEqual(main(args), 1)
                self.assertIn("--step status ", error.getvalue())
                self.assertFalse((root / "equipment-records-1.json").exists())
                refused.append(step)
                run(step)

            with patch.object(work, "run", side_effect=import_first):
                self.collect(work, "admission")
            self.assertEqual(refused, ["measure", "collect"])
            self.assertEqual(work.status()["completed"], [1])

    def test_intrusive_denial_and_incomplete_prerequisite(self):
        with tempfile.TemporaryDirectory() as temp:
            work, clock, _ = self.after_admission(Path(temp).resolve(), profile="digital-9254")
            c.write(work.directory / "operator-admission.json", self.admission(work.bundle, 2, 53, ""))
            work.run("admit")
            choice = Decision(clock, answer=False)
            error = StringIO()
            with (patch.object(cb, "session_paths", return_value=(work.directory, {}, self.cases)),
                  patch.object(cb, "binding", return_value=(work.bundle, work.auth)),
                  patch.object(op, "Workflow", return_value=work), patch.object(op, "Terminal", return_value=choice),
                  patch.object(op, "serial_trial", side_effect=AssertionError("opened a port")),
                  redirect_stderr(error), self.assertRaisesRegex(ValueError, "denied")):
                op.command(work.directory, work.directory, "reviewed", "run")
            stopped = c.decode(error.getvalue())
            self.assertEqual(stopped["recovery"]["reason"], "operator decision denied")
            self.assertFalse(stopped["permission_granted"])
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
                if fault == "cancel":
                    (root / "serial-stop").unlink()  # A stopped trial stays stopped without the file.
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
