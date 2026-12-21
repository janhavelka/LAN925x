# 63 — Measure IRQ handling and the two watchdogs independently

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [23](23_watchdogs.md), [60](60_startup-capture.md)

## Source audit

[Routing and watchdogs](../reference/events-and-clocks.md#two-hardware-watchdogs-and-a-separate-application-deadline) and the approved board IRQ circuit.

## Fixture and procedure

Exercise routed host and AL sources singly and together. Capture polarity,
assertion, ISR signal, first CS, acknowledgement and recheck under a repeated
event. With the fixture peer, verify divider, counts, enabled sources and
baseline status and counters. Stop one refresh source while maintaining the
other. Inhibit outputs throughout.

## Acceptance tests

Measure each expiry from its actual last qualifying access. Avoid diagnostics
that restart a stopped PDI timer. Compare counters, reported status, pin state
and recovery after each run. Include a masked source and an already asserted
line. Keep zero-count behavior unclaimed without separate revision evidence.

## Review and checkpoint

Annotate every qualifying access on the trace. Distinguish a missing edge from a
cleared or masked event.

Record `interrupt-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
