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

Decode the 53/54 PDI error code at `0x030E` by the loaded PDI. Microchip SPI,
Beckhoff SPI and the direct mapped parallel modes (`0x90–0x95` on 53,
`0x90–0x97` on 54) each have their own layout (53 pp. 327–328, 54 pp.
349–350). None is documented for `0x88–0x8F`, so return the raw value there.
Test the decoding here. The prompt that adds an interface tests the causes.
Never read or reset everything to produce a health score.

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
