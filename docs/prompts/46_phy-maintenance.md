# 46 — Run loopback, cable tests and PHY mode changes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [14](14_reset-recovery.md), [30](30_phy-status.md), [39](39_standalone-checks.md)

## Source audit

[PHY and board constraints](../hardware.md#port-and-strap-review), cable
diagnostics on 52 p. 136, 53 p. 195 and 54 p. 216, loopback on 52 p. 140, 53
p. 202 and 54 p. 223, and link detection on 52 p. 205 and 54 pp. 293, 399.

## Implementation and limits

Expose separately compiled operations for PHY soft reset, which keeps NASR
bits, restart of autonegotiation, forced mode, near-end and connector
loopback, TDR and matched cable length. Require the port, medium and link
state from the caller.

The ESC core may rewrite the PHY. MI link detection sets registers and
restarts autonegotiation. Enhanced link detection restarts autonegotiation or
resets the PHY on all parts, and 53/54 document the Basic Control values it
writes. Read `0x0510[2]` and the enhanced link settings in `0x0141` first and
refuse when the core could undo the change. On 53/54 the HW_CFG
autonegotiation and Auto-MDIX disable bits can hold a fixed mode. TDR needs
autonegotiation and Auto-MDIX off and forced 100 Mb/s full duplex. Matched
cable length needs an active 100 Mb/s link, which is the opposite condition.

Offer start and check calls. Save the original settings and report whether
restoring them succeeded. Return raw fault type and distance. Check
[KB 000014918](../hardware.md#documentation-conflicts-and-errata) before
release.

Build option `LAN925X_ENABLE_PHY_MAINTENANCE`, off by default.

## Acceptance tests

Script an intact pair, open, short and inconclusive result, active link
detection, wrong medium and a busy test. Test a timeout, a chip reset and a
failed restore. Refuse matched length without a link and TDR with one. Prove
that no default build or passive diagnostic can start a test.

## Review and checkpoint

Compare commands with the separate A and B register tables.

Record `phy-maintenance` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
