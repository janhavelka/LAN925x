# 67 — Measure integrated PHY controls and diagnostics

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [33](33_phy-maintenance.md), [60](60_startup-capture.md)

## Source audit

[Medium and rail checks](../hardware.md#rails-and-ethernet), PHY chapters and [board selection](../reference/boards.md#selecting-a-fixture).

## Fixture and procedure

Use an isolated, identified link partner on one port at a time. Compare MII
arbitration, PHY identification, link status, polarity, negotiated or forced
mode and error observations against the partner. Check supported extended
addressing. With a maintenance grant exercise loopback and documented cable
tests against known standards or faults. Separate matched length from open and
short TDR cases and check both pair selections and link prerequisites.

Run 53/54 signal quality as a separate case only with permission for both PHYs
and stage 32 setup and restoration evidence. Capture the DCQ trigger, current
and worst-since-read results and changes on both ports.

## Acceptance tests

Measure link transitions, latched indications, test time, raw diagnostic result
and recovery. Verify wrong-port and conflicting-owner refusal. Check the
companion port and preserve its counters. Restore and verify configuration
before reconnecting. Do not extrapolate distance accuracy to other media.

## Review and checkpoint

Reconcile physical connector, logical port and PHY address. Compare results with
independently measured cable properties.

Record `phy-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
