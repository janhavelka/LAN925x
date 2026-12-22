# 41 — Run the console on Arduino-hosted ESP32-S3

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [37](37_console.md)

## Source audit

[ESP32-S3 constraints](../reference/esp-idf.md),
[example conventions](../../examples/README.md) and
[package inputs](../../library.json).

## Implementation and limits

Add `examples/02_arduino_bringup_cli/` on a pinned Arduino-ESP32 environment
based on ESP-IDF 5.5, with an Arduino SPI and clock adapter, explicit
build-time pins and the shared console. Compile with `-std=gnu++17 -fno-rtti`.
Keep the global SPI object, `delay` and `Serial` inside the example. Arduino's
blocking transfer reports no error or retirement status. Name that limit in
the adapter and mark its results as console evidence only. Bench qualification
uses the ESP-IDF port.

## Acceptance tests

Build through the repository PlatformIO wrapper with the CI versions. Run the
shared adapter tests on the host. Confirm a boot without a board declaration
stays silent and that the package extraction builds outside the checkout.

## Review and checkpoint

Confirm that the portable core and the package manifest gained no Arduino
dependency.

Record `arduino-console` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
