# 45 — Access reviewed extended PHY registers

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [30](30_phy-status.md), [39](39_standalone-checks.md)

## Source audit

[Microchip PHY chapters](../reference/README.md), MMD tables starting on 52 p.
175, 53 p. 235 and 54 p. 256, and signal quality sections on 53 p. 199 and 54
p. 220.

## Implementation and limits

Add typed MMD selectors and the address and data sequence under one management
claim. Keep device number, index, mode and rights distinct. Refuse any
selector outside the reviewed list.

Cover the Energy Efficient Ethernet group on 53/54 too. LAN9252 documents no
such registers. It consists of capability, own and partner advertisement, the
wake error counter in MMD 3, which clears on read, and the enable bit in the
PHY's EDPD configuration register. Set the enable bit before the advertisement
(53 p. 250 Note 25). The data sheets say EtherCAT does not use it, so keep the
enable and advertisement writes behind their own build option and off by
default. [Prompt 47](47_signal-quality.md) adds the 53/54 signal quality
registers on this access path.

Wake registers belong to [prompt 49](49_wake-sources.md). Name the owner of
every documented selector.

Build option `LAN925X_ENABLE_PHY_MMD`, off by default.

## Acceptance tests

Alternate banks on both PHYs. Inject an interruption between address and data,
a stale selector, a 53/54 field on 52, an advertisement without the enable bit
and an unsupported device number. Require a new selection after any loss. Show
that a passive read never touches the wake error counter and that a default
build cannot enable Energy Efficient Ethernet.

## Review and checkpoint

Check which banks each exact model documents and compare every selector with
its access column.

Record `phy-mmd` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
