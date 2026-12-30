# Prompt 90 — Connect the campaign runner to a bounded serial transport

Status: COMPLETE
Revision: 3e6bd01a52a6c6b644c568a7a99a626e4c3c493f
Output: campaign-transport
Checks: PASS

## Evidence

The [attended CLI](../../tools/lan925x_hil.py) accepts an explicit serial
endpoint after verifying the bundle, fixture declaration and image, prior
reviews, operator authority, fixture claim and independent setup. File
issuance still handles case 65 and equipment requests without opening a
console. The [serial workflow](../campaign-rehearsal.md#serial-firmware-capture)
uses the existing firmware selector and boot and trial confirmation.

The [transport](../../tools/campaign_transport.py) durably reserves the
attempt before opening. It writes one passive selector and binds the
returned greeting to the fixture and fresh boot. The existing permit
check binds the exact planned request and ordered admission evidence.
Issuance reaches the request journal before the one confirmation. The
attempt and fixture claim survive incomplete exchanges and restarts.

The greeting has a two-second budget. The eight-second host confirmation
budget starts before selector transmission. Capture uses the declared
response limit and caps the line and total byte counts. The serial worker
isolates native calls so the host can cancel and bound cleanup. The
private journal retains the original byte fragments, monotonic times,
known writes, possible effects and cleanup errors. File comparison
checks the captured transcript against the result record and still
requires independent restoration and release evidence.

## Local verification

Evidence paths are relative to `C:/esp/build/p90`.

| Scope | Results and evidence |
| --- | --- |
| Framing and refusal | The registered [transport tests](../../tests/test_campaign_transport.py) used paired fake endpoints and a fake clock. They checked exact selector and confirmation bytes against the compiled `selectTrial` parser and replayed the captured transcript through the file gate. They covered fragmentation, preflight refusal, no console on equipment, greeting and permit timeout, stale or changed boot, wrong seal, short writes, late, lost, partial and oversized replies, cancellation, late close and cleanup failure. |
| Restart | `restart-audit.log` records abrupt process exits at selector dispatch, before issuance, after durable issuance and at confirmation dispatch. A fresh process found the reserved attempt and refused to reopen it, including with another session owner. The fake serial worker check verified inactive control lines before one open, bounded RPCs and one close. |
| Retained inputs | `retained.log` verified the 243 unchanged rehearsal recipe seals, 24 report hashes, pinned SDK inputs, five target receipts and the equipment control pair from [89](prompt_89.md). The root CMake change only registers host tests. The firmware and its effective build inputs matched the retained evidence. |
| Host and packages | Strict GCC 15.1 C++17 passed 71 default Release, 72 all-feature Release and 72 all-feature trapping UBSan checks. See `host-default.xml`, `host-all.xml` and `host-ubsan.xml`. `host-audit.log` records 867 inventory variants, both Release archive checks and the 592 B and 640 B budgets. Both packers verified 93 files per export and all eight extracted consumer checks passed. See `package-default.log` and `package-all.log`. |
| Repository | Repository integrity, repository regressions, prompt metadata and whitespace checks passed. Prompt 91 is next. |

Real endpoint behavior, reset-line isolation, restoration and stop
equipment remain physical prerequisites. The operator approval timing
and interaction remain with [92](../prompts/92_operator-workflow.md).
The evidence here covers fake streams, host replay and retained
compile-only inputs. Hosted host, package, Arduino and ESP-IDF jobs remain
deferred and unverified, including Clang and ASan. Required merge and
release checks remain in force.
