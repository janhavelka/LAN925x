# Case 71 — Measure clock reads, SYNC and LATCH

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](../reports/prompt_40.md), [44](../reports/prompt_44.md), [67](94_case-67-startup-capture.md)

## Source audit

[Clock and capture](../hardware.md#clock-and-capture) and
[time bases](../reference/events-and-clocks.md#read-the-right-clock).

## Fixture and procedure

Use a peer that configures distributed clocks and one valid pin setting per
run. Compare system and local time over a rollover of the low 32 bits, which
happens every 4.29 s. Measure SYNC0 and SYNC1 timing and acknowledge mode.
Apply known edges to the LATCH inputs with a calibrated delay. With
`0x0980[0]` assigned to the host, write the cycle time and activation and the
clock fields of [prompt 44](../reports/prompt_44.md). Test its optional start
time write with `0x0980[0]` at 0 and at 1. Use bench frames to find which
Activation bit extends a 32-bit start time.

## Acceptance tests

Compare timestamps with physical edges, including probe and cable delay.
Exercise both edges, a second edge while one is pending, missing pulses and
loss of the time reference. Record jitter, gaps and uncertainty. Verify both
polarities of `0x092C` if parts are available.

## Review and checkpoint

Reconcile time domains and edge order independently. List features that cannot
coexist on this board.

Record `clock-timing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
