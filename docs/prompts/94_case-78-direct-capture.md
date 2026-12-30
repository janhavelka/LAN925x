# Case 78 — Qualify direct SPI on LAN9253 or LAN9254

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](../reports/prompt_40.md), [53](../reports/prompt_53.md), [65](94_case-65-fixture-admission.md)

## Source audit

[Direct timing](../spi.md#direct-timing),
[WAIT_ACK hazards](../hardware.md#port-and-strap-review) and the direct parity
report for the exact build.

## Fixture and procedure

Use a board with `0x82` and an external EEPROM. Start with the static FASTREAD
profile at 10 to 12 MHz. Repeat the methods of the wire, startup, RAM,
manager, interrupt and clock captures as separate cases with direct frames.
Interrupt only a transfer that the recovery table can clear. The faster
options have their own [case 79](94_case-79-rates-capture.md).

## Acceptance tests

Capture address control bits, length bytes, dummy and idle time, final write
completion and recovery. Compare each interval with the planner.

## Review and checkpoint

Decode one successful and one interrupted exchange independently. Exclude
untested instructions from the direct-mode claim.

Record `direct-profile` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
