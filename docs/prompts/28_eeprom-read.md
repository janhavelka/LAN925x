# 28 — Claim and read an external EEPROM window

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md)

## Source audit

[Ownership and status](../reference/registers.md#external-eeprom-status), [external EEPROM wiring](../hardware.md#eeprom-and-initial-configuration) and the per-device EEPROM controller tables.

## Implementation and limits

Compare `0x0501[0]` on 52 p. 261 with 53 p. 331 and 54 p. 353. The 52
description differs from the later claim and release convention. Reconcile
the [vendor guidance](../hardware.md#eeprom-and-initial-configuration) with
the PDI access columns for each part. An emulation acknowledgement does
not grant external memory command rights. Refuse unproven actions and
record missing evidence without blocking ordinary startup.

For proven paths implement an exclusive ESC read. Confirm prior assignment and
acquire only the documented PDI claim. Check word addressing, declared capacity,
read width, busy, loading and command errors. Preserve initial status, take data
only after completion and restore the prior claim safely. Keep this maintenance
operation separate from startup. No SII generator, provisioning service or
emulation.

## Acceptance tests

Test the last legal word and a crossing for four- and eight-byte data windows.
Include wrong address size, emulation, missing assignment, an already busy
owner, stuck completion, a reset mid-read and failed release. Assert no data
write, reload or release of someone else's claim. Verify raw status survives
cleanup.

## Review and checkpoint

Check word-versus-byte conversions and whether a late command leaves ownership
unresolved.

Record `eeprom-read` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
