# 42 — Encode and check the ESC configuration area for every PDI

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [8](8_startup-recipe.md), [39](39_standalone-checks.md)

## Source audit

EEPROM configurable registers on 52 pp. 201–202, 53 pp. 268–269 and 54 pp.
289–290, the register descriptions of `0x0140–0x0153` and `0x0982`, digital
I/O on 52 pp. 198–200, 53 pp. 263–266 and 54 pp. 284–287, and
[image requirements](../hardware.md#eeprom-and-initial-configuration).

## Implementation and limits

Add an optional offline module that encodes, decodes and compares EEPROM words
0 to 7 for one declared part and PDI. These words are the part of an image
that the chip itself consumes: PDI selection, ESC configuration, `0x0150` and
`0x0152`, SYNC and LATCH pins, pulse length, station alias and ASIC
configuration. The meaning of `0x0150` and `0x0152` depends on the PDI. Cover
all of them: digital I/O, Microchip SPI, Beckhoff SPI and the parallel modes
of each part. Report reserved bits and register bits that the EEPROM does not
load.

A chip in digital I/O mode (`0x04`) has no host interface, so no driver call
can reach it. This module is the library's whole share of that mode. Include
output update and input sample events, watchdog behavior, bidirectional mode,
OUTVALID mode and polarity, and the direction of each pin pair. LAN9252 and
LAN9253 have 16 digital pins, LAN9254 has 32. Add the pin map per part.

The data sheets report a checksum error for this area and give neither the
place of the checksum nor its algorithm. It is a CRC-8 with polynomial `07h`
and start value `FFh` over bytes 0 to 13, stored in byte 14, the low byte of
word 7. This was checked against eight
[published EEPROM images](https://github.com/OpenEtherCATsociety/SOES/tree/28459b2cb65853fcb67985c83d3e3540a18cdf4a/applications).
Two vectors are `80 06 81 06` and ten zero bytes with result `CD`, and `80 02`
and twelve zero bytes with result `C6`.

Keep identity, mailbox settings, SII categories, PDOs, ESI files and file
formats with the caller. This module performs no EEPROM access.

Build option `LAN925X_ENABLE_CONFIG_AREA`, off by default.

## Acceptance tests

Compare hand-made words for each PDI and part in both directions. Reject
`0x05`, `0x82` and `0x90–0x97` on 52, demultiplexed modes on 52 and 53,
reserved bits, a wrong checksum and swapped bytes. Report a digital I/O image
as one without a host interface. Show that a build without the module is
unchanged.

## Review and checkpoint

Recompute both checksum vectors by hand or with a separate script. Compare
each bit with the PDI-specific register description and not only with the
summary table.

Record `config-area` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
