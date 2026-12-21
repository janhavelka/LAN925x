# 78 — Publish bounded evidence for one compatibility profile

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [52](52_standalone-checks.md), [60](60_startup-capture.md), [61](61_ram-capture.md), [65](65_load-recovery.md)

## Source audit

[Coverage matrix](COVERAGE.md), [qualification record](../verification.md) and the matching fixture, startup, RAM and load reports.

## Fixture and procedure

Reconcile one model, revision, board, 0x80 image, build and measured clock with
its actual host and physical records. Require a consistent baseline. Give
optional cases their own rows by capability, proof level and exact profile. Link
a separate direct-mode report when present. Publish a redacted table of measured
limits, unresolved disputes, failure cases and safe exclusions.

## Acceptance tests

Trace a passing path, an injected failure and a missing optional case back to
independent evidence. Reject a mixed build, changed image, synthetic fixture ID
or missing limits. State exactly which primitives a firmware consumer can use
and which still require equipment. A baseline pass never closes an optional or
blocked case.

## Review and checkpoint

Audit the claims against the individual reports. Keep any [external
interoperability](../verification.md#optional-external-interoperability) results separate from chip readiness and conformance.

Record `profile-evidence` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
