# 14 — Decode logical and physical mapping windows

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [9](9_field-access.md)

## Source audit

[FMMU layout and limits](../reference/register-catalog.md#which-index-to-use) and [mapping example](../reference/process-data.md#cross-check-the-silicon).

## Implementation and limits

Read the selected FMMU under a stable configuration generation. Decode logical
and physical starts, start and stop bits, length, access direction and enable.
Return raw and checked values. Use wide checked arithmetic for bit spans and
distinguish register mappings from RAM and disabled entries. Leave allocation
and logical layout to the network owner. No FMMU writes.

## Acceptance tests

Cover the last legal unit on every part, bit-only mappings, a one-byte reversed
bit range, an inactive entry, the end of the logical address space and a
physical range crossing the device limit. Reject a mixed snapshot if the
configuration changes mid-read. Distinguish eight-unit silicon from a three-unit
`[2:0]` FMMU field heading. The `[3:0]` heading belongs to SyncManagers.

## Review and checkpoint

Compute the same first and last bit from a separate test table and reconcile
table 11-19 on both larger parts.

Record `fmmu-inspection` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
