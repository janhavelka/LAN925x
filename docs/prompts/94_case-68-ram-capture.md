# Case 68 — Verify process RAM transfers in both directions

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [21](../reports/prompt_21.md), [40](../reports/prompt_40.md), [67](94_case-67-startup-capture.md)

## Source audit

[FIFO limits](../reference/registers.md#process-ram-limits) and
[transaction cost](../spi.md#what-a-complete-exchange-costs).

## Fixture and procedure

Use an inactive scratch region and User RAM with no driven outputs. A write
followed by a read through the same FIFO code can hide a shared error. Prove
each direction against a second path: a network master reading and writing the
same RAM, or CSR access to process RAM (52 p. 209, 53 p. 277), which the
driver never uses. Send those CSR frames with the bench option of
[prompt 40](../reports/prompt_40.md). Confirm the second path first.

Cover unaligned heads and tails, 1 to 4, 63, 64, 65, 256 and 257 bytes,
several refills and both window ends. On 53/54 test the optional `0x80` range
above `0x1FFF` as a separate case. Write different values on both sides of
`0x2000` to detect aliasing and record the result for [D12](../decisions.md).

## Acceptance tests

Corrupt one lane in the test pattern sent to one side and see the comparison
catch it. Check sentinels, credits, final state and no traffic for rejected
ranges. Interrupt one transfer and recover through the recovery table without
a replay. Record latency for 64 and 256 bytes.

## Review and checkpoint

Decode the FIFO words from the capture and compare them with the planner.

Record `ram-transfers` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
