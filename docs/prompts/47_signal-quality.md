# 47 — Measure the PHY signal quality on LAN9253 and LAN9254

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [14](14_reset-recovery.md), [45](45_phy-mmd.md)

## Source audit

Signal quality index on 53 pp. 199–202 and 54 pp. 220–223, the DCQ registers
in MMD 30 (53 pp. 255–260, 54 pp. 276–281) and
[the conflict list](../hardware.md#documentation-conflicts-and-errata).

## Implementation and limits

Add separately compiled operations to prepare the measurement, start a capture
and read mean square error, its worst value, the quality index from 0 to 7,
its worst value and peak error for one PHY. Return raw values with their own
validity rule. In both mean square error values bit 9 at 1 means invalid. Peak
error is valid from 0 to 63, invalid from 64 to 254 and not ready at 255. The
quality index has no validity indication.

Preparation follows the documented order on **both** PHYs: PHY_TSTCNTL
`0x0400`, `0x0000`, `0x0400`, then PHY_TSTWRITE `0x7200`, then PHY_TSTCNTL
`0x4401`. Square mode, filter, scale and thresholds take effect only when
`sqi_enable` changes from 0 to 1, and its default is 1. Clear it in
PHY_DCQ_CFG first, then write it as 1 together with these fields. Start each
capture in PHY_DCQ_CTL. The text names PHY_DCQ_CFG for the capture bit, while
every register description names PHY_DCQ_CTL.

Two addresses are uncertain. The code comment in the data sheet puts
PHY_TSTCNTL at register 20 of the PHY. A general note places all registers of
the section in MMD 30, where index 20 is the read-only peak error. No table
lists PHY_TSTWRITE at all. Use PHY register 20 for PHY_TSTCNTL and require the
caller to declare the address of PHY_TSTWRITE. Without that declaration refuse
before any traffic. Never try addresses to find it. Put the exact question for
Microchip into the conflict list. The missing address does not block this
prompt.

The data sheets describe no way out of the test mode. Report it as active
until a PHY reset, which is the expected but unconfirmed exit.

Build option `LAN925X_ENABLE_SIGNAL_QUALITY`, off by default.

## Acceptance tests

Check the exact writes on both PHYs. Refuse 52, a missing address and a
capture without preparation. Lose a reply in the middle of the sequence and
require a PHY reset and a new start. The data sheets document no exit from the
test mode, so mark that recovery bench-unverified. Test an invalid value, the
maximum of 511 and peak error codes 64 and 255, a configuration write without
the 0 to 1 change and a worst value that restarts with each capture. Record
that the chapter text ties this restart to a read of the value instead. Prove
that the passive snapshot and a default build never enter the test mode.

## Review and checkpoint

Compare the sequence and every DCQ field with the original PDF pages of both
parts. Mark the whole module bench-unverified until
[prompt 75](75_phy-capture.md).

Record `signal-quality` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
