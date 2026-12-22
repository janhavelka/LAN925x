# 66 — Test one EEPROM word write and one reload

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [42](42_eeprom-maintenance.md), [62](62_services-capture.md)

## Source audit

[Device and image requirements](../hardware.md#eeprom-and-initial-configuration)
and the fitted EEPROM's data sheet and recovery procedure.

## Fixture and procedure

Require separate permission for a sacrificial EEPROM and one exact word
outside configuration and identity. First verify a complete backup and an
offline restore. Check assignment, ownership, write protection and busy. Issue
one write, then one reload. If the chip refuses the write from the PDI, record
that as the result for this part and revision.

## Acceptance tests

Show refusal without ownership. Read back with external equipment and compare
every other byte. Confirm a full startup after the reload and after a cold
cycle. Restore the backup. Stop on uncertainty and never repeat a command to
find out whether it worked.

## Review and checkpoint

Reconcile write count, physical address and restoration. A failed restore is a
failed case.

Record `eeprom-change` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
