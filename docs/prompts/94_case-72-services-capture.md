# Case 72 — Check timers, pins, PHY status and EEPROM read

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [28](../reports/prompt_28.md), [30](../reports/prompt_30.md), [31](../reports/prompt_31.md), [32](../reports/prompt_32.md), [40](../reports/prompt_40.md), [67](94_case-67-startup-capture.md)

## Source audit

[Port review](../hardware.md#port-and-strap-review),
[medium and rails](../hardware.md#rails-and-ethernet), package pin tables and
the board's LED and pull networks.

## Fixture and procedure

Run four independent groups and record each. A group without its equipment
stays an open row and does not block the others. Measure the free-running
counter and the general purpose timer, including the second expiry without a
new load, against an external interval. Observe LED overrides and one
permitted output on a benign load. Compare link, negotiated mode and error
counters with an identified partner while unplugging one port at a time. Have
the master hand the EEPROM to the host and read a few words with
[prompt 28](../reports/prompt_28.md), then compare them with the external reader.

## Acceptance tests

Check acknowledgement, direction, refusal of a forbidden pin and restoration
of the initial state. Record whether the chip accepted the EEPROM read command
and update its evidence note in either case. Verify wrong-port and
conflicting-owner refusal. Unplug and replug between two status reads and find
the latched evidence.

## Review and checkpoint

Match connector, logical port and PHY address. Compare time units and levels
with independent captures.

Record `service-readings` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
