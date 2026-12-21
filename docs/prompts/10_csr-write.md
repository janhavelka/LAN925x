# 10 — Execute checked system and indirect register writes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [7](7_csr-read.md), [9](9_field-access.md)

## Source audit

[CSR encoding](../reference/registers.md#indirect-core-registers) and [write hazards](../reference/register-catalog.md#side-effects-to-account-for).

## Implementation and limits

Add private writes behind the validated owner and field rules. Check pending CSR
state before staging low DATA bits, issue CMD once, observe completion and
account for readback timing. Support a reviewed masked operation without generic
read-modify-write on mixed status, command, reserved or clear fields. Expose only
named field actions. Use the 128-byte User RAM at `0x0F80–0x0FFF` for the
first bounded owner-authorized read/write operation. It uses core accesses
and has undefined initial data. Require an exclusive approved span.
Check [data sheets](../reference/README.md) pp. 293 / 364 / 386.

On ambiguous completion preserve unconfirmed effects, invalidate access and
require reconciliation. A clean CS release alone cannot confirm a write.

## Acceptance tests

Verify User RAM readback including its last byte. Reject an unauthorized span or
a crossing into PRAM with zero traffic. Test legal widths and invalid direction,
mask, alignment and generation. Simulate stale busy before DATA, loss between
DATA and CMD, an accepted command with a lost final reply and a rejected command
with identical transport failure. Require separate cleanup errors, no replay, no
arbitrary readback and no unrelated clear.

## Review and checkpoint

Derive independent accepted and unaccepted device states and inspect the first
write possible after a failed startup.

Record `checked-writes` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
