# 7 — Exercise the driver through an ESP-IDF example

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Build a native ESP-IDF example with one application-owned SPI device and caller-provided wiring.

## Source audit

Inspect the [architecture](../architecture.md), [ESP-IDF SPI driver review](../reference/esp-idf.md)
and the existing component registration. Check the exact SDK source for
indefinite waits and retained buffers after a timeout.

## Complete implementation work

Retain the [offline consumer](../../examples/README.md) as a separate build. Exercise the real driver with explicit board configuration and a bounded synchronous adapter. For a queued or DMA path also prove buffer compatibility, ownership and retirement after a late return. Handle reset and completion races. Keep the stack adapter in the consuming application.

## Verification and exit criteria

Build for ESP32-S3 first. Exercise an ESC-only profile with no ADC or other fieldbus dependency. Verify that omitting the ESC removes the binding and dependency. Repeat on other declared targets where available. Compile an isolated package consumer and compare exported files. Retain all host tests.

## Documentation and delegation

Record SDK, compiler, configuration and exact target results. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `idf-consumer`.
