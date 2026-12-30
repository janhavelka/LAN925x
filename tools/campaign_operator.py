"""Guide one admitted request at a time through the existing campaign gates."""

import os
import sys
import time

import campaign as c
import campaign_bundle as cb
from campaign_capture import transcript
from campaign_equipment import contract, evidence, export_reader, import_trial
from campaign_transport import CONFIRM, append_private, check_capture, serial_trial


FILE_DECISION_S = 60
POLL_S = .01


def check_decision(directory, auth, request, permit):
    number = request["tag"]["request"]
    c.require(not (directory / f"operator-stop-{number}.json").exists(), "operator trial stopped")
    row = c.read(directory / f"operator-decision-{number}.json")
    c.keys(row, ("fixture", "boot", "permit", "preparation", "outcome", "displayed_ns", "decision_ns", "deadline_ns"),
           "missing operator decision")
    times = (row["displayed_ns"], row["decision_ns"], row["deadline_ns"])
    limit = CONFIRM if request.get("transport") == "serial" else FILE_DECISION_S
    c.require(row["fixture"] == auth["fixture_ref"] and c.encode(row["boot"]) == c.encode(request["tag"]["boot"])
              and row["permit"] == c.digest(permit) and row["outcome"] == "approved"
              and all(type(value) is int for value in times) and 0 <= times[0] <= times[1] < times[2]
              and times[2] - times[0] <= limit * 1_000_000_000 + 1,
              "wrong or expired operator decision")
    prepared = c.read(directory / f"operator-admission-{number}.json")
    c.require(row["preparation"] == c.digest(prepared) and prepared["authorization"] == c.digest(auth)
              and prepared["next_request"] == number and prepared["profile"] == request["tag"]["seal"]
              and prepared["fixture"] == auth["fixture_ref"] and prepared["bundle"] == auth["bundle"],
              "changed operator preparation")
    cb.check_paused(directory, number, {k: v for k, v in prepared.items() if k not in ("endpoint", "admission")})
    review = prepared["review"]
    c.require((review is None) == (number == 1), "missing prior boundary review")
    if review is not None:
        prior = c.read(directory / f"operator-review-{review['request']}.json")
        c.require(c.digest(prior) == review["sha256"] and prior["evidence"] == prepared["evidence"]
                  and independent(prior["reviewer"], auth["operator"]), "changed independent boundary review")
    return c.digest(row)


class Terminal:
    """Poll a real terminal only after displaying this request's challenge."""

    def __init__(self):
        c.require(sys.stdin.isatty(), "operator approval requires an interactive terminal")

    def begin(self, challenge):
        if os.name == "nt":
            import msvcrt
            # Refuse a continuously preloaded keyboard buffer.
            for _ in range(256):
                if not msvcrt.kbhit():
                    break
                msvcrt.getwch()
            c.require(not msvcrt.kbhit(), "operator input was queued")
        else:
            import termios
            termios.tcflush(sys.stdin.fileno(), termios.TCIFLUSH)
        print(c.encode(challenge), flush=True)
        print("Enter y to approve this request or n to deny it.", flush=True)

    def poll(self):
        if os.name == "nt":
            import msvcrt
            if not msvcrt.kbhit():
                return None
            value = msvcrt.getwch()
            if value == "\x03":
                raise KeyboardInterrupt
        else:
            import select
            if not select.select([sys.stdin], [], [], 0)[0]:
                return None
            value = os.read(sys.stdin.fileno(), 64).decode("ascii", errors="replace").strip()
        return value == "y"


class Workflow:
    def __init__(self, directory, bundle, auth, cases, *, clock=time.monotonic, sleep=time.sleep):
        self.directory, self.bundle, self.auth, self.cases = directory, bundle, auth, cases
        self.clock, self.sleep = clock, sleep
        self.raw = directory / "private.jsonl"

    def records(self):
        return list(cb.checked_records(self.raw)) if self.raw.exists() else []

    def state(self):
        try:
            records = self.records()
            invalid = not all(isinstance(row, dict) for row in records)
        except (OSError, ValueError, TypeError):
            records, invalid = [], True
        summary, _ = cb.attended_result(self.directory, self.bundle, self.auth, self.cases)
        compared = [row["request"] for row in summary["rows"] if row["status"] == "compared"]
        trial = next((t for t in self.bundle["requests"] if not t.get("blocked") and
                      t["request"] not in compared), None)
        tail = records[len(compared)*4:]
        state = "ready"
        failure = None
        outstanding = []
        if trial is None:
            state = "complete" if not tail else "stopped"
        else:
            number = trial["request"]
            issued = self.directory / f"request-{number}.json"
            journal = self.directory / f"transport-{number}.jsonl"
            decision = self.directory / f"operator-decision-{number}.json"
            refused = self.directory / f"operator-stop-{number}.json"
            files = {path.name for path in self.directory.iterdir()}
            outstanding = [n for n in range(number, len(self.bundle["requests"])+1)
                           if any(name in files for name in
                                  (f"request-{n}.json", f"transport-{n}.jsonl", f"operator-decision-{n}.json",
                                   f"permit-{n}.json", f"operator-measurement-{n}.json", f"operator-stop-{n}.json"))]
            if invalid or tail or outstanding or refused.exists():
                state = "stopped"
                failure = number
                if (not invalid and len(tail) == 2 and tail[0].get("event") == "admit" and tail[1].get("event") == "request"
                        and tail[1].get("workflow") == "operator"
                        and outstanding == [number] and not refused.exists() and issued.is_file() and decision.is_file()):
                    request = tail[1]
                    try:
                        c.require(tail[0]["tag"]["request"] == number and tail[0]["tag"] == request["tag"],
                                  "changed issued admission")
                        prefix = history_digest(records[:-1])
                        c.require(c.encode(c.read(issued)) == c.encode(request), "changed issuance")
                        cb.check_permit(self.directory, self.auth, self.bundle, number, request, prefix)
                        if request.get("transport") == "serial" or journal.exists():
                            lines = c.read(self.directory / f"serial-transcript-{number}.json")
                            check_capture(self.directory, request, lines, self.bundle["profile"]["limits"]["wait_ms"])
                    except (OSError, ValueError, KeyError, TypeError, IndexError):
                        pass  # Keep a disputed request stopped.
                    else:
                        recorded = self.directory / f"operator-measurement-{number}.json"
                        snapshot = self.directory / f"operator-supervisor-{number}.json"
                        if recorded.is_file() == snapshot.is_file():
                            state, failure = ("restoration" if recorded.exists() else "measurement"), None
        return state, trial, records, compared, failure, outstanding

    def boundary(self, records, compared, *, reviewer=None):
        if not compared:
            c.require(reviewer is None, "no completed trial to review")
            return
        ordinal = compared[-1]
        path = self.directory / f"operator-review-{ordinal}.json"
        basis = dict(fixture=self.auth["fixture_ref"], profile=self.bundle["seal"], bundle=self.auth["bundle"],
                     request=ordinal, evidence=history_digest(records))
        if reviewer is not None:
            c.require(independent(reviewer, self.auth["operator"]), "operator and reviewer must be distinct")
            signed = dict(basis, reviewer=reviewer.strip())
            c.write(path, signed, durable=True)
        else:
            c.require(path.is_file(), "waiting for independent review of the restored boundary")
            signed = c.read(path)
            c.require(independent(signed.get("reviewer"), self.auth["operator"])
                      and signed == dict(basis, reviewer=signed["reviewer"]), "stale or invalid boundary review")
        return dict(request=ordinal, sha256=c.digest(signed))

    def status(self, *, blockers=()):
        state, trial, records, compared, failure, outstanding = self.state()
        p = self.bundle["profile"]
        n = trial["request"] if trial else None
        plan = contract(self.bundle, n) if n is not None else None
        closed = (self.directory / "review.json").exists()
        if state in ("ready", "complete") and compared:
            try:
                self.boundary(records, compared)
            except (OSError, ValueError, KeyError, TypeError, AttributeError):
                if (self.directory / f"operator-review-{compared[-1]}.json").exists() or closed:
                    state, failure = "stopped", compared[-1]
                else:
                    state = "review-restoration"
        if not closed:
            try:
                claim, _ = cb.fixture_claim(self.directory, self.bundle, self.auth)
                c.require(claim.is_file() == bool(compared or state in ("measurement", "restoration")),
                          "fixture claim does not match progress")
                c.require(not self.stopping(), "operator stop requested")
            except (OSError, ValueError):
                state, failure = "stopped", failure or n or compared[-1]
        if state == "ready" and n is not None:
            pause = self.directory / f"operator-pause-{n}.json"
            if pause.exists() and not (self.directory / f"operator-resume-{n}.json").exists():
                state = "paused"
            else:
                try:
                    saved = self.boundary_record(n, records, compared)
                    cb.check_paused(self.directory, n, saved)
                    state = "admission"
                    if self.admission_path(n).exists():
                        self.check_draft(trial, records, saved)
                        state = "action-approval"
                except (OSError, ValueError, KeyError, TypeError, AttributeError):
                    state, failure = "stopped", n
        actions = {"admission": "prepare and validate admission", "action-approval": "review and decide current request",
                   "measurement": "validate the independent measurement",
                   "restoration": "validate independent restoration and release",
                   "review-restoration": "obtain independent review of the restored boundary",
                   "paused": "verify the saved boundary before resuming", "complete": "finish the reviewed session",
                   "stopped": "isolate and retain records for independent recovery", "closed": "review retained report"}
        if closed and state == "complete":
            state = "closed"
        detail = c.read(self.directory / "fixture-declaration.json") if "fixture_declaration_sha256" in p else {}
        failed = self.bundle["requests"][failure-1] if failure else None
        blocked = blockers and failure is None
        return dict(state="blocked" if blocked else state, permission_granted=False,
                    next_action="resolve authority and prerequisite checks" if blocked else actions[state],
                    scope=list(map(int, self.bundle["cases"])), connections=detail.get("wiring", p["pins"]),
                    limits=p["limits"], option_limits=p.get("option", {}).get("limits"), trial=plan,
                    blockers=list(blockers),
                    prerequisite_cases=sorted(cb.prerequisite_cases(self.bundle, self.cases)),
                    reviewed_prerequisites=sorted(cb.prerequisite_cases(self.bundle, self.cases)) if not blockers else [],
                    missing_equipment=sorted({role for t in self.bundle["requests"] for role in t["equipment"]}
                                             - set(p["equipment"])),
                    review_request=compared[-1] if state == "review-restoration" else None,
                    completed=compared, first_failure=failure, outstanding=outstanding,
                    exclusions=[dict(request=t["request"], reason=t["blocked"],
                                     missing_equipment=sorted(set(t["equipment"]) - set(p["equipment"])))
                                for t in self.bundle["requests"] if t.get("blocked")],
                    recovery=dict(supervisor=p["recovery"], checks=failed["instructions"][-1],
                                  restore=failed["restore_bytes"],
                                  independent_checks=["verify isolation", "confirm retirement and release",
                                                      "compare saved state", "review evidence before recovery"])
                    if failed else None,
                    physical_credit=False)

    def admission_path(self, n):
        return self.directory / f"operator-admission-{n}.json"

    def stopping(self):
        return (self.directory / "serial-stop").exists()

    def boundary_record(self, n, records, compared):
        return dict(profile=self.bundle["seal"], fixture=self.auth["fixture_ref"], bundle=self.auth["bundle"],
                    authorization=c.digest(self.auth), evidence=history_digest(records), next_request=n,
                    review=self.boundary(records, compared))

    def check_draft(self, trial, records, saved):
        draft, endpoint = self.draft(trial, records)
        saved.update(admission=c.digest(draft), endpoint=c.digest(endpoint))
        c.require(c.encode(c.read(self.admission_path(trial["request"]))) == c.encode(saved),
                  "current admission or endpoint needs review")
        return draft, endpoint

    def draft(self, trial, records):
        n = trial["request"]
        firmware = bool(trial["send"])
        source = self.directory / ("serial-admission.json" if firmware else "operator-admission.json")
        draft = c.read(source)
        if firmware:
            endpoint = c.read(self.directory / "serial-endpoint.json")
            c.require(endpoint == dict(endpoint=endpoint.get("endpoint"), fixture_ref=self.auth["fixture_ref"],
                                      reset_lines_isolated=True)
                      and endpoint["reset_lines_isolated"] is True and type(endpoint["endpoint"]) is str
                      and endpoint["endpoint"].strip() == endpoint["endpoint"] and endpoint["endpoint"],
                      "serial endpoint or reset isolation mismatch")
            c.require(draft["tag"]["boot"] is None and draft["greeting"] is None, "serial admission needs blank boot")
            used = {row["tag"]["boot"] for row in records if row["event"] == "admit"}
            boot = next(i for i in range(1, len(used)+2) if i not in used)
            tag = dict(draft["tag"], boot=boot)
            ready = dict(draft, tag=tag, greeting=f"campaign {self.bundle['seal']} {tag['firmware']} {boot} 0")
        else:
            endpoint = None
            ready = draft
        expected, _ = cb.attended_result(self.directory, self.bundle, self.auth, self.cases,
                                         issue=True, pending=(ready,))
        c.require(expected["tag"]["request"] == n, "wrong planned admission")
        return draft, endpoint

    def decide(self, request, permit, deadline, poll, terminal, prepared):
        n = request["tag"]["request"]
        decision = self.directory / f"operator-decision-{n}.json"
        approval = self.directory / f"permit-{n}.json"
        c.require(not decision.exists() and not approval.exists(), "request already decided")
        displayed = self.clock()
        outcome = "interrupted"
        try:
            terminal.begin(dict(request=n, case=request["tag"]["case"], boot=request["tag"]["boot"],
                                name=request["tag"]["name"], actions=permit["actions"],
                                fixture=self.auth["fixture_ref"], operator=self.auth["operator"],
                                commands=request["commands"], permit=c.digest(permit),
                                available_s=max(0, deadline - displayed)))
            while self.clock() < deadline:
                c.require(not self.stopping(), "operator stop requested")
                answer = terminal.poll()
                if answer is not None:
                    c.require(type(answer) is bool, "invalid operator response")
                    outcome = ("approved" if answer else "denied") if self.clock() < deadline else "expired"
                    break
                before = self.clock()
                poll()
                c.require(self.clock() > before, "operator clock stalled")
            else:
                outcome = "expired"
        except TimeoutError:
            outcome = "expired"
        finally:
            row = dict(fixture=self.auth["fixture_ref"], boot=request["tag"]["boot"],
                       permit=c.digest(permit), preparation=c.digest(prepared), outcome=outcome,
                       displayed_ns=round(displayed*1e9),
                       decision_ns=round(self.clock()*1e9), deadline_ns=round(deadline*1e9))
            c.write(decision, row, durable=True)
        c.require(outcome == "approved" and self.clock() < deadline and not self.stopping(),
                  "operator decision denied, expired or interrupted")
        c.write(approval, permit, durable=True)
        return c.digest(row)

    def run(self, step, *, endpoint=None, reviewer=None, terminal=None, factory=None):
        state, trial, records, compared, _, _ = self.state()
        claim, owner = cb.fixture_claim(self.directory, self.bundle, self.auth)
        if compared or state == "restoration" or state == "measurement":
            c.require(claim.is_file(), "missing fixture claim at the recovery boundary")
        if step not in ("measure", "collect"):
            c.require(not self.stopping() or state == "stopped", "operator stop requested")
        if step == "review":
            c.require(state in ("ready", "complete"), "review requires a verified restored boundary")
            self.boundary(records, compared, reviewer=reviewer)
            return
        if step == "finish":
            c.require(state == "complete", "finish requires all comparisons and restoration")
            self.boundary(records, compared)
            return
        if step in ("measure", "collect"):
            c.require(state == ("measurement" if step == "measure" else "restoration"),
                      "no issued request ready for this evidence step")
            n = trial["request"]
            failed = self.directory / f"operator-stop-{n}.json"
            try:
                if step == "measure":
                    admission, request = records[-2:]
                    read, _ = export_reader(self.directory / f"equipment-{n}")
                    original = read("supervisor.json", binary=True)
                    with (self.directory / f"operator-supervisor-{n}.json").open("xb") as out:
                        out.write(original)
                        out.flush()
                        os.fsync(out.fileno())
                    result, _ = evidence(self.directory, self.bundle, trial, admission, request, measurement=True)
                    p = self.bundle["profile"]
                    c.compare_capture(p, trial, result["observation"])
                    transcript(p, trial, request["tag"], result["observation"], result["transcript"])
                    c.require(self.records() == records, "private records changed during measurement")
                    c.write(self.directory / f"operator-measurement-{n}.json",
                            dict(request=c.digest(request), measurement=result["measurement"]), durable=True)
                else:
                    result = import_trial(self.directory, self.bundle, n, self.cases)
                    c.require(self.records() == records, "private records changed during restoration")
                    for row in result:
                        append_private(self.directory, row)
            except (OSError, ValueError, KeyError, TypeError, IndexError, AttributeError, RecursionError,
                    KeyboardInterrupt) as error:
                c.write(failed, dict(request=n, evidence=history_digest(records), recovery=trial["instructions"][-1]),
                        durable=True)
                raise ValueError("equipment or restoration failed; retain the records for independent recovery") from error
            return
        c.require(state == "ready" and trial is not None, "next request needs a verified safe boundary")
        n = trial["request"]
        c.require((n == 1) != claim.exists(), "inconsistent fixture claim or missing request history")
        saved = self.boundary_record(n, records, compared)
        pause = self.directory / f"operator-pause-{n}.json"
        if step == "pause":
            c.write(pause, saved, durable=True)
            return
        if step == "resume":
            c.require(c.encode(c.read(pause)) == c.encode(saved), "paused evidence or fixture changed")
            c.write(self.directory / f"operator-resume-{n}.json", saved, durable=True)
            return
        cb.check_paused(self.directory, n, saved)
        c.require(not self.stopping(), "operator stop requested")
        if step == "admit":
            if not self.raw.exists():
                with self.raw.open("x", encoding="utf-8"):
                    pass
            draft, declared_endpoint = self.draft(trial, records)
            saved.update(admission=c.digest(draft), endpoint=c.digest(declared_endpoint))
            c.write(self.admission_path(n), saved, durable=True)
            return
        c.require(step == "run", "unknown operator step")
        draft, declared_endpoint = self.check_draft(trial, records, saved)
        c.require((declared_endpoint or {}).get("endpoint") == endpoint, "select the admitted endpoint for this request")
        terminal = terminal or Terminal()
        if endpoint is not None:
            serial_trial(self.directory, self.bundle, self.auth, self.cases, claim, owner, endpoint,
                         factory=factory, clock=self.clock, sleep=self.sleep, equipment=True,
                         approve=lambda req, perm, until, poll: self.decide(req, perm, until, poll, terminal, saved))
            return
        c.require(not trial["send"], "firmware request requires the admitted serial endpoint")
        append_private(self.directory, draft)
        request, prefix = cb.attended_result(self.directory, self.bundle, self.auth, self.cases, issue=True)
        request.update(workflow="operator", acquisition="equipment")
        until = self.clock() + FILE_DECISION_S
        approval = self.decide(request, cb.permit_for(self.auth, self.bundle, request, prefix), until,
                               lambda: self.sleep(min(POLL_S, max(0, until - self.clock()))), terminal, saved)
        current, current_prefix = cb.attended_result(self.directory, self.bundle, self.auth, self.cases, issue=True)
        c.require(dict(current, workflow="operator", acquisition="equipment") == request
                  and current_prefix == prefix and c.read(self.directory / "authorization.json") == self.auth
                  and c.digest(c.read(self.directory / "operator-admission.json")) == saved["admission"]
                  and cb.check_permit(self.directory, self.auth, self.bundle, n, request, prefix) == approval
                  and self.clock() < until and not self.stopping(), "file authority, admission or timing changed")
        cb.issue_request(self.directory, self.bundle, self.auth, claim, owner, request, prefix)
        append_private(self.directory, request)


def history_digest(records):
    prefix = cb.sha256()
    for row in records:
        prefix.update((c.encode(row) + "\n").encode())
    return prefix.hexdigest()


def independent(reviewer, operator):
    return type(reviewer) is str and reviewer.strip() and reviewer.strip().casefold() != operator.strip().casefold()


def command(directory, path, seal, step, *, endpoint=None, reviewer=None):
    directory, manifest, cases = cb.session_paths(directory, path, seal)
    if step == "status":
        bundle = cb.prepared(directory, cases)
        blockers = []
        auth = None
        try:
            bundle, auth = cb.binding(directory, manifest, cases)
            cb.check_prerequisites(directory, bundle, auth, manifest, cases)
            cb.fixture_claim(directory, bundle, auth)
        except (OSError, ValueError, KeyError, TypeError) as error:
            blockers.append(str(error))
        if auth is None:
            auth = dict(operator="", fixture_ref=cb.fixture_ref(bundle["profile"]), bundle=manifest["seal"])
        print(c.encode(Workflow(directory, bundle, auth, cases).status(blockers=blockers)))
        return
    bundle, auth = cb.binding(directory, manifest, cases)
    c.require("fixture_declaration_sha256" in bundle["profile"], "guided work requires a verified fixture declaration")
    cb.check_prerequisites(directory, bundle, auth, manifest, cases)
    c.require(not (directory / "review.json").exists(), "attended profile closed")
    workflow = Workflow(directory, bundle, auth, cases)
    workflow.run(step, endpoint=endpoint, reviewer=reviewer)
    if step == "finish":
        cb.attend(directory, path, seal, finish=True)
    else:
        print(c.encode(workflow.status()))
