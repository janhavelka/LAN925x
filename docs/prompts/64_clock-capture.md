# 64 — Measure distributed clock reads, SYNC and LATCH

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [25](25_sync-pulses.md), [26](26_edge-capture.md), [27](27_clock-controls.md), [60](60_startup-capture.md)

## Source audit

[Clock and capture](../hardware.md#clock-and-capture) and [time bases](../reference/events-and-clocks.md#read-the-right-clock).

## Fixture and procedure

Use approved clock equipment, external configuration and separate valid mux
settings. Compare system and local readings across wrap. Measure SYNC0 and SYNC1
pulses, direction and timing. Apply known edges to LATCH inputs with a
calibrated delay. Check permitted PDI controls separately when ownership allows.
Keep synchronization policy with the peer.

## Acceptance tests

Compare captured timestamps with physical edges including probe and cable delay.
Exercise rising, falling, a second pending edge, missing pulses and loss and
restoration of the time reference. Record jitter, gaps, rearm and
acknowledgement effects and uncertainty. Do not infer sample freshness.

## Review and checkpoint

Reconcile clock domains and observed edge order independently. Identify features
that cannot coexist on this board.

Record `clock-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
