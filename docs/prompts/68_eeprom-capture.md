# 68 — Validate one explicitly authorized EEPROM maintenance operation

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [29](29_eeprom-maintenance.md), [60](60_startup-capture.md)

## Source audit

[Device and image requirements](../hardware.md#eeprom-and-initial-configuration) and the fitted EEPROM data sheet, endurance budget and independent recovery procedure.

## Fixture and procedure

Block unless the exact part has positive external PDI command evidence from
stage 29. Require separate permission for a sacrificial device and exact word.
First verify a complete backup and an independent offline restoration method.
Use an approved noncritical location outside configuration and identity. Check
assignment, ownership, write protection and busy state. Try one authorized
bounded change. Do not generate an image or disable protection automatically.

## Acceptance tests

Demonstrate denied access without a write. Read back through independent
equipment, compare every other byte and restore the backup under the recovery
plan. Confirm the full image and startup after a cold cycle. Stop on
uncertainty. Never repeat a command to discover if it succeeded.

## Review and checkpoint

Reconcile write count, physical address, page boundaries and restoration
evidence. A failed restore is a failed case.

Record `eeprom-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
