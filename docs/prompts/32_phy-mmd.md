# 32 — Access reviewed MMD fields and report signal quality

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [30](30_mii-management.md), [31](31_phy-status.md)

## Source audit

[Microchip PHY chapters](../reference/README.md), MMD tables starting on pp. 175 / 235 / 256 and Signal Quality Index sections on pp. 199 / 220 of the larger parts.

## Implementation and limits

Add reviewed MMD selectors and address/data sequencing under one management
claim. Keep device number, index, mode and access rights distinct. Report
supported signal quality readings with raw values, units or documented scale and
validity conditions. Keep Ethernet signal quality distinct from the quad SPI
interface. No arbitrary MMD console access.

Treat 53/54 signal quality as maintenance. Verify §10.2.14 for the required A
and B test-bus preparation. Require authorization for both PHYs or refuse the
operation. Separate DCQ capture from the consuming read of current and worst
quality since last read. Never run this from passive diagnostics.

## Acceptance tests

Alternate banks on both PHYs. Inject an interruption between address and data, a
stale selector, a read of an unavailable field on 52 and an unsupported device
number. Require re-selection after loss. Validate the signal quality field
endpoints and invalid link conditions against independent fixtures. Interrupt
setup after the first port. Preserve both recovery obligations.

## Review and checkpoint

Check which bank and signal-quality capabilities each exact model advertises.

Record `phy-mmd` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
