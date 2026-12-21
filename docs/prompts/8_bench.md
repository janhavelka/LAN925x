# 8 — Measure startup, data integrity and recovery on hardware

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Qualify one identified board, silicon revision and SPI mode at a time on an authorized isolated fixture.
The first milestone is LAN9252 in `0x80` with an external EEPROM. On that
board compare 20 MHz READ with 40 MHz FASTREAD within the board ceiling
([L925-D02, D13](../decisions.md)).

## Source audit

Use the [hardware guide](../hardware.md), [verification plan](../verification.md) and the board’s configuration image. Direct mode additionally needs the completed stage 5 evidence.
Cross-check the [fixture schematic](../reference/boards.md), assembly options,
power sources and any competing drivers before connecting the MCU.
Identify the fitted silicon revision from the marking, order code and
errata before declaring it. Never adopt the `ID_REV` reply. Key all
evidence by board, silicon revision, PDI, configuration image and
firmware build. A direct-mode run also needs stages 6 and 7 exercised
in direct mode for that build. Declare workload limits, sample counts,
uncertainty and pass criteria before the run. Never derive them from
nominal wire time.

## Complete implementation work

Record reset, readiness, command clocks, chip select and data timing. Exercise known register values, guarded RAM patterns in an isolated test region, interrupts, link faults and recovery. Keep external outputs inhibited.
Measure the actual SCK, duty cycle, CS timing and receiver margin. Read
back the EEPROM image. Expire the PDI and process data watchdogs
independently with configuration readback and baseline counters. Avoid
diagnostic reads that restart a stopped PDI timer. Leave zero-count
behavior unclaimed unless verified on that revision.

## Verification and exit criteria

Compare logic traces with the host vectors. Measure worst observed latency under concurrent load. Preserve failures and distinguish untested profiles. Without hardware, record the missing evidence.
[Stage 9](9_interoperability.md) needs a run of the stack-enabled
application build supplied by its consumer. Record whether this run used
that build or only the example.

## Documentation and delegation

Publish a redacted per-board test matrix and trace references. State
which profiles the stage status covers and list the rest as untested.
Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `bench-traces`.
