# Case 70 — Measure interrupt service and both watchdogs

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [23](../reports/prompt_23.md), [24](../reports/prompt_24.md), [40](../reports/prompt_40.md), [67](94_case-67-startup-capture.md)

## Source audit

[Routing and watchdogs](../reference/events-and-clocks.md#two-hardware-watchdogs-and-a-separate-application-deadline)
and the board's IRQ circuit.

## Fixture and procedure

Use the notification path of [prompt 40](../reports/prompt_40.md). Exercise host
and AL sources singly and together. Capture assertion, ISR signal, first CS,
acknowledgement, de-assertion interval and recheck under a repeated event.
With the peer, configure both watchdogs and stop one refresh source while the
other continues.

## Acceptance tests

Measure each expiry from its last qualifying access. Avoid diagnostics that
restart a stopped PDI timer. Include a masked source, an already asserted
line, a deliberately lost edge and a nonzero de-assertion interval. With the
interrupt input disconnected, observe the crystal clock test output on the IRQ
pin. Keep zero-count behavior unclaimed unless measured on the exact revision.

## Review and checkpoint

Mark every qualifying access on the trace and separate a missing edge from a
cleared or masked event.

Record `interrupt-timing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
