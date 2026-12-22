# 65 — Measure loopback, cable tests and mode changes

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [45](45_phy-maintenance.md), [62](62_services-capture.md)

## Source audit

[Medium and rail checks](../hardware.md#rails-and-ethernet), PHY chapters and
[board selection](../reference/boards.md#selecting-a-fixture).

## Fixture and procedure

Use one isolated port at a time and an identified partner. Exercise forced
mode, both loopbacks, TDR on open and shorted cables of known length and
matched length on an active link. Check on the wire whether the ESC core
rewrites the PHY with link detection on and off.

## Acceptance tests

Measure link transitions, test time, raw result and restoration. Keep the
companion port's link and counters under observation. Verify the refusals for
link state and link detection. Do not extend distance accuracy to other
cables.

## Review and checkpoint

Compare the results with independently measured cable properties.

Record `phy-measurements` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
