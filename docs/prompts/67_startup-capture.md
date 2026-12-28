# 67 — Validate a loaded board through the startup recipe

Case under [campaign 89](89_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_verify-compatibility.md), [66](66_wire-capture.md)

## Source audit

[Readback map](../hardware.md#eeprom-and-initial-configuration) and
[identity fields](../reference/registers.md#identify-the-silicon-and-the-loaded-image).

## Fixture and procedure

Use the frozen startup image prepared in [86](86_campaign-baseline.md)
from [prompt 7](7_idf-port.md). Read the EEPROM with external
equipment and compare it with the declared image. Run the startup recipe with
stepped and blocking calls. Compare PDI, EEPROM status, ESC identity,
resources and Product ID straps with the external evidence. Record the raw
value of every field, including those the recipe only reports. Never program
the EEPROM here.

## Acceptance tests

Repeat over cold and warm starts. Give the verifier one wrong expected value
and see it refuse before image access. Measure the time from reset to ready
and the longest single call. Confirm by capture that only the documented read
commands were written.

## Review and checkpoint

Check word and byte offsets independently. State what the chip confirmed and
what the external reader confirmed.

Record `startup-readback` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
