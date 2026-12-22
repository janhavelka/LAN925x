# 64 — Publish the evidence for one compatibility profile

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [39](39_standalone-checks.md), [56](56_wire-capture.md), [57](57_startup-capture.md), [58](58_ram-capture.md), [59](59_manager-capture.md), [60](60_interrupt-capture.md), [63](63_load-recovery.md)

## Source audit

[Coverage map](COVERAGE.md), [qualification record](../verification.md) and
the reports of the prerequisites.

## Fixture and procedure

Reconcile one model, revision, board, `0x80` image, build and measured clock
with its host and physical records. Give clock, service and optional cases
their own rows with the profile and proof level. Publish a redacted table of
measured limits, open conflicts and exclusions. State which operations a
firmware consumer can use on this profile.

## Acceptance tests

Trace one passing path, one injected failure and one missing optional case
back to their evidence. Reject a mixed build, a changed image or missing
limits. A baseline pass never closes an optional or blocked case.

## Review and checkpoint

Audit each claim against its report. Keep
[external interoperability](../verification.md#optional-external-interoperability)
and conformance separate.

Record `profile-record` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
