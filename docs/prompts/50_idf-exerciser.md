# 50 — Build a native ESP32-S3 chip exerciser and console

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [48](48_fixture-runner.md), [49](49_idf-port.md)

## Source audit

[ESP32-S3 constraints](../reference/esp-idf.md) and [component builds](../../examples/README.md).

## Implementation and limits

Create a separate opt-in ESP-IDF application using the shared cases, CLI and one
application-owned port. Require explicit wiring, silicon revision, external
EEPROM profile, safe reset circuit and actual board ceiling. Build 20 MHz READ
and 40 MHz FASTREAD configurations within declared limits. Retain the existing
offline example. Keep SPI out of ISRs and avoid hardcoded product profiles.

## Acceptance tests

Build an ESC-only image with the pinned SDK, an omitted-device image and the
isolated component client. Compare map files for driver and CLI inclusion.
Exercise no-board boot, invalid pins and an unsupported frequency through a
non-I/O test seam. Repeat on other declared targets where possible. Record
compiler, SDK and image identity. No flash or hardware claim.

## Review and checkpoint

Audit that compilation cannot select a real board, start traffic or energize an
output without explicit configuration.

Record `idf-exerciser` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
