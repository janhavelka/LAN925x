"""One-shot attended campaign transport with a private byte journal."""

import multiprocessing
import os
import re
import time

import campaign as c
import campaign_bundle as cb
from campaign_capture import OPTION_RESULT


CHUNK = 512
LINE = 1024
RESPONSE = 262144
POLL = .01
FINAL_REPLY_MS = 50
OPEN = 2
GREETING = 2
CONFIRM = 8  # Host budget starts before selector TX. Firmware allows ten seconds.
MIN_DECISION = 3  # Required before opening. The greeting still comes off it, normally milliseconds.
ISSUE_ALLOWANCE = .5  # Up to seven durable records and the dispatch after the answer.
CLOSE = 1
SELECTOR = b"campaign\n"
HELLO = re.compile(rb"campaign ([0-9a-f]{64}) ([1-9][0-9]{0,9}) ([1-9][0-9]{0,19}) 0\r?")


# Deadlines use time.perf_counter. Before Python 3.13 time.monotonic advances
# in 15.6 ms steps on Windows, longer than one POLL. The spawned worker compares
# the parent's deadlines, so the clock needs one reference point in all processes.


def replay_reserve(window, measured):
    """Time to keep after the decision, when the measured checks run again.

    Twice the measurement covers the repeated input checks and a slower second
    replay. ISSUE_ALLOWANCE covers the durable records and the dispatch. A
    longer delay still meets the hard limit of the window.
    """
    reserve = 2 * measured + ISSUE_ALLOWANCE
    c.require(window - reserve >= MIN_DECISION, "evidence replay leaves too little time for the decision")
    return reserve


def serial_worker(endpoint, inputs, outputs):
    """Keep potentially blocking OS calls outside the issuing process."""
    port = None
    failed = False
    try:
        while True:
            action, value, until = inputs.recv()
            try:
                result = None
                if action == "close":
                    closing, port = port, None
                    if closing is not None and closing.is_open:
                        closing.close()
                elif failed or time.perf_counter() >= until:
                    raise TimeoutError()
                elif action == "open" and port is None:
                    import serial
                    port = serial.Serial(port=None, baudrate=115200, timeout=0, write_timeout=0,
                                         xonxoff=False, rtscts=False, dsrdtr=False, exclusive=True)
                    port.dtr = False
                    port.rts = False
                    port.port = endpoint
                    if time.perf_counter() >= until:
                        raise TimeoutError()
                    port.open()
                elif action == "read":
                    result = port.read(CHUNK)
                elif action == "write":
                    port.write_timeout = max(0, until - time.perf_counter())
                    if time.perf_counter() >= until:
                        raise TimeoutError()
                    result = port.write(value)
                else:
                    raise ValueError()
            except Exception as error:
                # Preserve native codes without echoing endpoint names. Keep the
                # worker available for one independent close after a failed I/O.
                failed = True
                detail = type(error).__name__
                for key in ("errno", "winerror"):
                    code = getattr(error, key, None)
                    if type(code) is int:
                        detail += f" {key}={code}"
                outputs.send((action, "error", detail))
            else:
                outputs.send((action, "ok", result))
            if action == "close":
                return
    finally:
        if port is not None and port.is_open:
            port.close()


class SerialEndpoint:
    def __init__(self, endpoint):
        context = multiprocessing.get_context("spawn")
        inputs, self.commands = context.Pipe(duplex=False)
        self.replies, outputs = context.Pipe(duplex=False)
        self.child = context.Process(target=serial_worker, args=(endpoint, inputs, outputs), daemon=True)
        self.child_pipes = (inputs, outputs)
        self.late = []

    def reply(self, action, until, cancel):
        while True:
            remaining = until - time.perf_counter()
            if remaining <= 0:
                raise TimeoutError("serial worker deadline")
            cancel()
            if self.replies.poll(min(POLL, remaining)):
                completed, status, result = self.replies.recv()
                if completed != action:
                    self.late.append((completed, status, result))
                    continue
                if status == "ok":
                    return result
                raise OSError("serial worker " + result)

    def open(self, until, cancel):
        cancel()
        self.child.start()
        for pipe in self.child_pipes:
            pipe.close()
        # A late spawn cannot open the endpoint on its own.
        self.call("open", None, until, cancel)

    def call(self, action, value, until, cancel):
        cancel()
        if time.perf_counter() >= until:
            raise TimeoutError("serial worker deadline")
        self.commands.send((action, value, until))
        return self.reply(action, until, cancel)

    def close(self, until, cancel):
        error = None
        try:
            if self.child.pid is not None:
                if not self.child.is_alive():
                    raise OSError("serial worker exited before close")
                # The worker exits after reporting success or a native close
                # error. Give it time to retire in both cases.
                try:
                    self.call("close", None, until - .25, cancel)
                except (OSError, EOFError) as failure:
                    error = failure
                self.child.join(max(0, until - .25 - time.perf_counter()))
        finally:
            for pipe in (*self.child_pipes, self.commands, self.replies):
                pipe.close()
            if self.child.pid is not None and self.child.is_alive():
                self.child.kill()
                self.child.join(max(0, until - time.perf_counter()))
                reason = ("serial worker forced close" if not self.child.is_alive()
                          else "serial worker retirement unconfirmed")
                raise OSError(f"{error}, {reason}" if error else reason) from error
        if error is not None:
            raise error


def record_line(out, row):
    out.write(c.encode(row) + "\n")
    out.flush()
    os.fsync(out.fileno())


def append_private(directory, row):
    with (directory / "private.jsonl").open("a", encoding="utf-8") as out:
        record_line(out, row)


def check_capture(directory, request, lines, wait_ms):
    """Replay only a completed exchange, including the original byte fragments."""
    n = request["tag"]["request"]
    journal = directory / f"transport-{n}.jsonl"
    capture = directory / f"serial-transcript-{n}.json"
    if "transport" not in request and not any(
            path.exists() for path in (journal, capture, directory / f"pending-permit-{n}.json")):
        return  # File-only issuance. Still check older, unmarked captures if present.
    c.require(journal.is_file() and journal.stat().st_size <= cb.MAX_FILE and capture.is_file()
              and c.read(capture) == lines and len(request["commands"]) == 2, "missing or changed serial capture")
    records = c.import_records(journal)
    last = 0

    def next_event():
        nonlocal last
        row = next(records, None)
        c.require(isinstance(row, dict) and type(row.get("monotonic_ns")) is int
                  and row["monotonic_ns"] >= last, "missing or unordered serial event")
        last = row.pop("monotonic_ns")
        return row

    def take(event, **details):
        c.require(c.encode(next_event()) == c.encode(dict(event=event, **details)), "changed serial exchange")

    def sent(command, confirmation):
        data = command.encode("ascii") + b"\n"
        take("write", data=data.hex(), confirmation=confirmation)
        started = last
        take("write-return", count=len(data), confirmation=confirmation)
        return started, len(data)

    def received(expected, limit):
        raw = bytearray()
        remaining = len(expected)
        # A nonempty read contributes at least one byte to the size bound.
        while remaining > 0:
            row = next_event()
            c.require(row.get("event") == "read" and set(row) == {"event", "data"},
                      "incomplete serial capture")
            chunk = bytes.fromhex(row["data"])
            raw.extend(chunk)
            remaining -= chunk.count(b"\n")
            c.require(0 < len(chunk) <= CHUNK and len(raw) <= limit, "invalid serial fragment")
        c.require(raw.replace(b"\r\n", b"\n") == ("\n".join(expected) + "\n").encode("ascii"),
                  "serial bytes differ from transcript")

    take("reserved", request=n)
    take("opened")
    selector, _ = sent(request["commands"][0], False)
    received(lines[:1], LINE)
    c.require(last - selector < GREETING * 1_000_000_000, "late serial greeting")
    take("awaiting-permit")
    awaiting = last
    issued = dict(request=n, digest=c.digest(request))
    if request.get("workflow") == "operator":
        decision = c.read(directory / f"operator-decision-{n}.json")
        issued["decision"] = c.digest(decision)
    take("issued", **issued)
    if "decision" in issued:
        c.require(awaiting <= decision["displayed_ns"] <= decision["decision_ns"] <= last
                  and decision["decision_ns"] < decision["deadline_ns"] <= selector + CONFIRM * 1_000_000_000 + 2,
                  "operator decision falls outside the serial exchange")
    confirmation, count = sent(request["commands"][1], True)
    c.require(last - selector < CONFIRM * 1_000_000_000, "late serial confirmation")
    received(lines[1:], RESPONSE)
    reply_limit = confirmation + (wait_ms + FINAL_REPLY_MS) * 1_000_000
    c.require(last < reply_limit, "late serial reply")
    take("closed")
    c.require(last < reply_limit + CLOSE * 1_000_000_000, "late serial close")
    take("captured", possible_effect=True, known_write_bytes=count, error=None)
    end = object()
    c.require(next(records, end) is end, "unexpected trailing serial events")


class Exchange:
    def __init__(self, stream, clock, sleep, stopped, log):
        self.stream, self.clock, self.sleep = stream, clock, sleep
        self.stopped, self.log = stopped, log
        self.possible_effect = False
        self.progress = 0

    def cancel(self):
        c.require(not self.stopped(), "serial attempt cancelled")

    def check(self, until):
        self.cancel()
        if self.clock() >= until:
            raise TimeoutError("serial deadline")

    def send(self, data, until, *, confirmation=False):
        self.check(until)
        self.log("write", data=data.hex(), confirmation=confirmation)
        self.check(until)
        self.possible_effect |= confirmation
        self.progress = None
        count = self.stream.call("write", data, until, self.cancel)
        self.progress = count
        self.log("write-return", count=count, confirmation=confirmation)
        self.check(until)
        c.require(type(count) is int and count == len(data), "short serial write")

    def read(self, until):
        self.check(until)
        data = self.stream.call("read", None, until, self.cancel)
        if data:
            self.log("read", data=data.hex())
        self.check(until)
        return data

    def pause(self, until):
        started = self.clock()
        if started < until:
            self.sleep(min(POLL, until - started))
            c.require(self.clock() > started, "serial clock stalled")

    def greeting(self, until):
        raw = bytearray()
        while b"\n" not in raw:
            raw.extend(self.read(until))
            c.require(len(raw) <= LINE, "oversized greeting")
            if b"\n" not in raw:
                self.pause(until)
        match = HELLO.fullmatch(raw[:-1])
        c.require(match, "unexpected serial greeting")
        return raw.rstrip(b"\r\n").decode("ascii"), int(match[3])

    def response(self, until, trial):
        raw = bytearray()
        lines = []
        size = 0
        # Sample the queue once at the boundary. Worker latency never
        # extends the polling window or restarts the reply budget.
        reply_limit = until + FINAL_REPLY_MS / 1000
        while True:
            final = self.clock() >= until
            data = self.read(reply_limit)
            size += len(data)
            c.require(size <= RESPONSE, "oversized serial response")
            raw.extend(data)
            while (end := raw.find(b"\n")) >= 0:
                c.require(end <= LINE, "oversized serial line")
                lines.append(bytes(raw[:end]).removesuffix(b"\r").decode("ascii"))
                del raw[:end + 1]
            c.require(len(raw) <= LINE, "oversized serial line")
            if final:
                break
            if not data:
                self.pause(until)
        self.check(reply_limit)
        c.require(not raw, "partial serial response")
        request = f"request {trial['request']}"
        c.require(lines.count(request) == 1, "missing or repeated serial dispatch")
        # Approved cuts deliberately end at dispatch. Recovery evidence is
        # still required by the existing transcript comparator.
        terminal = lines[-1] == request if trial["action"] in ("Cut", "Fault") else OPTION_RESULT.fullmatch(lines[-1])
        c.require(terminal, "missing or incomplete serial response")
        # Only reset reports an intermediate result before generation and startup.
        earlier = [i for i, line in enumerate(lines[:-1]) if OPTION_RESULT.fullmatch(line)]
        c.require(not earlier or (trial["action"] == "Reset" and earlier == [len(lines) - 3]
                                  and re.fullmatch(r"generation \d+", lines[-2])), "repeated serial result")
        return lines


def serial_trial(directory, bundle, auth, cases, claim, owner, endpoint, *,
                 factory=None, clock=time.perf_counter, sleep=time.sleep, stopped=None, equipment=False,
                 approve=None, validate=None):
    settings = c.read(directory / "serial-endpoint.json")
    c.require(type(endpoint) is str and endpoint.strip() and endpoint == endpoint.strip()
              and settings == dict(endpoint=endpoint, fixture_ref=auth["fixture_ref"], reset_lines_isolated=True)
              and settings["reset_lines_isolated"] is True, "serial endpoint or reset isolation mismatch")
    draft = c.read(directory / "serial-admission.json")
    c.require(draft["tag"]["boot"] is None and draft["greeting"] is None, "serial admission needs blank boot and greeting")
    p = bundle["profile"]
    number = draft["tag"]["request"]
    c.require(type(number) is int and 1 <= number <= len(bundle["requests"]), "invalid trial ordinal")
    trial = bundle["requests"][number - 1]
    c.require(trial["action"] != "External" and p["adapter"].startswith("s3-"), "equipment trial uses file issuance")
    cb.check_paused(directory, number)
    c.require(approve is not None or not cb.guided_session(directory), "request belongs to the guided workflow")
    c.require(approve is None or (equipment and validate is not None), "incomplete guided setup")

    def check_authority():
        c.require(claim.is_file() and c.read(claim) == owner, "complete file admission before serial")
        c.require(not (directory / "review.json").exists()
                  and (directory / "authorization.json").is_file() and c.read(directory / "authorization.json") == auth
                  and c.encode(c.read(directory / "serial-endpoint.json")) == c.encode(settings)
                  and c.encode(c.read(directory / "serial-admission.json")) == c.encode(draft),
                  "changed serial authority or setup")

    journal = directory / f"transport-{number}.jsonl"
    permit = directory / f"permit-{number}.json"
    pending = directory / f"pending-permit-{number}.json"
    capture = directory / f"serial-transcript-{number}.json"
    issued = directory / f"request-{number}.json"
    c.require(not any(path.exists() for path in (issued, journal, pending, permit, capture)),
              "serial attempt already reserved, approved or issued")
    replayed = clock()
    history = cb.sha256()
    boots = set()
    for row in cb.checked_records(directory / "private.jsonl"):
        history.update((c.encode(row) + "\n").encode())
        if row["event"] == "admit":
            boots.add(row["tag"]["boot"])
    prior = history.hexdigest()
    check_authority()
    if validate:
        validate(draft, settings, prior)

    def admit(boot, greeting):
        return dict(draft, tag=dict(draft["tag"], boot=boot), greeting=greeting)

    # Validate setup and recovery before opening. Only the real greeting is recorded.
    placeholder = next(i for i in range(1, len(boots) + 2) if i not in boots)
    test = admit(placeholder, f"campaign {bundle['seal']} {p['firmware']} {placeholder} 0")
    cb.attended_result(directory, bundle, auth, cases, issue=True, pending=(test,))
    reserve = replay_reserve(CONFIRM, clock() - replayed)
    stop_file = directory / "serial-stop"
    if stopped is None:
        stopped = stop_file.exists
    c.require(not stopped(), "serial attempt cancelled")
    with journal.open("x", encoding="utf-8") as out:
        def log(event, **details):
            record_line(out, dict(event=event, monotonic_ns=round(clock() * 1e9), **details))

        log("reserved", request=number)
        c.require(not issued.exists(), "serial attempt already issued")
        check_authority()
        stream = (factory or SerialEndpoint)(endpoint)
        exchange = Exchange(stream, clock, sleep, stopped, log)
        failure = None
        lines = None
        try:
            exchange.cancel()
            until = clock() + OPEN
            stream.open(until, exchange.cancel)
            exchange.check(until)
            log("opened")
            c.require(not exchange.read(until), "unexpected input before selector")
            started = clock()
            handshake = started + CONFIRM
            exchange.send(SELECTOR, started + GREETING)
            greeting, boot = exchange.greeting(started + GREETING)
            c.require(0 < boot < 2**64 and boot not in boots, "stale or invalid serial boot")
            c.require(greeting == f"campaign {bundle['seal']} {p['firmware']} {boot} 0", "wrong serial seal or firmware")
            admission = admit(boot, greeting)
            history.update((c.encode(admission) + "\n").encode())
            append_private(directory, admission)
            # Bind serial capture to both the approved digest and the durable
            # request. Missing sidecars must never turn it into file issuance.
            request = dict(c.request_for(trial, admission["tag"]), transport="serial")
            if equipment:
                request["acquisition"] = "equipment"
            if approve is not None:
                request["workflow"] = "operator"
            prefix = history.hexdigest()
            c.require(len(request["commands"]) == 2 and request["commands"][0] == "campaign",
                      "wrong serial request framing")
            line = request["commands"][1].encode("ascii") + b"\n"
            c.require(not permit.exists(), "permit predates serial greeting review")
            authorization = cb.permit_for(auth, bundle, request, prefix)
            decide_by = handshake - reserve
            # A separate publisher has no other view of the reserve.
            c.write(pending, dict(file=permit.name, authorization=authorization,
                                  available_s=max(0, decide_by - clock()), deadline_ns=round(decide_by * 1e9)),
                    durable=True)
            log("awaiting-permit")

            def poll():
                c.require(not exchange.read(decide_by), "unexpected bytes before confirmation")
                exchange.pause(decide_by)

            decision = {}
            if approve is not None:
                decision["decision"] = approve(request, authorization, decide_by, poll)
            while not permit.exists():
                poll()
            # A late wake can find a separate permit after its limit. The operator's
            # answer has met it already, only its durable records may end later.
            exchange.check(decide_by if approve is None else handshake)
            # A separately produced permit must still cover the current journal.
            current, current_prefix = cb.attended_result(directory, bundle, auth, cases, issue=True)
            if equipment:
                current["acquisition"] = "equipment"
            if approve is not None:
                current["workflow"] = "operator"
            c.require(dict(current, transport="serial") == request and current_prefix == prefix,
                      "changed serial admission")
            c.require(not exchange.read(handshake), "unexpected bytes before confirmation")
            check_authority()
            if decision:
                validate(draft, settings, prior)
                c.require(cb.check_permit(directory, auth, bundle, number, request, prefix) == decision["decision"],
                          "operator decision changed before issuance")
            exchange.check(handshake)
            cb.issue_request(directory, bundle, auth, claim, owner, request, prefix)
            append_private(directory, request)
            log("issued", request=number, digest=c.digest(request), **decision)
            c.require(not exchange.read(handshake), "unexpected bytes during issuance")
            check_authority()
            c.require(journal.is_file() and c.encode(c.read(issued)) == c.encode(request),
                      "missing or changed serial issuance")
            approval = cb.check_permit(directory, auth, bundle, number, request, prefix)
            # The durable write and its journal append are separate. Recheck
            # the entire approved history for both manual and guided issuance.
            history.update((c.encode(request) + "\n").encode())
            current_history = cb.sha256()
            for row in cb.checked_records(directory / "private.jsonl"):
                current_history.update((c.encode(row) + "\n").encode())
            c.require(current_history.digest() == history.digest(), "private journal changed during issuance")
            if decision:
                validate(draft, settings, prior)
                c.require(approval == decision["decision"], "operator decision changed during issuance")
            response_deadline = clock() + p["limits"]["wait_ms"] / 1000
            exchange.send(line, min(handshake, response_deadline), confirmation=True)
            lines = [greeting, *exchange.response(response_deadline, trial)]
        except (OSError, EOFError, ValueError, KeyError, TypeError, IndexError, RuntimeError, KeyboardInterrupt) as error:
            failure = error
        finally:
            try:
                until = clock() + CLOSE
                stream.close(until, lambda: None)
                if clock() >= until:
                    raise TimeoutError("late serial close")
                log("closed")
            except (OSError, EOFError, ValueError, RuntimeError, KeyboardInterrupt) as error:
                log("cleanup-error", kind=type(error).__name__, detail=str(error))
                failure = failure or error
            for action, status, value in getattr(stream, "late", ()):
                if action == "write" and status == "ok":
                    exchange.progress = value
                log("late-worker-return", action=action, status=status,
                    value=value.hex() if isinstance(value, bytes) else value)
            log("stopped" if failure or lines is None else "captured", possible_effect=exchange.possible_effect,
                known_write_bytes=exchange.progress, error=None if failure is None else str(failure))
        if failure is not None:
            raise ValueError("serial attempt stopped; review the private transport journal") from failure
        c.write(capture, lines, durable=True)
