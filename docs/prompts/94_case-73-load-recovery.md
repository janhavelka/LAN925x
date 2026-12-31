# Case 73 — Measure throughput, faults and recovery under load

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [14](../reports/prompt_14.md), [68](94_case-68-ram-capture.md)

## Source audit

[Operation bounds](../architecture.md#driver-contract),
[SPI costs](../spi.md#what-a-complete-exchange-costs), the recovery table and
the [qualification record](../verification.md).

## Fixture and procedure

Declare workload, sample count, competing traffic, deadline, recovery budget
and pass limits first. Repeat guarded reads and writes at qualified rates with
CPU and bus load. Take the passive snapshot during the run and check that it
consumes no event. Then inject the reset cases one at a time: chip reset by
command, core, digital and PHY reset, reset of the host processor alone while
the chip runs, and a reset that affects both through a shared line. Stop the
bus owner during a transfer to see how the SDK port retires it.

For periodic and fault trials, measure both occupations independently.
Allow up to 1 µs below each requested integer delay for timer resolution.
Above the request, include both timestamp errors within `timer_error_us`.
Both durations must be positive. The competing bus interval fits inside
CPU occupation and the periodic CPU interval must fit between the scheduled
time and the actual start.

## Acceptance tests

Measure start jitter, latency, busy time, throughput and time to a newly
validated controller. Report maximum, mean and misses. Confirm that no old
write is replayed and that each open flag is cleared by the action in the
recovery table. Keep outputs inhibited.

## Review and checkpoint

Recompute the results from raw timestamps. Separate a measured maximum from a
guaranteed bound.

Record `load-recovery` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
