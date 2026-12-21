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

`exchange` returns only after the transaction, CS release and cleanup
have retired, as [`SpiTransfer`](../../include/LAN925x/HostProbe.h) states.
The [SDK review](../reference/esp-idf.md#a-timeout-leaves-work-to-finish)
lists waits that cannot meet that. Give a finite recovery argument for the
chosen SDK path or record `BLOCKED`. A design that returns with work in
flight needs a separately reviewed API. Never reinterpret `SpiTransfer`.

## Verification and exit criteria

Build for ESP32-S3 first with the ESP-IDF revision pinned in the [workflow](../../.github/workflows/ci.yml). Exercise an ESC-only profile with no ADC or other fieldbus dependency. Verify that omitting the ESC removes the binding and dependency. Repeat on other declared targets where available. Compile an isolated package consumer and compare exported files. Retain all host tests.
Script contention, queue saturation, lost or late completion, reset,
storage reuse and cleanup failure through the adapter. For DMA add
misaligned storage, allocation failure and the short seven-byte frame.
A build alone does not prove the bound. Physical contention and latency
belong to [stage 8](8_bench.md). Also compile the portable core in a
PlatformIO Arduino-ESP32 consumer on ESP-IDF 5.5 for ESP32-S3 with
`-std=gnu++17 -fno-rtti`, as Arduino-hosted nodes build it.

## Documentation and delegation

Record SDK, compiler, configuration and exact target results. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `idf-consumer`.
