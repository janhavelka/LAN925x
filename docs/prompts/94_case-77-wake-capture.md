# Case 77 — Measure power transitions and wake causes

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](../reports/prompt_40.md), [49](../reports/prompt_49.md), [67](94_case-67-startup-capture.md)

## Source audit

[Rail and pin constraints](../hardware.md#circuit-checklist), the power and
wake sections of the [data sheets](../reference/README.md) and the board
schematic.

## Fixture and procedure

With independent power and reset available, enter one state at a time. Use a
packet source and a current monitor. Separate wake by CS from wake by packet
or link. Use bench frames to test which registers answer in each state, and
settle the conflict about wake by SPI activity. Test each PME route the board
supports.

## Acceptance tests

Measure entry and exit time, current, first valid access and revalidation.
Test near-match packets, a masked cause and two simultaneous sources on both
ports. Check the CLK_25 output in D3 on 53/54. Read the extended PHY registers
of [prompt 45](../reports/prompt_45.md) once and compare them with the documented
defaults. Verify that no old state is reused after wake.

## Review and checkpoint

Rebuild the first wake event from independent traces and list indeterminate
causes.

Record `wake-timing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
