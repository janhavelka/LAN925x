# 72 — Measure a Beckhoff SPI fixture transaction

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [54](54_beckhoff-vectors.md), [58](58_fixture-admission.md)

## Source audit

[PDI distinction](../spi.md#choose-a-host-interface-before-issuing-traffic), PDI 0x05 fixture vectors and actual EEPROM configuration.

## Fixture and procedure

Use a declared 53 or 54 board with independent confirmation of the Beckhoff
interface. Drive known reads, one permitted scratch change and a bounded wait
case from the dedicated endpoint. Capture address extension, event indication,
termination and direction changes.

## Acceptance tests

Verify transfer boundaries, wait behavior, event side effects and readback using
independent equipment. Check recovery after a controlled interruption and
restore the scratch value. Confirm the four-wire Microchip client refuses this
configuration without touching bus pins.

## Review and checkpoint

Compare raw bits with the documented transaction and reject any conclusion based
solely on a plausible reply.

Record `beckhoff-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
