# 30 — Observe PHY identity, link and error evidence

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [29](29_mii-management.md)

## Source audit

[PHY side effects](../reference/register-catalog.md#side-effects-to-account-for),
[port straps](../hardware.md#port-and-strap-review) and the PHY interrupt
table on 52 p. 129.

## Implementation and limits

Provide ESC-side observation first: per-port receive, forwarded and lost-link
counters, the single processing unit counter, and PHY Port Status
`0x0518–0x051A`, valid only while MI link detection in `0x0510[2]` is active.
Provide PHY identity, link, negotiated mode and symbol errors through MII.

Name the consuming reads. Register 1 holds latched bits and its read also
releases link-down and remote-fault interrupts. Register 29 clears interrupt
sources. The ESC core may poll the same registers while link detection is
active, so one clean read cannot exclude a link flap. The polarity bit applies
to 10BASE-T only and no resolved MDI state is documented. Report both as
unavailable at 100 Mb/s. Provide an explicit update of the PHY interrupt mask.
The latched error bits 3 and 5 of the PHY Port Status bytes can be cleared by
a PDI that owns the MI interface (52 p. 268, 53 p. 339). Offer that as a named
operation under the management claim. Configuration and recovery policy stay
with the caller.

## Acceptance tests

Verify a link flap between status reads preserves first and current evidence.
Test wrapping versus saturating counts, a missing port, different A/B results
and a lost clear-on-read interrupt. Prove a normal status query leaves
consuming fields alone and writes nothing. Clear one port status error without
touching the other port and refuse the clear without ownership.

## Review and checkpoint

Compare register local effects with the transport's implicit claim and
watchdog effects.

Record `phy-observations` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
