# 54 — Model the distinct Beckhoff SPI interface

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [45](45_fixture-cases.md)

## Source audit

[Interface selection](../spi.md#choose-a-host-interface-before-issuing-traffic) and LAN9253/54 Beckhoff SPI sections in the [data sheets](../reference/README.md).

Pin a primary protocol reference for the actual framing. Check it against the
PDI configuration, status and error fields on the exact part. Block unsupported
vectors if the available documentation only names the interface.

## Implementation and limits

Implement fixture-only transactions for a declared PDI 0x05 on supported parts.
Account for address extension, command and status bits, wait states,
termination, event indication and permitted read and write spans. Use a separate
test endpoint with known wiring. Never fall back to Microchip instructions or
infer a PDI from a response.

## Acceptance tests

Drive the documented first, extended and last legal addresses. Inject early
termination, invalid command, stuck wait, reset, stale event and a suppressed
final byte. Prove 52 and unselected configurations refuse before CS and no
duplicate effect follows an ambiguous write.

## Review and checkpoint

Decode independent bit traces and identify which data and event fields survive
an interrupted frame.

Record `beckhoff-vectors` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
