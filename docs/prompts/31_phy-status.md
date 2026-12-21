# 31 — Observe PHY identity, link and error evidence

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [30](30_mii-management.md)

## Source audit

[PHY side effects](../reference/register-catalog.md#side-effects-to-account-for) and [port straps](../hardware.md#port-and-strap-review).

## Implementation and limits

Provide a passive observation and explicit consuming reads for PHY identity,
current and latched status, link mode, polarity, Auto-MDIX, symbol errors and
interrupt sources where defined. Include ESC per-port receive, forwarded,
processing and lost-link counters. Distinguish interface errors from link loss.
Provide an explicit owner update for the supported PHY interrupt mask. Test
unowned bits and ensure the update never consumes a pending source. Leave PHY
configuration selection and network recovery policy to the caller.

## Acceptance tests

Verify a link flap between status reads preserves first and current evidence.
Test wrapping versus saturating counts, a missing port, different A/B results
and a lost clear-on-read interrupt. Prove a normal status query leaves
destructive fields alone. Check that no grouped clear is issued to obtain a
baseline.

## Review and checkpoint

Compare register local effects with the transport's implicit claim and watchdog
effects.

Record `phy-observations` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
