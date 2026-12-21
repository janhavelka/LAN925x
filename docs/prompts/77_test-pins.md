# 77 — Check manufacturing test access and pin isolation

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [58](58_fixture-admission.md)

## Source audit

[Package checklists](../hardware.md#circuit-checklist) and [boundary scan documentation](../reference/README.md), 52 p. 305, 53 p. 379 and 54 p. 401. Check errata and tool support.

## Fixture and procedure

Inventory JTAG, test, reserved, clock output and strap-sharing pins for this
part. Verify required inactive levels, shared EEPROM lines, drive type and mux
selection. With separately approved boundary-scan equipment perform only
documented non-driving identification or bypass checks that are safe for this
board. Keep factory programming, proprietary vectors and undocumented modes
outside.

## Acceptance tests

Measure reset and normal boot before and after the approved test. Check scan
isolation, expected clock behavior, strap integrity, absence of competing
drivers and normal EEPROM selection after disconnect. Block missing permission
or equipment. Never infer a pass from continuity alone.

## Review and checkpoint

Compare scan access with the fitted device and package. Document which checks
remain physical-only and which pins must never be driven.

Record `test-pin-record` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
