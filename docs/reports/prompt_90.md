# Prompt 90 — Connect the campaign runner to a bounded serial transport

Status: COMPLETE
Revision: 9de172e795f7494a98b9b52e38acdc859b77e33b
Output: campaign-transport
Checks: PASS

## Evidence

Reviewed `58e97df` and `9de172e` against `3e6bd01`. The checks below
cover the additional transport, replay, test and procedure changes in
this worktree. The earlier evidence remains under `C:/esp/build/p90`
and `C:/esp/build/p90r`.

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

Opening the endpoint and receiving the greeting each have a two-second
budget. The eight-second confirmation budget starts before selector
transmission. Capture uses the declared response limit, 1,024 bytes per
line and 256 KiB overall. The serial worker isolates native calls so the
host can cancel and bound cleanup to one second. The private journal
retains the original byte fragments, monotonic times,
known writes, possible effects and cleanup errors. File comparison
checks the captured transcript against the result record and still
requires independent restoration and release evidence.

## Review findings and corrections

Evidence paths below are relative to `C:/esp/build/p90v`. The
checkpoint refused a queued greeting, revoked authority, a clock
overrun and a supplied transcript after a lost reply. The earlier
overrun script lost its wake callback on approval. The review injected
the delay directly in the fake sleep call.

The additional controls in `before.log` reproduced confirmation after
the issuance file disappeared or the reset-isolation field changed from
boolean true to the number one. The runner now checks the exact endpoint
declaration, the claim, authorization, saved request and permit before
confirmation. Both controls stopped after one selector in `after.log`.

The old comparison also accepted a confirmation delayed by 100 seconds
and treated a copy missing every serial artifact as file issuance.
Even a lost reply could then pass with a supplied result. The
[issuance gate](../../tools/campaign_bundle.py) and
[state machine](../../tools/campaign.py) now bind the serial marker to
the request, its approved digest and the private record. New serial
requests require the journal and transcript. Replay checks elapsed
budgets, exact byte fragments and the end of the journal. Both gates
refused the incomplete copy. Manual file requests retain their format.
Pre-review captures lack the marker. Keep their original journals with
them, since a copy stripped of all transport files looks like manual
issuance.

## Local verification

| Scope | Results and evidence |
| --- | --- |
| Framing | All seven [transport tests](../../tests/test_campaign_transport.py) passed in `transport.log`. The [compiled exerciser](../../tests/test_exerciser.cpp) selected the exact trial with `selectMode` and `selectTrial`, executed the probe on the simulated LAN9254 and returned the firmware formatter's output. The fake peer fragmented it into seven-byte reads. |
| Refusals | The fake clock and paired endpoints covered preflight, equipment-only steps, queued input, missing or wrong permits, greeting timeout, changed or stale boot, wrong seal and firmware, short writes, late, lost, partial and oversized replies, cancellation and cleanup failure. `bounds.log` also covers uncertain write progress, total size and repeated or wrong dispatch. |
| Restart and cleanup | `more-restarts.log` covers abrupt exits after reservation, at selector dispatch, awaiting permission, before and after durable issuance, after journaling, at confirmation dispatch and on return. No restart reopened the stream or acquired the claim for another session. `worker.log` covers a spawned fake driver, late write completion, native close failure and forced retirement within one second. |
| Retained inputs | `retained.log` verified [89](prompt_89.md)'s SDK inputs, five receipts and equipment control pair against the original CMake input. The root change only registers host tests. `compile.log` records a fresh ESP-IDF 6.1.1 ESP32-S3 build and verification of a synthetic compatibility fixture with the current CMake input. |
| CLI and replay | `freeze.log` and `integration.log` cover the new synthetic fixture, 243 unchanged recipes, 246 image and control entries and 24 reports. The CLI refused missing authority, missing claim and endpoint mismatch before opening. Case 65 issued no commands. Two rows matched file replay. The deliberately incomplete profile stopped at row three and a changed journal stopped at row two. |
| Host | Strict GCC 15.1 C++17 passed 71 default Release, 72 all-feature Release and 72 all-feature trapping UBSan checks. See `host-default.xml`, `host-all.xml` and `host-ubsan.xml`. `hosts.log` covers 867 inventory variants, both Release archive checks and the 592 B and 640 B budgets. |
| Packages | Both fresh exports passed the packers' 93-file checks in `pack.log`. All files matched the corresponding `p90r` extractions. Dependency isolation and all eight extracted consumer checks passed again in `packages.log`. |
| Repository | Repository integrity, 23 repository regressions, prompt metadata and whitespace checks passed. See `repository.log` and `repository-regressions.log`. Prompt 91 is next. |

The synthetic review seal is
`96686b27c8344163a29ab9db9d67de173348e9ab1e900936b2e3a2aa337b44d1`.
All 4,987 simulated comparisons and 397 exclusions remain intact.
The final source and fixture checks in `final.log` also verified refusal
of a wrong selector, equipment ordinal, boot, firmware or trailing byte
by the compiled parser and a stopped clock by the transport.
The integrated rehearsal and freeze belong to prompt 93.

Real endpoint behavior, reset-line isolation, restoration and stop
equipment remain physical prerequisites. The operator approval timing
and interaction remain with [92](../prompts/92_operator-workflow.md).
The evidence here covers fake streams, host replay and
compile-only inputs. Hosted host, package, Arduino and ESP-IDF jobs remain
deferred and unverified, including Clang and ASan. Required merge and
release checks remain in force.
