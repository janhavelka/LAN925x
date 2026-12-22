# 9 — Introduce the controller object and its access states

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [5](5_chip-model.md), [8](8_startup-recipe.md)

## Source audit

[Ownership and invalidation](../architecture.md#driver-contract-for-later-stages)
and [probe result](../../include/LAN925x/HostProbe.h). `Device` in
[Capabilities.h](../../include/LAN925x/Capabilities.h) is already the part
enumeration.

## Implementation and limits

Add the public class `lan925x::Controller` in `include/LAN925x/Controller.h`.
Every later named operation is a member or takes it. It holds the port,
declaration and instance-local state: closed, validating, ready or uncertain.
Construction stays bus-silent. It is neither copyable nor movable once bound.

Preserve the owner's exclusive session from discovery through validation.
Observe the same reset generation before and after each exchange and before
releasing any result. The caller owns that generation and advances it after a
reset. The driver closes its own state when it starts a reset. Reject reentry
without a global lock. A detached `ProbeResult` can never open the controller.

A refusal before CS keeps the state. A failure after possible clocks closes
access, and the result flags say what is still open. Public access stays
closed until the real recipe succeeds. Use private test seams for the
validation transition.

## Acceptance tests

Run two controllers with equal generation numbers, a stale result after
invalidation, a nested caller and a reset between phases. Test time going
backwards and a deadline reached immediately before success. A pre-CS refusal
leaves the controller ready. On a shared bus a failed CS release must reach
the owner so it can stop traffic to the second controller. Confirm no writes
and no cross-instance state.

## Review and checkpoint

Check the caller's lifetime and generation-wrap obligations. List the storage
size of one controller.

Record `access-state` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
