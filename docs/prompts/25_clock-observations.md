# 25 — Read coherent distributed and buffer event times

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [12](12_field-access.md)

## Source audit

[Clock and rollover vectors](../reference/events-and-clocks.md#read-the-right-clock),
52 pp. 276–291, 53 pp. 347–362 and 54 pp. 369–384.

## Implementation and limits

Read the DC system time from its latching low byte first, then the upper DWORD
under the same owner. Offer a separate low 32-bit read, which stacks poll. Add
receive, processing and buffer event observations with source, width, units
and reset generation. Tag every value as local time (`0x0900–0x0908`,
`0x0918`, `0x09F0–0x09FF`) or system time (`0x0910`, latch, start and
next-SYNC times).

Buffer event times depend on the latch bits the network sets in each manager's
Activate byte. They default to off. Decode the sign of System Time Difference
`0x092C` per part. Bit 31 clear means greater than or equal on 52 and smaller
on 53/54. Keep the raw value. Preserve the difference between a coherent value
and known synchronization. Never discipline time here.

## Acceptance tests

Use low `FFFFFFF0` and high `00000007`, advance 32 ns between reads and verify
the next sample crosses rollover. Reject a short half, relatch race, reset and
expired pair. Keep 32-bit observations narrow. Test both `0x092C` polarities
on all parts. Give the two time bases different types with no arithmetic
between them. Do not relabel old values as current.

## Review and checkpoint

Check the latch point, width and time base of each selected timestamp
independently.

Record `dc-snapshots` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
