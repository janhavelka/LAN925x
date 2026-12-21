# 38 — Provide bounded passive chip diagnostics

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [12](12_al-dl.md), [14](14_fmmu.md), [21](21_host-irq.md), [23](23_watchdogs.md), [24](24_clock-observations.md), [31](31_phy-status.md)

## Source audit

[Side effects and diagnostics](../reference/registers.md#side-effects-and-diagnostics) and [catalog exclusions](../reference/register-catalog.md#side-effects-to-account-for).

## Implementation and limits

Add an owner-invoked diagnostic snapshot of identification, resource limits, DL
and application status, non-consuming event evidence, PDI errors and per-port
counters. Distinguish unavailable, stale, failed and observed fields. Preserve
raw values, sample order and generation. Include reviewed 53/54 SPI error
details, including length and pending write faults. Never read or reset
everything to produce a health score.

## Acceptance tests

Start with pending AL, SM, watchdog, latch and PHY interrupts. Assert the exact
access list skips consuming fields. Test PDI counter saturation, replaced error
code, 52 reserved offset, a port dropping during capture and reset mid-snapshot.
Document any PDI watchdog restart. Verify a cached display executes no traffic.

## Review and checkpoint

Compare before and after device state using the event and link models. Check
that no product health decision is encoded.

Record `diagnostic-view` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
