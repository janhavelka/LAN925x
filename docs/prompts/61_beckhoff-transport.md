# 61 — Add the Beckhoff SPI transport for PDI 0x05

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [53](53_direct-parity.md)

## Source audit

Beckhoff SPI on 53 p. 267 and 54 p. 288, its `0x0150` fields and error code on
53 pp. 268 and 327 and 54 pp. 289 and 349. The framing is defined only in the
[ET1100 data sheet](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_et1100_datasheet_v2i1.pdf),
section III, chapter 6.3, pp. III-55 to III-62.

## Implementation and limits

Add an optional transport for 53 and 54 behind the two seams. The mode is
direct mapped, so reuse the window sessions and RAM limits of
[prompt 52](52_direct-writes.md). Never send Microchip instructions in this
mode.

The values below come from a third-party copy of that chapter. Compare them
with Beckhoff's original and add edition and pages to the
[source index](../reference/README.md). If the original cannot be opened,
implement from these values, mark the module source-unverified and list the
open comparison. That does not block this prompt.

- The first byte carries A12–A5. The second carries A4–A0 and a 3-bit command.
  Command `110` announces a third byte with A15–A13, the real command and two
  zero bits. Two address bytes reach 8 KiB, so system registers from `0x3050`
  and process RAM from `0x2000` need three.
- Commands are `000` none, `010` read, `011` read with a wait byte and `100`
  write. The wait byte is `FF`.
- During the address bytes the chip returns AL event request bytes `0x0220`,
  `0x0221` and `0x0222`. Report them as earlier observations.
- A read needs 240 ns after the last address byte, or the wait byte. The host
  sends `FF` with the last data byte of a read to stop the prefetch.
- After a faulty access registers ignore the written data but process RAM may
  still change, and `0x030D` counts up.

Use reads with the wait byte first. The ET1100 limits are 20 MHz, 240 ns after
an access shorter than two bytes and 15 ns otherwise. Microchip gives no
timing for this mode, so mark the limits as an assumption. Append a defaulted
SPI mode and data sample setting to the port declaration and compare them and
the CS polarity with `0x0150`. The status level before the first clock is not
visible to a normal SPI port. Read `0x030E` instead. Add the mode to the
example port as an option.

Build option `LAN925X_ENABLE_BECKHOFF_SPI`, off by default.

## Acceptance tests

Compare hand-made frames. A read of `0x0140` starts `0A 03 FF`. A read of
`0x3064` starts `83 26 2C FF`. Cover `0x1FFF` and `0x2000`, one byte and long
reads, a missing final `FF`, an early one, an incomplete byte and all four SPI
modes. Produce each fault bit of the Beckhoff layout in `0x030E`. Run the
direct parity suite and compare the results with `0x82`. Refuse 52 and a PDI
mismatch before CS or after the first safe read.

## Review and checkpoint

Recalculate address bytes and commands from Beckhoff's table without the
production encoder. List every value that rests on ET1100 alone.

Record `beckhoff-spi` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
