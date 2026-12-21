# 11 — Separate hardware invalidation and chip reset operations

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [8](8_verify-compatibility.md), [10](10_csr-write.md)

## Source audit

[Reset circuit](../hardware.md#oscillator-and-reset), [RESET_CTL](../reference/registers.md#side-effects-and-diagnostics) and the PDI reset sequence in the core tables.

## Implementation and limits

Expose an owner notification for power, reset and bus loss. Keep external
open-drain pin control, delays and power cycling with the caller. Implement only
documented, explicitly requested chip reset actions for the selected scope.
Distinguish ESC, PHY, digital logic and PDI reset sequences. Document which
straps and maps must be re-established. Invalidate affected state before the
initiating command and require fresh validation.

## Acceptance tests

Script every supported reset scope and refuse unsupported targets before CS.
Inject interruption at each sequence byte, an ignored wake transaction, recovery
timeout and a lost reset response. Prove one attempt, independent cleanup status
and no resumed operation after a reset. Test a new valid startup plus a failed
startup on another instance.

## Review and checkpoint

Check reset restrictions, self-clearing behavior and strap sampling against each
part's chapter 6.

Record `reset-recovery` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
