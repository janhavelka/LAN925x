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
OPEN = 2
GREETING = 2
CONFIRM = 8  # Host budget starts before selector TX. Firmware allows ten seconds.
CLOSE = 1
SELECTOR = b"campaign\n"
HELLO = re.compile(rb"campaign ([0-9a-f]{64}) ([1-9][0-9]{0,9}) ([1-9][0-9]{0,19}) 0\r?")


def serial_worker(endpoint, inputs, outputs):
    """Keep potentially blocking OS calls outside the issuing process."""
    port = None
    action = "open"
    try:
        import serial
        port = serial.Serial(port=None, baudrate=115200, timeout=0, write_timeout=0,
                             xonxoff=False, rtscts=False, dsrdtr=False, exclusive=True)
        port.dtr = False
        port.rts = False
        port.port = endpoint
        port.open()
        outputs.send((action, "ok", None))
        while True:
            action, value, until = inputs.recv()
            remaining = until - time.monotonic()
            if remaining <= 0:
                outputs.send((action, "expired", None))
            elif action == "read":
                outputs.send((action, "ok", port.read(CHUNK)))
            elif action == "write":
                port.write_timeout = remaining
                outputs.send((action, "ok", port.write(value)))
            elif action == "close":
                port.close()
                outputs.send((action, "ok", None))
                return
    except Exception as error:
        # Exception messages can contain endpoint names. Keep the error class.
        outputs.send((action, "error", type(error).__name__))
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
            remaining = until - time.monotonic()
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
                if status == "expired":
                    raise TimeoutError("serial worker deadline")
                raise OSError("serial worker " + result)

    def open(self, until, cancel):
        self.child.start()
        for pipe in self.child_pipes:
            pipe.close()
        self.reply("open", until, cancel)

    def call(self, action, value, until, cancel):
        cancel()
        if time.monotonic() >= until:
            raise TimeoutError("serial worker deadline")
        self.commands.send((action, value, until))
        return self.reply(action, until, cancel)

    def close(self, until, cancel):
        try:
            if self.child.pid is not None and self.child.is_alive():
                # Preserve cleanup time for retirement even if close stalls.
                self.call("close", None, until - .25, cancel)
                self.child.join(max(0, until - .25 - time.monotonic()))
        finally:
            for pipe in (*self.child_pipes, self.commands, self.replies):
                pipe.close()
            if self.child.pid is not None and self.child.is_alive():
                self.child.kill()
                self.child.join(max(0, until - time.monotonic()))
                raise OSError("serial worker forced close" if not self.child.is_alive()
                              else "serial worker retirement unconfirmed")


def record_line(out, row):
    out.write(c.encode(row) + "\n")
    out.flush()
    os.fsync(out.fileno())


def append_private(directory, row):
    with (directory / "private.jsonl").open("a", encoding="utf-8") as out:
        record_line(out, row)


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
        self.sleep(max(0, min(POLL, until - self.clock())))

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
        # Leave one poll interval for the last worker reply.
        while self.clock() + POLL < until:
            data = self.read(until)
            size += len(data)
            c.require(size <= RESPONSE, "oversized serial response")
            raw.extend(data)
            while (end := raw.find(b"\n")) >= 0:
                c.require(end <= LINE, "oversized serial line")
                lines.append(bytes(raw[:end]).removesuffix(b"\r").decode("ascii"))
                del raw[:end + 1]
            c.require(len(raw) <= LINE, "oversized serial line")
            if not data:
                self.pause(until)
        self.cancel()
        c.require(not raw, "partial serial response")
        request = f"request {trial['request']}"
        c.require(lines.count(request) == 1, "missing or repeated serial dispatch")
        # Approved cuts deliberately end at dispatch. Recovery evidence is
        # still required by the existing transcript comparator.
        terminal = lines[-1] == request if trial["action"] in ("Cut", "Fault") else OPTION_RESULT.fullmatch(lines[-1])
        c.require(terminal,
                  "missing or incomplete serial response")
        return lines


def serial_trial(directory, bundle, auth, cases, claim, owner, endpoint, *,
                 factory=SerialEndpoint, clock=time.monotonic, sleep=time.sleep, stopped=None):
    settings = c.read(directory / "serial-endpoint.json")
    c.require(settings == dict(endpoint=endpoint, fixture_ref=auth["fixture_ref"], reset_lines_isolated=True)
              and settings["reset_lines_isolated"] is True, "serial endpoint or reset isolation mismatch")
    draft = c.read(directory / "serial-admission.json")
    c.require(draft["tag"]["boot"] is None and draft["greeting"] is None, "serial admission needs blank boot and greeting")
    p = bundle["profile"]
    number = draft["tag"]["request"]
    c.require(type(number) is int and 1 <= number <= len(bundle["requests"]), "invalid trial ordinal")
    trial = bundle["requests"][number - 1]
    c.require(trial["action"] != "External" and p["adapter"].startswith("s3-"), "equipment trial uses file issuance")
    c.require(claim.exists() and c.read(claim) == owner, "complete file admission before serial")
    journal = directory / f"transport-{number}.jsonl"
    c.require(not (directory / f"request-{number}.json").exists() and not journal.exists(),
              "serial attempt already reserved or issued")
    boots = {r["tag"]["boot"] for r in cb.checked_records(directory / "private.jsonl") if r["event"] == "admit"}

    def admit(boot, greeting):
        return dict(draft, tag=dict(draft["tag"], boot=boot), greeting=greeting)

    # Validate setup and recovery before opening. Only the real greeting is recorded.
    placeholder = next(i for i in range(1, len(boots) + 2) if i not in boots)
    test = admit(placeholder, f"campaign {bundle['seal']} {p['firmware']} {placeholder} 0")
    cb.attended_result(directory, bundle, auth, cases, issue=True, pending=test)
    stop_file = directory / "serial-stop"
    if stopped is None:
        stopped = stop_file.exists
    c.require(not stopped(), "serial attempt cancelled")
    with journal.open("x", encoding="utf-8") as out:
        def log(event, **details):
            record_line(out, dict(event=event, monotonic_ns=round(clock() * 1e9), **details))

        log("reserved", request=number)
        c.require(not (directory / f"request-{number}.json").exists(), "serial attempt already issued")
        stream = factory(endpoint)
        exchange = Exchange(stream, clock, sleep, stopped, log)
        failure = None
        lines = None
        try:
            exchange.cancel()
            until = clock() + OPEN
            stream.open(until, exchange.cancel)
            exchange.check(until)
            log("opened")
            started = clock()
            handshake = started + CONFIRM
            exchange.send(SELECTOR, started + GREETING)
            greeting, boot = exchange.greeting(started + GREETING)
            c.require(0 < boot < 2**64 and boot not in boots, "stale or invalid serial boot")
            c.require(greeting == f"campaign {bundle['seal']} {p['firmware']} {boot} 0", "wrong serial seal or firmware")
            admission = admit(boot, greeting)
            append_private(directory, admission)
            request, prefix = cb.attended_result(directory, bundle, auth, cases, issue=True)
            c.require(request["commands"][0] == "campaign" and len(request["commands"]) == 2,
                      "wrong serial request framing")
            line = request["commands"][1].encode("ascii") + b"\n"
            permit_name = f"permit-{number}.json"
            c.write(directory / f"pending-permit-{number}.json",
                    dict(file=permit_name, authorization=cb.permit_for(auth, bundle, request, prefix)), durable=True)
            log("awaiting-permit")
            while not (directory / permit_name).exists():
                c.require(not exchange.read(handshake), "unexpected bytes before confirmation")
                exchange.pause(handshake)
            exchange.check(handshake)
            # A separately produced permit must still cover the current journal.
            current, current_prefix = cb.attended_result(directory, bundle, auth, cases, issue=True)
            c.require((current, current_prefix) == (request, prefix), "changed serial admission")
            c.require(not exchange.read(handshake), "unexpected bytes before confirmation")
            cb.issue_request(directory, bundle, auth, claim, owner, request, prefix, transport=True)
            append_private(directory, request)
            log("issued", request=number)
            response_deadline = clock() + p["limits"]["wait_ms"] / 1000
            exchange.send(line, handshake, confirmation=True)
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
                log("late-worker-return", action=action, status=status,
                    value=value.hex() if isinstance(value, bytes) else value)
            log("stopped" if failure or lines is None else "captured", possible_effect=exchange.possible_effect,
                known_write_bytes=exchange.progress, error=None if failure is None else str(failure))
        if failure is not None:
            raise ValueError("serial attempt stopped; review the private transport journal") from failure
        c.write(directory / f"serial-transcript-{number}.json", lines, durable=True)
