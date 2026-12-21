# 29 — Isolate EEPROM word changes and reload effects

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_reset-recovery.md), [28](28_eeprom-read.md)

## Source audit

[EEPROM access checks](../hardware.md#eeprom-and-initial-configuration) and [reload regression](../reference/issue-review.md#changes-verified-in-upstream-history).

## Implementation and limits

Add separately selected maintenance primitives only for explicitly supported PDI
actions. Verify each command independently. The ECAT write enable at `0x0502[0]`
is read-only to the PDI. Never grant permission from emulation rules. Require
ownership, write permission, a declared sacrificial word range and a prechecked
recovery path. Preserve the original value and verify readback. Separate reload
from writing and invalidate loaded state on a possible change. Do not program an
image, choose identity or automatically restore after an ambiguous return.

## Acceptance tests

Use a simulated EEPROM only. Reject the reserved command `011` and distinguish
reload `100` in bits 10–8. Test low two data bytes versus the wider read window,
write protection, missing enable, busy, lost acknowledgement, a write that took
effect after timeout and a failed verification. Normal startup and the default
build cannot issue maintenance writes. Repeat this check in the console when
available. Keep unproven commands disabled.

## Review and checkpoint

Review supported commands per part, irreversible effects, reconciliation and the
ability to omit the maintenance path.

Record `eeprom-maintenance` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
