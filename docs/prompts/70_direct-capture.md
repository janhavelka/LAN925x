# 70 — Qualify a bounded direct SPI profile on LAN9253 or LAN9254

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [43](43_direct-parity.md), [58](58_fixture-admission.md)

## Source audit

[Direct timing](../spi.md#direct-timing), [WAIT_ACK hazards](../hardware.md#port-and-strap-review) and direct parity report for the exact build.

## Fixture and procedure

Require 0x82, external EEPROM and a port, event handling and exerciser verified
for this direct subset. Reuse the methods of cases 59–65 for applicable startup,
core, guarded image, event, clock and recovery operations, one case per run. Use
direct frames and ranges. No compatibility commands. Require the corresponding
software results for each case. Keep a per-case checklist and resume incomplete
work.

## Acceptance tests

Capture both address bytes and their control bits, any FASTREAD length bytes,
dummy and idle intervals, status bytes, lane direction, WAIT_ACK polarity or
worst-case fixed delays, final write completion and recovery. Reject invalid
alignment before CS. Exercise a legal boundary, an enabled upper region if any,
reset and timeout. Compare each observed interval to the exact instruction and
location. Block any feature with missing timing proof.

## Review and checkpoint

Independently decode one successful and one interrupted exchange. Exclude
untested instructions and profiles from any direct-mode claim.

Record `direct-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
