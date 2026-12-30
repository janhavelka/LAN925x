# Case 82 — Qualify Beckhoff SPI on LAN9253 or LAN9254

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](../reports/prompt_40.md), [61](../reports/prompt_61.md), [65](94_case-65-fixture-admission.md)

## Source audit

[Interface choice](../spi.md#choose-a-host-interface-before-issuing-traffic),
the ET1100 chapter named in [prompt 61](../reports/prompt_61.md) and the
fitted EEPROM image.

## Fixture and procedure

Use a board whose EEPROM selects `0x05` and confirm the image with an external
reader. Repeat identification, startup, register, process RAM and event cases.
Start at a low clock and raise it in steps up to the qualified limit. Test the
SPI mode and sample mode loaded from the image.

## Acceptance tests

Compare address bytes, event bytes, wait byte and final byte with the host
vectors. Measure the time a read needs without the wait byte and the interval
between accesses, because Microchip gives neither. Provoke a missing final
`FF` on a harmless register and read `0x030D` and `0x030E`. Confirm that a
Microchip SPI declaration is refused on this board.

## Review and checkpoint

List each ET1100 value that the measurement confirmed for the Microchip part
and each one that differs.

Record `beckhoff-profile` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
