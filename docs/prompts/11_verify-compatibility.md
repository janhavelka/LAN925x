# 11 — Validate the loaded configuration before opening SPI 0x80

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [8](8_startup-recipe.md), [9](9_access-state.md), [10](10_csr-read.md)

## Source audit

[Startup order](../spi.md#cold-start-and-register-spaces) and
[core validation fields](../reference/registers.md#address-spaces-and-readiness).

## Implementation and limits

Connect discovery, the closed recipe and indirect reads into one startup
operation. Fail contradictory declarations before traffic. Keep one ownership
interval, reset generation and overall deadline. Only the required
read-command writes are legal after ID match. Preserve raw failed fields.
Declare ready only after the final check. Keep general writes and image
traffic closed on failure.

Waiting for READY and for the EEPROM load can take longer than one bus slot.
Offer bounded start and check calls that return `Pending` between polls, plus
a blocking wrapper built from them.

## Acceptance tests

Script all three models. Confirm the capability bytes `03 04 04` or
`08 08 08`, the mandatory DL and EEPROM masks and the 53/54 configuration
bits. Replay all recipe failures at the wire boundary. Invalidate between
probe and first CMD, between CMD and DATA and on the last DATA return. Exhaust
polls with frozen time. Show the same outcome from stepped and blocking calls.
Count calls and prove zero PRAM commands or general writes after failure.

## Review and checkpoint

Compare against an independent ordered trace and inject a matching chip with
the wrong PDI or address strap.

Record `validated-compatibility` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
