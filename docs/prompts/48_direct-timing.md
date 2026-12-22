# 48 — Plan direct SPI commands and their internal waits

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [6](6_host-framing.md), [8](8_startup-recipe.md)

## Source audit

[Direct timing](../spi.md#direct-timing), §§9.2–9.3 with tables 9-1 to 9-4 on
[53 and 54](../reference/README.md). AN3621 tables 3 and 7 cover offsets and
PDIs only.

## Implementation and limits

Build an offline planner for `0x82`. The data sheets allow access with fixed
dummy cycles at a sufficiently slow clock (53 p. 173, 54 p. 194). With default
dummy settings the first FASTREAD data word needs 610 ns over 9 clocks, so the
limit is 14.75 MHz. READ has no dummy cycles and its first byte limits the
clock to about 2.7 MHz. Work out the limits for following words, byte-buffered
writes and a partial final word.

The first supported profile is FASTREAD at 10 to 12 MHz on an opaque port with
the default dummy count and no WAIT_ACK. Refuse a payload above 127 bytes. The
two-byte length starts there and the first port sends 64 bytes per frame, so
no planned capture covers it. Return the minimum idle time after each write,
at least 250 ns plus 80 ns for each further internal byte. Treat WAIT_ACK,
clock pauses and SETCFG as later rate improvements. SETCFG carries 39 data
bytes. Tables 9-1, 9-2 and 9-3 agree on that count and only the labels in the
figures differ. Add its encoder but keep its use refused until
[stage 68](68_direct-capture.md) reads the result back.

## Acceptance tests

Reject 52, invalid windows, continuous READ at 20 MHz and default FASTREAD
above its limit. Test both sides of 370, 610, 250 and 490 ns and refuse a
length of 128. Test the encoder on its own for 127, 128 and 16,383. Never
infer timing from a successful ID read.

## Review and checkpoint

Recalculate each limit by hand from the figures with the actual clock.

Record `direct-timing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
