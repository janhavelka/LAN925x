"""Paired byte streams and a monotonic fake clock for the attended console."""

from contextlib import redirect_stderr, redirect_stdout
from importlib.util import module_from_spec, spec_from_file_location
import inspect
from io import StringIO
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
import campaign_bundle as cb
import campaign_transport as wire
from lan925x_hil import main
from campaign_fixture import DECLARATION, prepare
from test_campaign_fixture import declaration


CAMPAIGN_APP = sys.argv.pop() if len(sys.argv) > 2 and Path(sys.argv[-2]).is_file() else None
EXERCISER = sys.argv.pop() if len(sys.argv) > 1 and Path(sys.argv[-1]).is_file() else None
CONFIRMATION = b"86 53 2 CONFIRM\n"
SDK_RETURN = b"I (0) main_task: Returned from app_main()\r\n"
RESULT = ("op=1 phase=3 code=1 offset=80 tx=27 rx=27 native=0 cleanup=0 late=0 effect=1 "
          "generationChanged=0 invalidTime=0 deadlineReached=0 open=0000000000")
FIXTURE_RESPONSE = f"SPI2 init=0 actual=40000 kHz\r\nrequest 2\r\n{RESULT}\r\n".encode()


class Clock:
    now = 0.
    wake = staticmethod(lambda: None)

    def __call__(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds
        self.wake()


class HostClocks:
    """The two Windows clocks before Python 3.13, moved only by controlled sleeps."""

    now = 1000.

    def sleep(self, seconds):
        self.now += seconds

    def coarse(self):
        return int(self.now * 64) / 64

    def fine(self):
        return round(self.now, 7)

    def load(self, module):
        """A copy of the module whose default arguments use these clocks."""
        spec = spec_from_file_location("timed_" + module.__name__, module.__file__)
        copy = module_from_spec(spec)
        with patch.object(time, "monotonic", self.coarse), patch.object(time, "perf_counter", self.fine):
            spec.loader.exec_module(copy)
        return copy


class Peer:
    def __init__(self, greeting, clock, directory, faults):
        self.greeting, self.clock, self.directory = greeting, clock, directory
        self.faults = faults
        self.response = None
        self.tx = []
        self.rx = bytearray()
        self.opened = self.closed = 0

    def open(self, until, cancel):
        self.opened += 1
        self.clock.now += .01
        if "late-open" in self.faults:
            self.clock.now = until

    def call(self, action, data, until, cancel):
        cancel()
        if action == "read":
            if "late" in self.faults and len(self.tx) == 2:
                self.clock.now = until
            data = bytes(self.rx[:7])
            del self.rx[:7]
            return data
        self.tx.append(data)
        if data == b"campaign\n":
            if "crash-selector" in self.faults:
                raise SystemExit(7)
            if "short-selector" in self.faults:
                return len(data) - 1
            self.rx.extend(self.greeting)
        else:
            record = c.read(self.directory / "request-2.json")
            if (data != CONFIRMATION or record["commands"] != ["campaign", data[:-1].decode()]
                    or record["transport"] != "serial"
                    or c.read(self.directory / "permit-2.json")["request"] != c.digest(record)):
                raise AssertionError("confirmation differs from durable approval")
            if "crash-confirmation" in self.faults:
                raise SystemExit(7)
            if "short" in self.faults:
                return len(data) - 1
            response = FIXTURE_RESPONSE
            if self.response is not None:
                response = self.response
            elif EXERCISER:
                reply = subprocess.check_output(
                    [EXERCISER, "--campaign-select", *(line[:-1].decode() for line in self.tx)], timeout=5)
                response = reply.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
                if response != FIXTURE_RESPONSE:
                    raise AssertionError("unexpected simulated firmware response")
            self.rx.extend({
                "lost": b"", "partial": response[:-2], "oversized": b"a" * 1025,
            }.get(next(iter(self.faults), ""), response))
        return len(data)

    def close(self, until, cancel):
        self.closed += 1
        if "cleanup" in self.faults:
            raise OSError("fake driver close error")
        if "late-close" in self.faults:
            self.clock.now = until
            return
        self.clock.now += .01


class Transport(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = cb.recipe_plan()

    def fixture(self, root, faults=frozenset(), permit=True, profile="compat-9254-40", equipment=False):
        directory = root / "session"
        data = declaration(directory, profile)
        data["board"]["firmware"] = 86
        (directory / DECLARATION).write_text(c.encode(data), encoding="utf-8")
        with patch.object(cb, "recipe_plan", return_value=self.cases):
            prepare(directory)
        bundle = cb.prepared(directory, self.cases)
        auth = dict(c.authorization_template(bundle), bundle="reviewed", operator="test only")
        c.write(directory / "authorization.json", auth)
        claim = root / "claim"
        owner = dict(bundle=auth["bundle"], session=directory.name, profile_seal=bundle["seal"])
        p = bundle["profile"]

        def admission(t, boot, greeting):
            setup = c.observation(p, bundle["requests"][0])
            setup["safety"]["permission"] = True
            return dict(event="admit", tag=dict(c.identity(bundle,t), boot=boot, generation=0),
                        setup=setup, preflight=t["preflight"], saved=c.saved_state(p,t), greeting=greeting)

        first = admission(bundle["requests"][0], 52, "")
        raw = directory / "private.jsonl"
        cb.records_to(raw, [first])
        request, prefix = cb.attended_result(directory, bundle, auth, self.cases, issue=True)
        c.write(directory / "permit-1.json", cb.permit_for(auth, bundle, request, prefix))
        cb.issue_request(directory, bundle, auth, claim, owner, request, prefix)
        self.assertEqual(request["commands"], [])
        for row in (request, dict(event="result", tag=first["tag"], elapsed_ms=1,
                                 observation=first["setup"], transcript=[]),
                    dict(event="restore", tag=first["tag"], isolated=True, before=first["saved"],
                         after=first["saved"], retired=True, owner_released=True)):
            wire.append_private(directory, row)
        draft = admission(bundle["requests"][1], None, None)
        c.write(directory / "serial-admission.json", draft)
        c.write(directory / "serial-endpoint.json",
                dict(endpoint="fake-endpoint", fixture_ref=auth["fixture_ref"], reset_lines_isolated=True))
        seal = "0"*64 if "seal" in faults else bundle["seal"]
        boot = 52 if "stale" in faults else 53
        hello = b"" if "no-greeting" in faults else f"campaign {seal} 86 {boot} 0\r\n".encode()
        if "firmware" in faults:
            hello = hello.replace(b" 86 ", b" 87 ")
        clock = Clock()
        peer = Peer(hello, clock, directory, faults)
        if "queued" in faults:
            peer.rx.extend(hello)
            peer.greeting = b""
        pending = directory / "pending-permit-2.json"
        signed = directory / "permit-2.json"
        original_issue = cb.issue_request

        def approve():
            if permit and pending.exists() and not signed.exists():
                c.write(signed, c.read(pending)["authorization"])
                if "oversleep" not in faults:
                    clock.wake = lambda: None
                if "changed-boot" in faults:
                    peer.rx.extend(peer.greeting.replace(b" 53 0", b" 54 0"))
                if "revoked" in faults:
                    (directory / "authorization.json").unlink()
                if "changed-endpoint" in faults:
                    (directory / "serial-endpoint.json").write_text("{}")
                if "isolation-type" in faults:
                    path = directory / "serial-endpoint.json"
                    path.write_text(c.encode(dict(c.read(path), reset_lines_isolated=1)), encoding="utf-8")
                if "wrong-permit" in faults:
                    signed.write_text(c.encode(c.read(directory / "permit-1.json")), encoding="utf-8")
                if "cancel-pending" in faults:
                    (directory / "serial-stop").touch()
            if "oversleep" in faults and len(peer.tx) == 2:
                clock.now += 120

        def crash_issue(*args, **kwargs):
            if "crash-after-issuance" in faults:
                original_issue(*args, **kwargs)
                raise SystemExit(7)
            raise SystemExit(7)

        def invoke():
            if faults.intersection({"crash-before-issuance", "crash-after-issuance"}):
                with patch.object(cb, "issue_request", side_effect=crash_issue):
                    return run()
            return run()

        def run():
            wire.serial_trial(directory, bundle, auth, self.cases, claim, owner, "fake-endpoint",
                              factory=lambda _: peer, clock=clock, sleep=clock.sleep, equipment=equipment,
                              stopped=None if faults.intersection({"cancel-pending", "stop"}) else
                              lambda: "cancel" in faults and len(peer.tx) == 2)

        clock.wake = approve
        return directory, bundle, auth, peer, invoke

    @unittest.skipUnless(CAMPAIGN_APP, "requires the host campaign application")
    def test_campaign_main_task_stays_parked(self):
        with tempfile.TemporaryDirectory() as work:
            directory, bundle, auth, peer, invoke = self.fixture(Path(work))

            def boot(command):
                raw = subprocess.check_output([CAMPAIGN_APP, bundle["seal"]], input=wire.SELECTOR + command, timeout=5)
                return raw.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")

            for refused in (b"86 54 2 CONFIRM\n", b""):
                with self.subTest(command=refused):
                    self.assertEqual(boot(refused), peer.greeting)
            greeting, peer.response = boot(CONFIRMATION).split(b"\n", 1)
            self.assertEqual(greeting + b"\n", peer.greeting)
            invoke()
            self.assertEqual(peer.response, FIXTURE_RESPONSE)
            trial = bundle["requests"][1]
            tag = c.read(directory / "request-2.json")["tag"]
            lines = c.read(directory / "serial-transcript-2.json")
            saved = c.saved_state(bundle["profile"], trial)
            wire.append_private(directory, dict(event="result", tag=tag, elapsed_ms=10, transcript=lines,
                                                observation=c.observation(bundle["profile"], trial)))
            wire.append_private(directory, dict(event="restore", tag=tag, isolated=True,
                                                before=saved, after=saved, retired=True, owner_released=True))
            report, _ = cb.attended_result(directory, bundle, auth, self.cases)
            self.assertEqual(report["rows"][1]["status"], "compared")

    def test_trailing_output_after_result_is_refused(self):
        for suffix in (SDK_RETURN, b"rst:0x1 (POWERON_RESET)\n", RESULT.encode() + b"\n", b"unknown\n"):
            with self.subTest(suffix=suffix), tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work))
                peer.response = FIXTURE_RESPONSE + suffix
                with self.assertRaises(ValueError):
                    invoke()
                self.assertFalse((directory / "serial-transcript-2.json").exists())
                self.assertEqual(list(c.import_records(directory / "transport-2.jsonl"))[-1]["event"], "stopped")

    def test_reset_result_precedes_generation_and_startup(self):
        reset = RESULT.replace("op=1", "op=8")
        startup = RESULT.replace("op=1", "op=3")
        for middle in (["generation 1"], [], ["restart"]):
            with self.subTest(middle=middle):
                clock = Clock()
                lines = ["request 2", reset, *middle, startup]
                peer = Peer(b"", clock, None, set())
                peer.rx.extend(("\n".join(lines)+"\n").encode())
                exchange = wire.Exchange(peer, clock, clock.sleep, lambda: False, lambda *a, **kw: None)
                trial = dict(action="Reset", request=2)
                if middle == ["generation 1"]:
                    self.assertEqual(exchange.response(.1, trial), lines)
                else:
                    with self.assertRaises(ValueError):
                        exchange.response(.1, trial)

    def test_last_read_covers_the_response_window(self):
        for arrival in (14.980, 14.986, 14.989, 14.990, 14.999):
            for tail in (b"\n", b"?", b"rst:0x1 (POWERON_RESET)\n"):
                with self.subTest(arrival=arrival, tail=tail), tempfile.TemporaryDirectory() as work:
                    directory, _, _, peer, invoke = self.fixture(Path(work))
                    peer.response = FIXTURE_RESPONSE[:-1] if tail == b"\n" else FIXTURE_RESPONSE
                    call = peer.call
                    start = last_read = None

                    def timed(action, data, until, cancel):
                        nonlocal start, last_read
                        if data == CONFIRMATION:
                            start = peer.clock()
                            peer.clock.now += .005
                        if action == "read" and start is not None:
                            previous = last_read
                            last_read = round(peer.clock() - start, 6)
                            if previous is not None and previous < arrival <= last_read:
                                if last_read == 15.:
                                    peer.clock.now += .049
                                return tail
                        return call(action, data, until, cancel)

                    peer.call = timed
                    if tail == b"\n":
                        invoke()
                        request = c.read(directory / "request-2.json")
                        lines = c.read(directory / "serial-transcript-2.json")
                        wire.check_capture(directory, request, lines, 15000)
                        if arrival == 14.999:
                            journal = directory / "transport-2.jsonl"
                            events = list(c.import_records(journal))
                            self.assertEqual(events[-3]["data"], "0a")
                            for event in events[-3:]:
                                event["monotonic_ns"] += 1_000_000
                            journal.write_text("".join(c.encode(r)+"\n" for r in events), encoding="utf-8")
                            with self.assertRaisesRegex(ValueError, "late serial reply"):
                                wire.check_capture(directory, request, lines, 15000)
                    else:
                        with self.assertRaises(ValueError):
                            invoke()
                        self.assertFalse((directory / "serial-transcript-2.json").exists())
                    self.assertEqual(last_read, 15.)
                    self.assertEqual(peer.closed, 1)

    def test_last_worker_reply_and_close_are_bounded(self):
        for stalled in (False, True):
            with self.subTest(stalled=stalled), tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work))
                peer.response = FIXTURE_RESPONSE
                call = peer.call
                start = None

                def timed(action, data, until, cancel):
                    nonlocal start
                    if data == CONFIRMATION:
                        start = peer.clock()
                        peer.clock.now += .005
                    if action == "read" and start is not None and round(peer.clock() - start, 6) >= 15:
                        self.assertAlmostEqual(until - start, 15.050)
                        if stalled:
                            peer.clock.now = until
                            raise TimeoutError("serial worker deadline")
                        peer.clock.now = until - .001
                    return call(action, data, until, cancel)

                peer.call = timed
                if stalled:
                    with self.assertRaises(ValueError):
                        invoke()
                else:
                    invoke()
                    wire.check_capture(directory, c.read(directory / "request-2.json"),
                                       c.read(directory / "serial-transcript-2.json"), 15000)
                self.assertEqual(peer.closed, 1)
                self.assertAlmostEqual(peer.clock() - start, 15.060 if stalled else 15.059)

    def test_fragmented_exchange_matches_parser_and_replay(self):
        with tempfile.TemporaryDirectory() as work:
            directory, bundle, auth, peer, invoke = self.fixture(Path(work), set())
            invoke()
            self.assertEqual(peer.tx, [b"campaign\n", CONFIRMATION])
            self.assertEqual((peer.opened, peer.closed), (1, 1))
            log = list(c.import_records(directory / "transport-2.jsonl"))
            self.assertEqual(b"".join(bytes.fromhex(r["data"]) for r in log if r["event"] == "read"),
                             peer.greeting + FIXTURE_RESPONSE)
            stamps = [r["monotonic_ns"] for r in log]
            self.assertEqual(stamps, sorted(stamps))
            trial = bundle["requests"][1]
            tag = c.read(directory / "request-2.json")["tag"]
            lines = c.read(directory / "serial-transcript-2.json")
            saved = c.saved_state(bundle["profile"], trial)
            wire.append_private(directory, dict(event="result", tag=tag, elapsed_ms=10,
                                                  observation=c.observation(bundle["profile"],trial),
                                                  transcript=lines))
            wire.append_private(directory, dict(event="restore", tag=tag, isolated=True,
                                                  before=saved, after=saved, retired=True, owner_released=True))
            report, _ = cb.attended_result(directory, bundle, auth, self.cases)
            self.assertEqual([r["status"] for r in report["rows"][:2]], ["compared", "compared"])
            self.assertFalse(report["physical_credit"])
            journal = directory / "transport-2.jsonl"
            original = journal.read_bytes()
            for change in ("raw", "stopped", "truncated", "missing", "extra", "greeting", "issued", "reply", "closed"):
                with self.subTest(change=change):
                    if change == "raw":
                        journal.write_bytes(original.replace(peer.greeting[7:14].hex().encode(), b"00" * 7, 1))
                    elif change == "stopped":
                        journal.write_bytes(original.replace(b'"captured"', b'"stopped"'))
                    elif change == "truncated":
                        journal.write_bytes(original[:original.rfind(b"\n", 0, -1) + 1])
                    elif change == "missing":
                        journal.unlink()
                    elif change == "extra":
                        journal.write_bytes(original + b"null\n")
                    else:
                        # Shift a whole suffix, preserving monotonic order.
                        events = [row["event"] for row in log]
                        if change == "greeting":
                            start = events.index("read")
                        elif change == "reply":
                            start = events.index("read", events.index("issued"))
                        else:
                            start = events.index(change)
                        rows = [c.encode(dict(row, monotonic_ns=row["monotonic_ns"] +
                                              (100_000_000_000 if i >= start else 0)))
                                for i, row in enumerate(log)]
                        journal.write_text("\n".join(rows) + "\n", encoding="utf-8")
                    report, _ = cb.attended_result(directory, bundle, auth, self.cases)
                    self.assertEqual(report["first_failure"], 2)
                    journal.write_bytes(original)
            (directory / "serial-transcript-2.json").write_text("[]", encoding="utf-8")
            report, _ = cb.attended_result(directory, bundle, auth, self.cases)
            self.assertEqual(report["first_failure"], 2)

    def test_equipment_requirement_survives_serial_capture(self):
        with tempfile.TemporaryDirectory() as work:
            directory, bundle, auth, peer, invoke = self.fixture(Path(work), equipment=True)
            invoke()
            request = c.read(directory / "request-2.json")
            self.assertEqual(request["acquisition"], "equipment")
            self.assertEqual(c.read(directory / "permit-2.json")["request"], c.digest(request))
            self.assertEqual(peer.tx, [wire.SELECTOR, CONFIRMATION])
            trial = bundle["requests"][1]
            tag = request["tag"]
            lines = c.read(directory / "serial-transcript-2.json")
            saved = c.saved_state(bundle["profile"], trial)
            wire.append_private(directory, dict(event="result", tag=tag, elapsed_ms=10, transcript=lines,
                                                observation=c.observation(bundle["profile"], trial)))
            wire.append_private(directory, dict(event="restore", tag=tag, isolated=True,
                                                before=saved, after=saved, retired=True, owner_released=True))
            report, _ = cb.attended_result(directory, bundle, auth, self.cases)
            self.assertEqual(report["first_failure"], 2)

    def test_equipment_import_requires_permit_and_matches_serial_capture(self):
        from test_campaign_equipment import export_samples

        with tempfile.TemporaryDirectory() as work:
            directory, bundle, auth, peer, invoke = self.fixture(Path(work).resolve(), equipment=True)
            invoke()
            admission, request = list(cb.checked_records(directory / "private.jsonl"))[-2:]
            export_samples(directory, "scope-probe", bundle, admission, request, mode="recorded")
            args = ["--campaign", "equipment-import", "--workspace", str(directory), "--request", "2"]
            permit = directory / "permit-2.json"
            original = permit.read_bytes()
            permit.unlink()
            with redirect_stderr(StringIO()), redirect_stdout(StringIO()):
                self.assertEqual(main(args), 1)
                self.assertFalse((directory / "equipment-records-2.json").exists())
                permit.write_bytes(original)
                self.assertEqual(main(args), 0)
            result, restored = c.read(directory / "equipment-records-2.json")
            self.assertEqual(result["transcript"], c.read(directory / "serial-transcript-2.json"))
            wire.append_private(directory, result)
            wire.append_private(directory, restored)
            report, _ = cb.attended_result(directory, bundle, auth, self.cases)
            self.assertEqual(report["rows"][1]["status"], "compared")
            self.assertFalse(report["physical_credit"])
            self.assertEqual(peer.tx, [wire.SELECTOR, CONFIRMATION])

    def test_offline_copy_cannot_drop_equipment_from_an_approved_request(self):
        with tempfile.TemporaryDirectory() as work:
            directory, bundle, auth, _, _ = self.fixture(Path(work))
            request = c.read(directory / "request-1.json")
            permit = directory / "permit-1.json"
            original = c.read(permit)
            # Retain the equipment permit but supply a stripped journal,
            # request and result with no acquisition marker or exports.
            approved = cb.permit_for(auth, bundle, dict(request, acquisition="equipment"),
                                     original["through_admission"])
            permit.write_text(c.encode(approved), encoding="utf-8")
            with redirect_stderr(StringIO()):
                self.assertEqual(main(["--campaign", "replay", "--workspace", str(directory)]), 1)
            report = c.read(directory / "summary.json")
            self.assertEqual(report["first_failure"], 1)
            self.assertEqual(report["rows"][1]["status"], "stopped")
            self.assertEqual(report["proof"]["66"]["exclusions"], [])

    def test_file_equipment_import_requires_matching_console_lines(self):
        from test_campaign_equipment import export_samples

        with tempfile.TemporaryDirectory() as work:
            directory, bundle, auth, peer, _ = self.fixture(Path(work).resolve())
            admission = c.read(directory / "serial-admission.json")
            admission["tag"]["boot"] = 53
            admission["greeting"] = peer.greeting.decode("ascii").strip()
            wire.append_private(directory, admission)
            request, prefix = cb.attended_result(directory, bundle, auth, self.cases, issue=True)
            request["acquisition"] = "equipment"
            c.write(directory / "permit-2.json", cb.permit_for(auth, bundle, request, prefix))
            c.write(directory / "request-2.json", request)
            wire.append_private(directory, request)
            folder = export_samples(directory, "scope-probe", bundle, admission, request, mode="recorded")
            args = ["--campaign", "equipment-import", "--workspace", str(directory), "--request", "2"]
            lines = (peer.greeting + FIXTURE_RESPONSE).decode("ascii").splitlines()
            console = folder / "console.json"
            with redirect_stderr(StringIO()), redirect_stdout(StringIO()):
                self.assertEqual(main(args), 1)
                c.write(console, lines[:-1])
                self.assertEqual(main(args), 1)
                console.write_text(c.encode(lines), encoding="utf-8")
                self.assertEqual(main(args), 0)
            self.assertEqual(c.read(directory / "equipment-records-2.json")[0]["transcript"], lines)
            self.assertEqual(peer.opened, 0)

    def test_lost_reply_cannot_be_replayed_as_file_issuance(self):
        with tempfile.TemporaryDirectory() as work:
            directory, bundle, auth, peer, invoke = self.fixture(Path(work), {"lost"})
            with self.assertRaises(ValueError):
                invoke()
            trial = bundle["requests"][1]
            tag = c.read(directory / "request-2.json")["tag"]
            lines = (peer.greeting + FIXTURE_RESPONSE).decode("ascii").splitlines()
            saved = c.saved_state(bundle["profile"], trial)
            wire.append_private(directory, dict(event="result", tag=tag, elapsed_ms=10, transcript=lines,
                                                observation=c.observation(bundle["profile"], trial)))
            wire.append_private(directory, dict(event="restore", tag=tag, isolated=True,
                                                before=saved, after=saved, retired=True, owner_released=True))
            c.write(directory / "serial-transcript-2.json", lines)
            for missing in (False, True):
                if missing:
                    for name in ("transport-2.jsonl", "serial-transcript-2.json", "pending-permit-2.json"):
                        (directory / name).unlink()
                report, _ = cb.attended_result(directory, bundle, auth, self.cases)
                self.assertEqual(report["first_failure"], 2)
            with redirect_stderr(StringIO()):
                self.assertEqual(main(["--campaign", "replay", "--workspace", str(directory)]), 1)
            self.assertEqual(c.read(directory / "summary.json")["first_failure"], 2)
            self.assertEqual(peer.tx, [wire.SELECTOR, CONFIRMATION])

    def test_issuance_must_survive_until_confirmation(self):
        with tempfile.TemporaryDirectory() as work:
            directory, _, _, peer, invoke = self.fixture(Path(work))
            append = wire.append_private

            def lose_issuance(path, row):
                append(path, row)
                if row["event"] == "request":
                    (path / "request-2.json").unlink()

            with patch.object(wire, "append_private", side_effect=lose_issuance), self.assertRaises(ValueError):
                invoke()
            with self.assertRaises(ValueError):
                invoke()
            self.assertEqual((peer.opened, peer.tx, peer.closed), (1, [wire.SELECTOR], 1))

    def test_refusals_and_restart_boundaries(self):
        for fault, expected in (("permit", 1), ("stale", 1), ("seal", 1), ("no-greeting", 1), ("changed-boot", 1),
                                ("wrong-permit", 1), ("firmware", 1), ("isolation-type", 1),
                                ("queued", 0), ("revoked", 1), ("changed-endpoint", 1), ("oversleep", 2),
                                ("short-selector", 1), ("cancel-pending", 1),
                                ("short", 2), ("late", 2), ("lost", 2), ("partial", 2),
                                ("oversized", 2), ("cancel", 2), ("cleanup", 2), ("late-close", 2), ("late-open", 0),
                                ("crash-selector", 1), ("crash-before-issuance", 1),
                                ("crash-after-issuance", 1), ("crash-confirmation", 2)):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work), {fault}, permit=fault != "permit")
                with self.assertRaises(SystemExit if fault.startswith("crash") else ValueError):
                    invoke()
                self.assertEqual(peer.tx, [wire.SELECTOR, CONFIRMATION][:expected])
                self.assertEqual((peer.opened, peer.closed), (1, 1))
                if fault != "oversleep":
                    self.assertLessEqual(peer.clock(), wire.OPEN + wire.CONFIRM + 15 + wire.CLOSE)
                if expected == 1:
                    self.assertLessEqual(peer.clock(), .01 + wire.CONFIRM + wire.CLOSE)
                self.assertFalse((directory / "serial-transcript-2.json").exists())
                issued = expected == 2 or fault == "crash-after-issuance"
                self.assertEqual((directory / "request-2.json").exists(), issued)
                self.assertTrue((directory.parent / "claim").exists())
                with self.assertRaises(ValueError):
                    invoke()
                self.assertEqual(peer.opened, 1)
                self.assertEqual(len(peer.tx), expected)
                rows = list(c.import_records(directory / "transport-2.jsonl"))
                self.assertEqual(rows[-1]["possible_effect"], expected == 2)
                if fault == "short":
                    self.assertEqual(rows[-1]["known_write_bytes"], len(CONFIRMATION) - 1)
                if fault in ("partial", "late"):
                    raw = b"".join(bytes.fromhex(r["data"]) for r in rows if r["event"] == "read")
                    self.assertEqual(raw, peer.greeting + (FIXTURE_RESPONSE[:-2] if fault == "partial"
                                                            else FIXTURE_RESPONSE[:7]))
                if fault in ("cleanup", "late-close"):
                    self.assertIn("cleanup-error", (directory / "transport-2.jsonl").read_text())

    def test_bad_preflight_and_equipment_open_nothing(self):
        with tempfile.TemporaryDirectory() as work:
            _, bundle, _, peer, invoke = self.fixture(Path(work), profile="digital-9254")
            self.assertEqual(bundle["requests"][1]["send"], [])
            with self.assertRaisesRegex(ValueError, "equipment trial"):
                invoke()
            self.assertEqual((peer.opened, peer.tx), (0, []))
        for fault in ("external", "preflight", "wrong-claim", "permit", "stop", "endpoint", "isolation"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work), {fault})
                draft = c.read(directory / "serial-admission.json")
                if fault == "external":
                    draft["tag"]["request"] = 1
                elif fault == "preflight":
                    draft["preflight"] = {}
                elif fault == "wrong-claim":
                    path = directory.parent / "claim"
                    path.write_text(c.encode(dict(c.read(path), session="another")), encoding="utf-8")
                elif fault == "permit":
                    c.write(directory / "permit-2.json", c.read(directory / "permit-1.json"))
                elif fault == "stop":
                    (directory / "serial-stop").touch()
                else:
                    path = directory / "serial-endpoint.json"
                    changed = dict(endpoint="other") if fault == "endpoint" else dict(reset_lines_isolated=1)
                    path.write_text(c.encode(dict(c.read(path), **changed)), encoding="utf-8")
                (directory / "serial-admission.json").write_text(c.encode(draft), encoding="utf-8")
                with self.assertRaises(ValueError):
                    invoke()
                self.assertEqual(peer.opened, 0)
                self.assertEqual(peer.tx, [])
                self.assertFalse((directory / "transport-2.jsonl").exists())

    def test_cli_requires_explicit_live_and_verified_bundle(self):
        args = ["--campaign", "attend", "--workspace", "unused", "--bundle", "unused",
                "--bundle-digest", "0"*64, "--port", "fake-endpoint"]
        with patch.object(wire, "serial_trial") as transport, redirect_stderr(StringIO()), redirect_stdout(StringIO()):
            with self.assertRaises(SystemExit):
                main(args)
            self.assertEqual(main([*args, "--live"]), 1)
            transport.assert_not_called()

    def test_wait_with_the_default_clock(self):
        clock = inspect.signature(wire.serial_trial).parameters["clock"].default
        exchange = wire.Exchange(None, clock, time.sleep, lambda: False, None)
        for _ in range(40):
            exchange.pause(clock() + 60)

    def test_default_clock_advances_within_one_poll(self):
        clocks = HostClocks()
        timed = clocks.load(wire)

        def wait(clock):
            exchange = timed.Exchange(None, clock, clocks.sleep, lambda: False, None)
            for _ in range(40):
                exchange.pause(clock() + 60)

        with self.assertRaisesRegex(ValueError, "clock stalled"):
            wait(clocks.coarse)
        wait(inspect.signature(timed.serial_trial).parameters["clock"].default)

    def test_spawned_worker_shares_the_deadline_clock(self):
        # The child imports this instead of pySerial and returns its own clock.
        module = ("import time\n"
                  "class Serial:\n"
                  "    is_open = False\n"
                  "    def __init__(self, **options): pass\n"
                  "    def open(self): self.is_open = True\n"
                  "    def read(self, size): return repr(time.perf_counter()).encode()\n"
                  "    def close(self): self.is_open = False\n")
        clock = inspect.signature(wire.serial_trial).parameters["clock"].default
        with tempfile.TemporaryDirectory() as work:
            Path(work, "serial.py").write_text(module, encoding="utf-8")
            with patch.object(sys, "path", [work, *sys.path]):
                stream = wire.SerialEndpoint("fake-endpoint")
                try:
                    stream.open(clock() + 60, lambda: None)
                    before = clock()
                    child = float(stream.call("read", None, clock() + 60, lambda: None))
                    self.assertLessEqual(before, child)
                    self.assertLessEqual(child, clock())
                    # A deadline that has passed here has also passed there.
                    stream.commands.send(("read", None, clock()))
                    with self.assertRaisesRegex(OSError, "TimeoutError"):
                        stream.reply("read", clock() + 60, lambda: None)
                finally:
                    stream.close(clock() + 60, lambda: None)

    def test_replay_time_is_reserved_from_the_approval(self):
        # Two replays of 1.5 s and the allowance leave 4.5 s for a separate
        # permit. A third replay runs after it, before the confirmation.
        for replay, published, sent in ((1.5, 4.4, 2), (1.5, 4.6, 1), (2.3, 0, 0)):
            with self.subTest(replay=replay, published=published), tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work))
                evaluate, approve = cb.attended_result, peer.clock.wake

                def slow(*args, **kwargs):
                    peer.clock.now += replay
                    return evaluate(*args, **kwargs)

                def publish():
                    if peer.clock() >= started + published:
                        approve()

                call = peer.call

                def timed(action, data, until, cancel):
                    nonlocal started
                    if data == wire.SELECTOR:
                        started = peer.clock()
                    return call(action, data, until, cancel)

                started = float("inf")
                peer.call, peer.clock.wake = timed, publish
                with patch.object(cb, "attended_result", side_effect=slow):
                    if sent == 2:
                        invoke()
                    else:
                        with self.assertRaisesRegex(ValueError, "stopped" if sent else "too little time"):
                            invoke()
                self.assertEqual(peer.tx, [wire.SELECTOR, CONFIRMATION][:sent])
                if sent == 1:
                    self.assertAlmostEqual(peer.clock(), started + 4.5 + .01)
                if not sent:
                    # Nothing is used up. The same admission can run once the replay is faster.
                    self.assertEqual(peer.opened, 0)
                    self.assertFalse((directory / "transport-2.jsonl").exists())
                    published = 0
                    invoke()
                    self.assertEqual(peer.tx, [wire.SELECTOR, CONFIRMATION])

    def test_permit_found_after_a_late_wake_is_refused(self):
        # The permit appears during one long wait. Only the time when the
        # runner wakes and finds it differs.
        for wake, sent in ((-.001, 2), (0, 1), (.001, 1), (.101, 1)):
            with self.subTest(wake=wake), tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work))
                evaluate, approve, call = cb.attended_result, peer.clock.wake, peer.call
                limit = float("inf")

                def slow(*args, **kwargs):
                    peer.clock.now += 1.5
                    return evaluate(*args, **kwargs)

                def limited(action, data, until, cancel):
                    nonlocal limit
                    limit = until
                    return call(action, data, until, cancel)

                def publish():
                    if (directory / "pending-permit-2.json").exists():
                        peer.clock.now = limit + wake
                        approve()

                peer.call, peer.clock.wake = limited, publish
                with patch.object(cb, "attended_result", side_effect=slow):
                    if sent == 2:
                        invoke()
                    else:
                        with self.assertRaisesRegex(ValueError, "stopped"):
                            invoke()
                self.assertTrue((directory / "permit-2.json").exists())
                self.assertEqual(peer.tx, [wire.SELECTOR, CONFIRMATION][:sent])
                self.assertEqual((peer.opened, peer.closed), (1, 1))
                self.assertEqual((directory / "request-2.json").exists(), sent == 2)
                events = [row["event"] for row in c.import_records(directory / "transport-2.jsonl")]
                self.assertEqual(events[-1], "captured" if sent == 2 else "stopped")
                self.assertEqual("issued" in events, sent == 2)

    def test_pending_permit_shows_its_limit_to_another_process(self):
        seen = []
        for replay in (.5, 1.5):
            with self.subTest(replay=replay), tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work))
                evaluate, approve = cb.attended_result, peer.clock.wake
                pending = directory / "pending-permit-2.json"
                found = None

                def slow(*args, **kwargs):
                    peer.clock.now += replay
                    return evaluate(*args, **kwargs)

                def publish():
                    # Use nearly all the time shown. approve() reads only the authorization.
                    nonlocal found
                    if pending.exists() and found is None:
                        found = peer.clock()
                        peer.clock.now = (c.read(pending)["deadline_ns"] - 20_000_000) / 1e9
                        approve()

                peer.clock.wake = publish
                with patch.object(cb, "attended_result", side_effect=slow):
                    invoke()
                self.assertEqual(peer.tx, [wire.SELECTOR, CONFIRMATION])
                row = c.read(pending)
                selector = next(event["monotonic_ns"] for event in c.import_records(directory / "transport-2.jsonl")
                                if event["event"] == "write")
                self.assertEqual(row["file"], "permit-2.json")
                self.assertAlmostEqual((row["deadline_ns"] - selector) / 1e9, 7.5 - 2*replay)
                self.assertAlmostEqual(row["available_s"], row["deadline_ns"] / 1e9 - (found - wire.POLL))
                self.assertEqual(row["authorization"], c.read(directory / "permit-2.json"))
                seen.append(row["authorization"])
        # The timing stays outside the approved object and its digest.
        self.assertEqual(seen[0], seen[1])
        self.assertEqual(seen[0].keys(), {"bundle", "operator", "actions", "request", "through_admission"})
        before = time.perf_counter_ns()
        other = subprocess.check_output([sys.executable, "-I", "-c", "import time; print(time.perf_counter_ns())"],
                                        timeout=30)
        self.assertTrue(before <= int(other) <= time.perf_counter_ns())

    def test_worker_deadline_and_native_cleanup(self):
        events = []

        class FakeSerial:
            is_open = False

            def __init__(self, **options):
                events.append(("init", options))

            def open(self):
                events.append(("open", self.port, self.rts, self.dtr))
                self.is_open = True

            def write(self, data):
                events.append(("write", data, self.write_timeout))
                raise OSError(5, "private endpoint")

            def close(self):
                events.append(("close",))
                raise OSError(6, "private cleanup")

        for expired in (True, False):
            requests = [("open", None, 1 if expired else 2)]
            if not expired:
                requests.append(("write", wire.SELECTOR, 2))
            requests.append(("close", None, 3))
            replies = []
            with patch.dict(sys.modules, {"serial": SimpleNamespace(Serial=FakeSerial)}), \
                    patch.object(wire.time, "perf_counter", return_value=1):
                wire.serial_worker("fake", SimpleNamespace(recv=iter(requests).__next__),
                                   SimpleNamespace(send=replies.append))
            if expired:
                self.assertEqual(events, [])
                self.assertEqual(replies, [("open", "error", "TimeoutError"), ("close", "ok", None)])
            else:
                self.assertEqual(events, [
                    ("init", dict(port=None, baudrate=115200, timeout=0, write_timeout=0,
                                  xonxoff=False, rtscts=False, dsrdtr=False, exclusive=True)),
                    ("open", "fake", False, False), ("write", wire.SELECTOR, 1), ("close",)])
                self.assertEqual(replies, [("open", "ok", None), ("write", "error", "OSError errno=5"),
                                           ("close", "error", "OSError errno=6")])


if __name__ == "__main__":
    unittest.main()
