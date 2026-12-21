# 9 — Check cyclic exchange with an independent master

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Verify an application using the driver and a pinned stack against an independent EtherCAT master.

## Source audit

Inspect the [verification plan](../verification.md), exact EEPROM image, ESI, object dictionary, mappings and timing limits for the tested device.
Use a profile with matching [stage 8](8_bench.md) evidence for the same
board, silicon revision, PDI, configuration image and firmware build.
Compare the [worked mapping and state transitions](../reference/process-data.md)
with an [independent master](../reference/implementations.md#independent-masters).
Derive expected working counters per datagram and check payload bytes independently.

## Complete implementation work

Keep stack configuration and policy in the consuming application. Exercise state transitions, mailbox access, cyclic inputs and outputs, expected working counters, clock alignment and loss of communication.

## Verification and exit criteria

Capture data and sequence continuity, sample age and clock error under load. Stall acquisition while cycles continue. Confirm that a repeated image cannot refresh a sample or retrigger a command. Inject mismatched configuration, upstream disconnect, watchdog timeout, clock loss and restart. Verify local expiry even if the master cannot send a final command. Require fresh outputs on recovery.
Test exit from Operational, reconnection and restored timing as separate cases.
Reconnection grants no command rights. Keep controlled outputs inhibited
or at the fixture's declared benign state until a verified state, fresh
authorized commands and valid timing return. Measure recovery latency and
confirm that local acquisition and gap reporting continue. Without the
stack-enabled build, matching stage 8 evidence or an independent master,
record `BLOCKED`.

## Documentation and delegation

List tested master versions and configurations. Keep conformance certification separate. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `master-evidence`.
