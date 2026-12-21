# 6 — Bind readiness to one device and reset generation

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [3](3_operation-result.md), [5](5_startup-recipe.md)

## Source audit

[Ownership and invalidation](../architecture.md#driver-contract-for-later-stages) and [probe result](../../include/LAN925x/HostProbe.h).

## Implementation and limits

Add instance-local access states for closed, validating, ready and uncertain
operations. Construction stays bus-silent. Preserve the owner's exclusive
session from discovery through validation under one absolute deadline. Observe
the same instance and generation before and after each exchange and before
releasing any result. Reject reentry without a global lock. A detached
`ProbeResult` can never open the device.

Use private test seams for the validation transition. Public access stays closed
until the real recipe succeeds.

## Acceptance tests

Simulate two devices with equal generation numbers, a stale result after
invalidation, a nested caller and a reset between phases. Test time going
backwards and a deadline reached immediately before success. Confirm no writes,
stale token reuse or cross-instance state. A bus fault, late return or reset
closes access and requires fresh startup.

## Review and checkpoint

Try to transfer readiness by copying or rebinding a handle. Check the caller's
lifetime and generation-wrap obligations.

Record `access-state` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
