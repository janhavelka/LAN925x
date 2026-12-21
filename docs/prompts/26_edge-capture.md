# 26 — Configure and consume hardware LATCH captures

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md), [24](24_clock-observations.md)

## Source audit

[LATCH control and time registers](../reference/events-and-clocks.md#read-the-right-clock) and [mux constraints](../hardware.md#clock-and-capture).

## Implementation and limits

Implement owned edge selection and capture on each supported channel. Check PDI
versus network ownership and pin function. Keep pin state and pending flags
separate. Read the correct low byte first, preserve high data coherently and
report possible event consumption on short reads. Expose continuous overwrite
risk without constructing a software history.

## Acceptance tests

Exercise both edges on both channels and unequal high halves. Test continuous
capture with no single-event flag, an intervening edge, reset between halves and
a short transfer after the latch point. Reject an unassigned channel or active
SYNC conflict without I/O when known. Verify unrelated edges survive.

## Review and checkpoint

Check each capture address and consumed-event mask against the primary table.

Record `latch-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
