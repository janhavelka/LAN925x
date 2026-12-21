# 66 — Observe host timers and permitted GPIO and LED routing

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [34](34_host-timers.md), [35](35_pin-functions.md), [60](60_startup-capture.md)

## Source audit

[Port review](../hardware.md#port-and-strap-review), package pin tables and the actual LED and pull networks.

## Fixture and procedure

Choose one allowed mux configuration at a time. Measure the free-running counter
against an external interval, then GPT reload and pending indication. Observe
configured LED behavior, input changes and a permitted output on a benign load.
Check drive type, active level, reset straps and pin release.

## Acceptance tests

Check timer wrap, pending acknowledgement, direction, forbidden pin refusal and
restoration to the recorded initial state. Verify no change on IRQ, SYNC, MII,
EEPROM or other reserved pins. Repeat reset sampling after removing the load.

## Review and checkpoint

Correlate time units and electrical levels with independent captures. Check the
effect of multiplexing on each tested signal.

Record `pins-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
