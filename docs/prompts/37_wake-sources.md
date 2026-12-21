# 37 — Configure supported PHY wake sources and inspect PME

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [32](32_phy-mmd.md), [36](36_power-states.md)

## Source audit

[PHY and power sections](../reference/README.md) on pp. 43–49, 132–135, 175–195 for 52 and pp. 51–59, 191–194, 235–260 or 212–215, 256–281 for 53/54.

## Implementation and limits

Implement reviewed wake masks and caller-supplied filter parameters where
supported. Account for energy or link change, magic packet, broadcast, address
match and wake filters by model. Separate arming, observing a saved wake reason
and acknowledging it. Check PME mux and drive. External packet generation
belongs to test equipment. No network listener or wake policy.

## Acceptance tests

Use independent matching and near-miss vectors for each supported source. Reject
illegal filter length, bank, route or medium before programming. Inject a lost
final enable, simultaneous causes and reset before acknowledgement. Preserve
evidence and never clear someone else's cause. Default startup must leave wake
configuration alone.

## Review and checkpoint

Reconstruct filter field packing, status effects and mux exclusions
independently.

Record `wake-sources` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
