# Case 79 — Measure the faster direct SPI options

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [54](../reports/prompt_54.md), [78](94_case-78-direct-capture.md)

## Source audit

[Direct timing](../spi.md#direct-timing),
[WAIT_ACK hazards](../hardware.md#port-and-strap-review) and the reports of
[prompt 54](../reports/prompt_54.md) and [prompt 78](94_case-78-direct-capture.md).

## Fixture and procedure

Use the board from [prompt 78](94_case-78-direct-capture.md). Change one option at a
time: SETCFG dummy counts, a payload above 127 bytes, WAIT_ACK and a higher
clock. Before enabling WAIT_ACK measure its polarity, drive and pull resistor
with the chip in reset and running.

## Acceptance tests

Decode the dummy bytes that the chip really expects and compare each internal
wait with the planner. Record margin, latency and the highest qualified rate
per option. Test a reset after SETCFG and recovery from a stuck WAIT_ACK. An
option without measured margin stays unqualified.

## Review and checkpoint

Decode one frame per option independently. Keep each option as its own result
row.

Record `direct-limits` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
