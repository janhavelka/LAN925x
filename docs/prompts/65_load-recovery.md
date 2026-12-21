# 65 — Measure throughput, faults and reinitialization under load

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_reset-recovery.md), [61](61_ram-capture.md)

## Source audit

[Operation bounds](../architecture.md#driver-contract-for-later-stages), [SPI costs](../spi.md#what-a-complete-exchange-costs) and [qualification record](../verification.md).

## Fixture and procedure

Declare workload, case count, competing traffic, owner schedule, deadline,
recovery budget and pass limits first. Repeat guarded reads and writes at
qualified rates with injected CPU and bus contention. Interrupt the link, reset
between phases and interrupt one transfer using an approved fixture mechanism.
Exercise clock and IRQ disturbances where equipped.

## Acceptance tests

Measure start jitter, per-call and end-to-end latency, busy time, throughput,
maximum, mean, misses and recovery to a newly validated generation. Account for
gaps, bounded cleanup, downstream link effects, and discarded partial images.
Confirm no old write is replayed. Keep outputs inhibited throughout.

## Review and checkpoint

Recompute results from raw timestamps locally. Preserve failures and identify
missing observations. Distinguish a measured maximum from a guaranteed bound.

Record `load-recovery` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
