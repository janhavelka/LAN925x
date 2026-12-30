# Case 81 — Qualify one parallel bus configuration

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](../reports/prompt_40.md), [60](../reports/prompt_60.md), [65](94_case-65-fixture-admission.md)

## Source audit

[Board selection](../reference/boards.md#selecting-a-fixture), the parallel
timing tables of the fitted part and the cycle vectors of
[prompt 57](../reports/prompt_57.md).

## Fixture and procedure

Choose one board, width and PDI value. Confirm that no other host shares the
bus and that the strobes stay inactive during boot. Repeat identification,
startup, register and process RAM cases with the methods of the wire, startup
and RAM captures. Start with the slowest cycles. Record other widths, modes
and parts as separate profile rows.

## Acceptance tests

Measure setup, pulse width, recovery, read access and the time until each side
releases the data pins. Check byte order, odd addresses and a write as the
very first access. In direct mapped mode compare fixed waits with WAIT_ACK and
measure a read directly after a posted write. Interrupt one DWORD and recover
through the recovery table. Restore the scratch range.

## Review and checkpoint

Compare the captured address and data phases with the hand-drawn traces.
Report any interval in which both sides drive the bus.

Record `parallel-profile` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
