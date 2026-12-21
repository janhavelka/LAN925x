# 24 — Read coherent distributed and buffer event times

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [9](9_field-access.md)

## Source audit

[Clock and rollover vectors](../reference/events-and-clocks.md#read-the-right-clock) and [register effects](../reference/register-catalog.md#side-effects-to-account-for).

## Implementation and limits

Read the local DC time from its latching low byte first, then the upper DWORD
under the same owner. Add receive, processing and buffer-event observations with
explicit source, width, units and reset generation. Preserve the difference
between a coherent value and known synchronization. Accept an external validity
generation or report unknown. Never discipline time here.

## Acceptance tests

Use low `FFFFFFF0` and high `00000007`, advance 32 ns between reads and verify
the next sample crosses rollover. Reject a short half, relatch race, reset,
invalidated time base or expired pair. Keep 32-bit observations narrow. Lose
synchronization with a readable counter, then reacquire. Do not relabel old
values as current.

## Review and checkpoint

Check the latch point and width of each selected timestamp independently.

Record `dc-snapshots` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
