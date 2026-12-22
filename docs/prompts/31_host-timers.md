# 31 — Operate the host timer and observe the free-running counter

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [22](22_host-irq.md)

## Source audit

[Microchip timer chapters](../reference/README.md) on pp. 297–300 / 372–374 /
394–396 and
[IRQ side effects](../reference/register-catalog.md#side-effects-to-account-for).

## Implementation and limits

Implement named capture of the 32-bit 25 MHz free-running counter and the
16-bit general purpose timer. Add operations for load, enable, stop and its
pending interrupt. The timer counts 100 µs ticks and has no auto-reload. After
the first expiry it wraps to `FFFFh` and expires again after 65,536 ticks
unless software writes a new load. Disabling it presets the load to `FFFFh`.
No load value is reserved.

Expose raw ticks, units, wrap and reset generation. Keep the timer,
distributed clock and caller's deadline independent. Do not schedule software
jobs.

## Acceptance tests

Cover loads 0, 1 and `FFFFh`, a new load while running and the second expiry
without a reload. Check tick conversion without overflow, a read across a wrap
and reject elapsed time across reset. Inject expiry during acknowledgement and
prove no other cause is cleared. A stopped timer must not stall timeouts.

## Review and checkpoint

Cross-check register widths and first-expiry behavior against each timer
chapter.

Record `host-timers` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
