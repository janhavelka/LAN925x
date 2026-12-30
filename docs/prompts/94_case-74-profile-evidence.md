# Case 74 — Publish the evidence for one compatibility profile

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [39](../reports/prompt_39.md), [66](94_case-66-wire-capture.md), [67](94_case-67-startup-capture.md), [68](94_case-68-ram-capture.md), [69](94_case-69-manager-capture.md), [70](94_case-70-interrupt-capture.md), [73](94_case-73-load-recovery.md)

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

Use the checks rehearsed in [93](93_integrated-rehearsal.md) to trace
one passing path, one injected failure and one missing optional case
back to their evidence. Reject a mixed build, a changed image or missing
limits. A baseline pass never closes an optional or blocked case.

## Review and checkpoint

Audit each claim against its report. Keep
[external interoperability](../verification.md#optional-external-interoperability)
and conformance separate.

Record `profile-record` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
