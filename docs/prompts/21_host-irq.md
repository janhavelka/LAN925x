# 21 — Configure host IRQ and acknowledge selected causes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md)

## Source audit

[Interrupt path](../reference/events-and-clocks.md#follow-the-interrupt-to-its-source) and [host timing](../spi.md#pin-and-register-timing).

## Implementation and limits

Add named operations for IRQ routing, polarity, output type, enable, status and
explicit clear masks. Preserve a raw snapshot. Separate read-only reflected
sources from write-one-to-clear events and deliberate software IRQ generation.
Expose configured 53/54 address-phase event and dummy status samples as earlier
observations only. Require caller-provided wiring and mode.

## Acceptance tests

Script masked and simultaneous causes. Clearing the ready event must spare
unrelated pending flags and never write bit 0 as an acknowledgement. Verify the
170 and 180 ns dependencies, missing optional status, stale early status,
software IRQ isolation and a short clear. Test that disabled wiring causes no
pin configuration.

## Review and checkpoint

Independently classify every INT_STS and INT_EN bit by effect, including
reserved values.

Record `host-irq` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
