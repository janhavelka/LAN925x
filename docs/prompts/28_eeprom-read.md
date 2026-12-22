# 28 — Claim and read an external EEPROM window

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md)

## Source audit

[Ownership and status](../reference/registers.md#external-eeprom-status) and
the EEPROM controller tables on 52 pp. 260–263, 53 pp. 331–334 and 54 pp.
353–356.

## Implementation and limits

Implement the read command `001` for a PDI that owns the interface. The host
can set `0x0501[0]` only while the network keeps `0x0500[0]` at 1 and
`0x0500[1]` at 0. The notes give the PDI control when either bit 0 is set. The
LAN9252 table labels `0x0501[0]` differently. As a library rule require both
bits. The command field's PDI right is printed as `R/[W]` with a note about
emulation only. Implement on the assignment notes, mark the operation
bench-unverified and let [prompt 72](72_services-capture.md) settle it. Refuse
without the network's assignment. Never try to set `0x0500`, which the PDI
cannot write.

Provide start and check calls. Check word addressing, declared capacity, the 4
or 8 byte window, busy, loading and command errors. Preserve initial status,
take data only after completion and release the claim. Keep this separate from
startup. No SII generator or provisioning service.

## Acceptance tests

Test the last legal word and a crossing for both window sizes. Include wrong
address size, emulation, missing assignment, an already busy owner, stuck
completion, a reset mid-read and failed release. Assert no data write, reload
or release of someone else's claim. Verify raw status survives cleanup.

## Review and checkpoint

Check word-versus-byte conversions and whether a late command leaves ownership
unresolved.

Record `eeprom-read` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
