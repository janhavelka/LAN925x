# 30 — Serialize management access to the two on-chip PHYs

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md)

## Source audit

[PHY address rules](../reference/register-catalog.md#which-index-to-use) and MII management tables on pp. 264–267, 335–338 and 357–360 in [device order](../reference/README.md).

## Implementation and limits

Implement one bounded management sequence under the same exclusive owner as CSR
traffic. Resolve PHY A/B from chip mode and checked straps. Validate assignment,
scan state, PDI claim, address, operation, busy, errors, data and release.
Separate read and permitted masked write paths. Restore prior state only when
ownership and completion are known. Never scan external addresses by default.

## Acceptance tests

Test PHY A at 0 and 2, B at 1, swapped port routing and rejection of an external
PHY as an integrated index. Refuse an unavailable claim or active conflict.
Simulate delayed data, a stuck command, management error, reset and failed
release. Preserve possible effects of a write with unknown completion.

## Review and checkpoint

Trace address selection through the sampled chip mode and compare the command
order with each MII table.

Record `mii-management` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
