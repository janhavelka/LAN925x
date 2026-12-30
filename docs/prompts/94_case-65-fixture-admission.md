# Case 65 — Admit one isolated board and its measurement limits

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [7](../reports/prompt_7.md)

## Source audit

[Fixture selection](../reference/boards.md#selecting-a-fixture),
[circuit checklist](../hardware.md#circuit-checklist),
[errata](../hardware.md#documentation-conflicts-and-errata) and the actual
schematic and assembly.

## Fixture and procedure

Before connecting, establish permission, exact case limits, inhibited loads,
supply isolation, probe loading, reference ground and independent recovery.
Identify device and silicon revision by markings, order codes and errata.
Establish the EEPROM image independently. Check power sources, jumpers,
competing hosts, strap loading, pin conflicts, signal direction and drive.
Check that JTAG, test and reserved pins are at their required levels.

## Acceptance tests

Verify [86](../reports/prompt_86.md) rejected an unknown field and a
conflicting pin offline. With permission measure rails, clock startup, reset width,
sampled straps and bus idle state and compare them with declared limits. Send
no SPI traffic. Record the instrument uncertainty.

## Review and checkpoint

Compare the pin map with the assembled board. Repeat with the debugger
attached if it will be used.

Record `fixture-record` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
