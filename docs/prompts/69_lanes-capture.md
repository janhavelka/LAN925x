# 69 — Measure dual, quad and SQI transfers

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](40_idf-exerciser.md), [54](54_lane-port.md), [57](57_startup-capture.md)

## Source audit

[Instruction map](../spi.md#instructions), the lane vectors and the pin timing
figures of the chosen part.

## Fixture and procedure

Use a board with all four data lines routed, external EEPROM and an
independent reset. Test one lane arrangement at a time: entry, read, scratch
write, readback and exit. Raise the clock only within proven limits.

## Acceptance tests

Measure each line for turnaround, contention, dummy phase, setup and hold.
Check lane order and recovery to SPI after reset. Stop when the mode is
ambiguous. Restore the scratch range.

## Review and checkpoint

Decode every pin against the host vectors and list unmeasured instruction and
rate combinations.

Record `lane-timing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
