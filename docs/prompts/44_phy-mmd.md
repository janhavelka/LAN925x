# 44 — Access reviewed extended PHY registers

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [30](30_phy-status.md)

## Source audit

[Microchip PHY chapters](../reference/README.md), MMD tables starting on 52 p.
175, 53 p. 235 and 54 p. 256, and signal quality sections on 53 p. 199 and 54
p. 220.

## Implementation and limits

Add typed MMD selectors and the address and data sequence under one management
claim. Keep device number, index, mode and rights distinct. Refuse the Energy
Efficient Ethernet group, whose counter clears on read, and any selector
outside the reviewed list.

Signal quality on 53/54 stays refused. Its procedure writes PHY_TSTCNTL and
PHY_TSTWRITE, which neither register table lists. MMD 30 index 20 is the
read-only Peak MSE register. Text and table also disagree about the capture
bit. Record the exact question for Microchip in
[the conflict list](../hardware.md#documentation-conflicts-and-errata). A
confirmed answer justifies a new stage. The gap does not block this one.

## Acceptance tests

Alternate banks on both PHYs. Inject an interruption between address and data,
a stale selector, a 53/54 field on 52 and an unsupported device number.
Require a new selection after any loss. Prove that a signal quality request
produces no traffic.

## Review and checkpoint

Check which banks each exact model documents and compare every selector with
its access column.

Record `phy-mmd` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
