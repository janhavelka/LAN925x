# 8 — Measure startup, data integrity and recovery on hardware

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Qualify one identified board, silicon revision and SPI mode at a time on an authorized isolated fixture.

## Source audit

Use the [hardware guide](../hardware.md), [verification plan](../verification.md) and the board’s configuration image. Direct mode additionally needs the completed stage 5 evidence.
Cross-check the [fixture schematic](../reference/boards.md), assembly options,
power sources and any competing drivers before connecting the MCU.

## Complete implementation work

Record reset, readiness, command clocks, chip select and data timing. Exercise known register values, guarded RAM patterns in an isolated test region, interrupts, link faults and recovery. Keep external outputs inhibited.

## Verification and exit criteria

Compare logic traces with the host vectors. Measure worst observed latency under concurrent load. Preserve failures and distinguish untested profiles. Without hardware, record the missing evidence.

## Documentation and delegation

Publish a redacted per-board test matrix and trace references. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `bench-traces`.
