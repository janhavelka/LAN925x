# 50 — Plan direct SPI commands and their internal waits

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [6](6_host-framing.md), [8](8_startup-recipe.md), [39](39_standalone-checks.md)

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
the default dummy count and no WAIT_ACK. Refuse a payload above 127 bytes in
this profile, because the two-byte length starts there. Return the minimum
idle time after each write, at least 250 ns plus 80 ns for each further
internal byte. Structure the planner by dummy count and wait method so that
[prompt 54](54_direct-rates.md) can add SETCFG, WAIT_ACK, clock pauses and
longer payloads.

Build option `LAN925X_ENABLE_DIRECT_SPI`, off by default.

## Acceptance tests

Reject 52, invalid windows, continuous READ at 20 MHz and default FASTREAD
above its limit. Test both sides of 370, 610, 250 and 490 ns. Accept a length
of 127 and refuse 128. Never infer timing from a successful ID read.

## Review and checkpoint

Recalculate each limit by hand from the figures with the actual clock.

Record `direct-timing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
