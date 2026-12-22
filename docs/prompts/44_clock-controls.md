# 44 — Expose the remaining PDI-owned clock settings

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [26](26_sync-pulses.md), [27](27_edge-capture.md), [39](39_standalone-checks.md)

## Source audit

[Clock registers](../reference/events-and-clocks.md#read-the-right-clock), 52
pp. 276–291, 53 pp. 347–362 and 54 pp. 369–384. Read the PDI column and the
notes for each field.

## Implementation and limits

Cover the fields that a host may write on 53/54: the system time comparison at
`0x0910`, System Time Offset `0x0920` and Delay `0x0928`, speed counter start
`0x0930` and filter depths `0x0934/5`. LAN9252 lists all of them as read-only
for the PDI. A PDI write to `0x0910` compares against the LATCH0 positive edge
time on 53/54. It does not set the clock. A write to `0x0930` or `0x0934`
clears System Time Difference, so discard cached observations after every
write.

No assignment bit is documented for these fields, so the caller declares that
the network leaves them to the host. Refuse all of them on 52. The caller
supplies each value. No control loop, drift filter or sync scheduler.

Add the SYNC start time `0x0990` as a separate build option for all parts
whose PDI column gives a write right. Its note allows a write only while
`0x0980[0]` is 0, although a host write to the other SYNC registers needs that
bit at 1. Each data sheet also contradicts itself on which Activation bit
extends a 32-bit start time: bit 4 in the register table, auto-activation in
the note at `0x0990`. Write all 64 bits so that no extension is needed, read
them back only while the unit is inactive and mark the operation
bench-unverified until [prompt 71](71_clock-capture.md).

Build option `LAN925X_ENABLE_CLOCK_CONTROLS`, off by default.

## Acceptance tests

Test every field with and without that declaration on all three parts and
compare with an independent rights table. Inject a lost reply after acceptance
and show that the difference value is invalid afterwards. Verify that no
default path performs a clock write.

## Review and checkpoint

Compare each write right with the original PDF page, because LAN9252 gives the
PDI different rights than 53/54.

Record `clock-controls` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
