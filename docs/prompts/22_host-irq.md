# 22 — Configure host IRQ and acknowledge selected causes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md)

## Source audit

[Interrupt path](../reference/events-and-clocks.md#follow-the-interrupt-to-its-source)
and the IRQ_CFG, INT_STS and INT_EN tables on 52 pp. 57–61 and 53/54 pp.
64–67.

## Implementation and limits

Add named operations for IRQ routing, polarity, output type, enable, status
and explicit clear masks. Cover the de-assertion interval in IRQ_CFG bits
31–24 with its clear and status bits 14 and 13, and the raw IRQ state in bit
12. A nonzero interval delays the next assertion of every source except PME,
so it affects the recheck loop. The clock output test puts the crystal clock
on the IRQ pin. Offer it as its own operation. The caller must declare that no
interrupt input is connected, and the previous IRQ settings must be restored
on request.

Preserve a raw snapshot. Separate read-only reflected sources from
write-one-to-clear events and deliberate software IRQ generation. INT_STS bit
17 clears only after its sources in PMT_CTRL, and the PHY bits clear at the
PHY. Expose configured 53/54 address-phase event and dummy status samples as
earlier observations only. Require caller-provided wiring and mode.

## Acceptance tests

Script masked and simultaneous causes. Clearing the ready event must spare
unrelated pending flags and never write bit 0 as an acknowledgement. Verify
missing optional status, stale early status, an active de-assertion interval,
software IRQ isolation and a short clear. Test that disabled wiring causes no
pin configuration and that the clock output is refused without its
declaration.

## Review and checkpoint

Independently classify every INT_STS and INT_EN bit by effect, including
reserved values.

Record `host-irq` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
