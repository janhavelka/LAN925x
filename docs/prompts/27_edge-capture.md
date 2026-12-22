# 27 — Configure and consume hardware LATCH captures

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md), [25](25_clock-observations.md)

## Source audit

[LATCH control and time registers](../reference/events-and-clocks.md#read-the-right-clock)
and [mux constraints](../hardware.md#clock-and-capture). 52 p. 287, 53 pp.
262, 358.

## Implementation and limits

The chip always records both edges on each channel. Select only continuous or
single-event mode per edge. Neither edge can be disabled. Check PDI versus
network ownership and pin function. Keep pin state and pending flags separate.
Read the correct low byte first, preserve high data coherently and report
possible event consumption on short reads. Expose the overwrite risk of
continuous mode without building a software history.

## Acceptance tests

Exercise both edges on both channels and unequal high halves. Test continuous
capture with no single-event flag, an intervening edge, reset between halves
and a short transfer after the latch point. Reject an unassigned channel or
active SYNC conflict without I/O when known. Verify unrelated edges survive.

## Review and checkpoint

Check each capture address and consumed-event mask against the primary table.

Record `latch-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
