# 34 — Operate the host timer and observe the free-running counter

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md), [21](21_host-irq.md)

## Source audit

[Microchip timer chapters](../reference/README.md) on pp. 297–300 / 372–374 / 394–396, plus [IRQ side effects](../reference/register-catalog.md#side-effects-to-account-for).

## Implementation and limits

Implement named capture of the free-running counter and GPT state. Add explicit
owner operations for a supported timer load, enable, stop and pending interrupt.
Expose raw ticks, documented units, wrap and reset generation. Keep the host
timer, distributed clock and caller's monotonic deadline independent. Do not
schedule software jobs.

## Acceptance tests

Cover minimum, maximum, reserved and out-of-range loads. Check tick conversion
without overflow, read across a wrap and reject elapsed time across reset.
Inject expiry during acknowledgement and prove no other cause is cleared. A
stopped GPT must not stall timeouts.

## Review and checkpoint

Cross-check register widths and first-expiry behavior against each timer
chapter.

Record `host-timers` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
