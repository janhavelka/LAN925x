# 33 — Provide a bounded passive chip snapshot

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [15](15_al-dl.md), [16](16_mappings.md), [22](22_host-irq.md), [24](24_watchdogs.md), [25](25_clock-observations.md), [30](30_phy-status.md)

## Source audit

[Side effects and diagnostics](../reference/registers.md#side-effects-and-diagnostics)
and
[catalog exclusions](../reference/register-catalog.md#side-effects-to-account-for).

## Implementation and limits

Add one caller-invoked snapshot of identification, resource limits, port
descriptor and feature bytes, DL and application status, non-consuming event
evidence, PDI errors and ESC per-port counters. Distinguish unavailable,
stale, failed and observed fields. Preserve raw values, sample order and
generation. Keep PHY registers behind a separate request because they need a
management claim.

Decode the 53/54 SPI error code at `0x030E`. Its bits 2–0 describe direct-mode
faults only. Test their decoding here and their cause in
[stage 51](51_direct-parity.md). Never read or reset everything to produce a
health score.

## Acceptance tests

Start with pending AL, SM, watchdog, latch and PHY interrupts. Assert the
exact access list skips consuming fields. Test PDI counter saturation, a
replaced error code, the reserved 52 offset, a port dropping during capture
and reset mid-snapshot. Document any PDI watchdog restart. Verify that
formatting a cached snapshot executes no traffic.

## Review and checkpoint

Compare before and after device state in the chip model. Check that no product
health decision is encoded.

Record `diagnostic-view` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
