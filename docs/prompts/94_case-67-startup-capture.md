# Case 67 — Validate a loaded board through the startup recipe

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](../reports/prompt_11.md), [66](94_case-66-wire-capture.md)

## Source audit

[Readback map](../hardware.md#eeprom-and-initial-configuration) and
[identity fields](../reference/registers.md#identify-the-silicon-and-the-loaded-image).

## Fixture and procedure

Use the fixture image built in [89](89_fixture-configuration.md) and
frozen in [93](93_integrated-rehearsal.md) for the [startup procedure](../reports/prompt_86.md)
from [prompt 7](../reports/prompt_7.md). Read the EEPROM with external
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
