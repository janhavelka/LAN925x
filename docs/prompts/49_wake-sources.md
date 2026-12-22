# 49 — Configure PHY wake sources and PME

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [45](45_phy-mmd.md), [48](48_power-states.md)

## Source audit

[PHY and power sections](../reference/README.md) on 52 pp. 43–49, 132–135,
175–195, 53 pp. 51–59, 191–194, 235–260 and 54 pp. 51–59, 212–215, 256–281.

## Implementation and limits

Implement wake masks and caller-supplied filter data for energy or link
change, magic packet, broadcast, address match and the one 128-bit wake filter
in each PHY. All parts have the same sources. Energy wake needs energy-detect
power-down in the PHY, so provide that setting here. Separate arming,
observing the saved reason and acknowledging it. Clear the PHY event before
its status bit in PMT_CTRL.

LAN9252 has no PME pin and signals through IRQ. On 53/54 PME can use ERRLED,
WAIT_ACK, SYNC0/LATCH0 or SYNC1/LATCH1. Require the declared pin and refuse
one that the profile already uses.

Build option `LAN925X_ENABLE_WAKE`, off by default.

## Acceptance tests

Use independent matching and near-miss vectors for each source. Reject an
illegal filter length, bank or route before programming. Inject a lost final
enable, simultaneous causes, the wrong clear order and a reset before
acknowledgement. Default startup leaves the wake configuration alone.

## Review and checkpoint

Rebuild the filter field packing from the tables and check the CRC with an
outside test vector. The data sheets describe the algorithm and give no
numeric example. Record that the text gives two different reset rules for the
wake registers (52 p. 179, 53 p. 242).

Record `wake-sources` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
