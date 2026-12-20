# 9 — Check cyclic exchange with an independent master

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Verify an application using the driver and a pinned stack against an independent EtherCAT master.

## Source audit

Inspect the [verification plan](../verification.md), exact EEPROM image, ESI, object dictionary, mappings and timing limits for the tested device.

## Complete implementation work

Keep stack configuration and policy in the consuming application. Exercise state transitions, mailbox access, cyclic inputs and outputs, expected working counters, clock alignment and loss of communication.

## Verification and exit criteria

Capture data and sequence continuity, sample age and clock error under load. Inject mismatched configuration, upstream disconnect, watchdog timeout and restart. Require fresh outputs on recovery.

## Documentation and delegation

List tested master versions and configurations. Keep conformance certification separate. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `master-evidence`.
