# 33 — Bound loopback, cable tests and PHY controls

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_reset-recovery.md), [31](31_phy-status.md), [32](32_phy-mmd.md)

## Source audit

[PHY and board constraints](../hardware.md#port-and-strap-review), cable diagnostic sections on pp. 136 / 195 / 216 and loopback on pp. 140 / 202 / 223 in the [data sheets](../reference/README.md).

## Implementation and limits

Expose individual reviewed PHY control, loopback and cable diagnostic operations
behind an explicit isolated maintenance grant. Require the exact medium, device
and compatible link state. Preserve original mode, bounded completion, raw fault
and distance indications and whether restoration is safe. Keep interpretation
within the documented range. Never start a disruptive test as part of health
polling. Separate matched cable length from TDR open and short cases.
Check [KB 000014918](../hardware.md#documentation-conflicts-and-errata)
and verify forced 100 Mb/s full duplex, disabled autonegotiation and
Auto-MDIX, and both pair selections as required by the device procedure.

## Acceptance tests

Script an intact pair, open, short and inconclusive result, invalid medium and a
busy test. Test timeout, reset and failed restore with subsequent work
inhibited. Require deliberate recovery after an unresolved command. Reject
unsupported loopback, polarity or crossover settings before changing link state.

## Review and checkpoint

Compare commands with separate A/B PHY register tables. Check that production
reads cannot start a cable test.

Record `phy-maintenance` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
