# 24 — Distinguish PDI and process data watchdogs

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md)

## Source audit

[Watchdog register and counter rules](../reference/events-and-clocks.md#two-hardware-watchdogs-and-a-separate-application-deadline).

## Implementation and limits

Decode the divider, both programmed counts, DL state, process watchdog status
and saturation counters. Preserve raw configuration and uncertainty about zero
counts. Require explicit access to the acknowledging status byte `0x0440`.
Explain which diagnostic calls can restart the PDI timer. Leave network-side
settings, counter clears, application deadlines and reactions with the owner.

## Acceptance tests

Confirm divider 2498 and count 1000 produce 100 ms. Vary one watchdog while
the other runs. Test disabled or ambiguous status, saturation at 255, peer
reset of both counters and a fault during `0x0440`. Ensure an ordinary
snapshot does not steal AL event bit 6. Repeated accesses must never imply
fresh process data.

## Review and checkpoint

Check arithmetic extrema and reproduce the conflicting zero-count note against
all three editions.

Record `watchdog-status` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
