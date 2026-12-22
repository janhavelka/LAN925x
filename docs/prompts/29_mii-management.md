# 29 — Serialize management access to the PHYs

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md)

## Source audit

[PHY address rules](../reference/register-catalog.md#which-index-to-use) and
MII management tables on pp. 264–267, 335–338 and 357–360 in
[device order](../reference/README.md).

## Implementation and limits

Implement one bounded management sequence under the same owner as CSR traffic,
with start and check calls. Resolve PHY A and B from chip mode and checked
straps. Validate assignment, PDI claim at `0x0516/0x0517`, address, operation,
busy, errors, data and release. Separate read and permitted masked write
paths. Restore prior state only when ownership and completion are known.

In three-port modes allow standard register access to the declared external
PHY address only (0 in mode `11`, 2 in mode `10`). Never scan addresses.
Refuse a write of the PHY address field in register 18, because the ESC core
would then lose its own management access to that PHY.

## Acceptance tests

Test PHY A at 0 and 2, B at 1, swapped port routing, a declared external PHY
and an undeclared address. Refuse an unavailable claim or active conflict.
Simulate delayed data, a stuck command, management error, reset and failed
release. Preserve possible effects of a write with unknown completion.

## Review and checkpoint

Trace address selection through the sampled chip mode and compare the command
order with each MII table.

Record `mii-management` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
