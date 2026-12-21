# 3 — Separate device operations from resident services

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_inventory.md)

## Source audit

[Bounded operations](../architecture.md#driver-contract-for-later-stages), [probe](../host-probe.md) and selected operation traces.

## Implementation and limits

Trace each suspect operation from caller through ownership, time, transfers and
cleanup. Find hidden task creation, periodic loops, arbitrary retry policy,
reconnect logic or global reset and shutdown decisions. Where present, isolate
the scheduling choice from the bounded chip operation. Retain required busy
polls, invalidation, explicit reset primitives, deadline checks, ownership and
recovery reporting. Keep a short scheduling demonstration only if it teaches a
chip interaction.

## Acceptance tests

Compare success and failure transcripts before and after. Exercise timeout,
interrupted write, reset generation and lost completion when implemented. Prove
a single caller action cannot start an autonomous cycle or duplicate an effect.
Check that inactivity creates no bus work.

## Review and checkpoint

Identify who authorizes each retry, reset and follow-up. Verify finite
chip-mandated waits remain testable and native failures remain visible.

Record `lifecycle-boundary` in the [report](../reports/scope/index.md) and [ledger](PROGRESS.md).
