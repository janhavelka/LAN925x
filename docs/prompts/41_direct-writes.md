# 41 — Serialize direct writes and posted effects

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md), [40](40_direct-validation.md)

## Source audit

[Address controls and posted timing](../spi.md#direct-access-on-0x82) and [field hazards](../reference/register-catalog.md#side-effects-to-account-for).

## Implementation and limits

Use the owner-authorized User RAM operation from stage 10 to prove direct
writes. Keep the shared private path ready for named field actions. Check byte
versus DWORD buffering, address controls and complete aligned system DWORDs.
Account for the full final partial-word wait and pending core write before any
new command, including an unrelated system read. Preserve possible effects on CS
release. Do not implement unrestricted raw writes.

## Acceptance tests

Check byte and DWORD addressing, disabled control combinations, one through four
final lanes, and the 250 ns plus 80 ns per extra internal byte rule. Inject
early CS, pending work when an ID read is requested, timeout and reset. Reject
unsupported timing before CS. Verify an uncertain partial commit never triggers
a replay.

## Review and checkpoint

Recompute last-data to CS and subsequent-command timing from the primary
diagrams.

Record `direct-writes` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
