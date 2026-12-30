"""Paired byte streams and a monotonic fake clock for the attended console."""

from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign as c
import campaign_bundle as cb
import campaign_transport as wire
from lan925x_hil import main
from campaign_fixture import DECLARATION, prepare
from test_campaign_fixture import declaration


EXERCISER = sys.argv.pop() if len(sys.argv) > 1 and Path(sys.argv[-1]).is_file() else None
CONFIRMATION = b"86 53 2 CONFIRM\n"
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


class Peer:
    def __init__(self, greeting, clock, directory, faults):
        self.greeting, self.clock, self.directory = greeting, clock, directory
        self.faults = faults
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
            self.rx.extend(self.greeting)
        else:
            assert data == CONFIRMATION
            assert c.read(self.directory / "request-2.json")["commands"] == ["campaign", data[:-1].decode()]
            if EXERCISER:
                subprocess.run([EXERCISER, "--campaign-select", data[:-1].decode()], check=True, timeout=5)
            if "crash-confirmation" in self.faults:
                raise SystemExit(7)
            if "short" in self.faults:
                return len(data) - 1
            self.rx.extend({
                "lost": b"", "partial": FIXTURE_RESPONSE[:-2], "oversized": b"a" * 1025,
            }.get(next(iter(self.faults), ""), FIXTURE_RESPONSE))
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

    def fixture(self, root, faults=(), permit=True):
        directory = root / "session"
        data = declaration(directory, "compat-9254-40")
        data["board"]["firmware"] = 86
        (directory / DECLARATION).write_text(c.encode(data), encoding="utf-8")
        prepare(directory)
        bundle = cb.prepared(directory, self.cases)
        auth = dict(c.authorization_template(bundle), bundle="reviewed", operator="test only")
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
        clock = Clock()
        peer = Peer(hello, clock, directory, faults)
        pending = directory / "pending-permit-2.json"
        signed = directory / "permit-2.json"
        original_issue = cb.issue_request

        def approve():
            if permit and pending.exists() and not signed.exists():
                c.write(signed, c.read(pending)["authorization"])
                if "changed-boot" in faults:
                    peer.rx.extend(peer.greeting.replace(b" 53 0", b" 54 0"))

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
                              factory=lambda _: peer, clock=clock, sleep=clock.sleep,
                              stopped=lambda: "cancel" in faults and len(peer.tx) == 2)

        clock.wake = approve
        return directory, bundle, auth, peer, invoke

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
            (directory / "serial-transcript-2.json").write_text("[]", encoding="utf-8")
            report, _ = cb.attended_result(directory, bundle, auth, self.cases)
            self.assertEqual(report["first_failure"], 2)

    def test_refusals_and_restart_boundaries(self):
        for fault, expected in (("permit", 1), ("stale", 1), ("seal", 1), ("no-greeting", 1), ("changed-boot", 1),
                                ("short", 2), ("late", 2), ("lost", 2), ("partial", 2),
                                ("oversized", 2), ("cancel", 2), ("cleanup", 2), ("late-close", 2), ("late-open", 0),
                                ("crash-selector", 1), ("crash-before-issuance", 1),
                                ("crash-after-issuance", 1), ("crash-confirmation", 2)):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work), {fault}, permit=fault != "permit")
                with self.assertRaises(SystemExit if fault.startswith("crash") else ValueError):
                    invoke()
                self.assertEqual(len(peer.tx), expected)
                self.assertEqual((peer.opened, peer.closed), (1, 1))
                self.assertLessEqual(peer.clock(), wire.OPEN + wire.CONFIRM + 15 + wire.CLOSE)
                issued = expected == 2 or fault == "crash-after-issuance"
                self.assertEqual((directory / "request-2.json").exists(), issued)
                self.assertTrue((directory.parent / "claim").exists())
                with self.assertRaises(ValueError):
                    invoke()
                self.assertEqual(peer.opened, 1)
                self.assertEqual(len(peer.tx), expected)
                if fault == "short":
                    rows = list(c.import_records(directory / "transport-2.jsonl"))
                    self.assertTrue(rows[-1]["possible_effect"])
                    self.assertEqual(rows[-1]["known_write_bytes"], len(CONFIRMATION) - 1)
                if fault in ("cleanup", "late-close"):
                    self.assertIn("cleanup-error", (directory / "transport-2.jsonl").read_text())

    def test_bad_preflight_and_equipment_open_nothing(self):
        for external in (True, False):
            with tempfile.TemporaryDirectory() as work:
                directory, _, _, peer, invoke = self.fixture(Path(work), set())
                draft = c.read(directory / "serial-admission.json")
                if external:
                    draft["tag"]["request"] = 1
                else:
                    draft["preflight"] = {}
                (directory / "serial-admission.json").write_text(c.encode(draft), encoding="utf-8")
                with self.assertRaises(ValueError):
                    invoke()
                self.assertEqual(peer.opened, 0)
                self.assertEqual(peer.tx, [])

    def test_cli_requires_explicit_live_and_verified_bundle(self):
        args = ["--campaign", "attend", "--workspace", "unused", "--bundle", "unused",
                "--bundle-digest", "0"*64, "--port", "fake-endpoint"]
        with patch.object(wire, "serial_trial") as transport, redirect_stderr(StringIO()), redirect_stdout(StringIO()):
            with self.assertRaises(SystemExit):
                main(args)
            self.assertEqual(main([*args, "--live"]), 1)
            transport.assert_not_called()


if __name__ == "__main__":
    unittest.main()
