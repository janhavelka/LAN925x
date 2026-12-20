# 7 — Exercise the driver through an ESP-IDF example

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Build a native ESP-IDF example with one application-owned SPI device and caller-provided wiring.

## Source audit

Inspect the [architecture](../architecture.md), the reviewed ESP-IDF SPI master contract and the existing component registration.

## Complete implementation work

Use explicit board configuration, bounded queues and DMA-compatible buffers. Handle reset and completion races. Keep any selected stack adapter in the consuming application. Check the driver independently of the stack.

## Verification and exit criteria

Build the core and example for ESP32-S3 first. Repeat on other declared targets where available. Compile an isolated package consumer and compare exported files. Retain all host tests.

## Documentation and delegation

Record SDK, compiler, configuration and exact target results. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `idf-consumer`.
