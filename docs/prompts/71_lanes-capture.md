# 71 — Measure selected dual, quad and SQI bus cycles

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [53](53_serial-variants.md), [58](58_fixture-admission.md)

## Source audit

[Instruction map](../spi.md#instructions), the model vectors and pin timing figures for the chosen part.

## Fixture and procedure

Use approved multi-lane equipment, external EEPROM and an independently
recoverable interface. Test one supported lane arrangement and mode at a time.
Capture entry, read, safe scratch write, readback and exit. Exercise supported
speed changes only within the proven electrical and command limits.

## Acceptance tests

Measure each data line and turnaround for high impedance, contention, dummy
phase, setup and hold. Check expected lane order, auto address, CS and recovery
to the declared startup mode after reset. Stop on ambiguous mode. Restore the
scratch range.

## Review and checkpoint

Decode every pin against the model and list which instruction and frequency
combinations remain unmeasured.

Record `lanes-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
