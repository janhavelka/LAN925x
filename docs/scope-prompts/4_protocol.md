# 4 — Retain ESC primitives and isolate protocol decisions

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_inventory.md)

## Source audit

[Buffer handover](../reference/process-data.md), [register effects](../reference/register-catalog.md) and [event ownership](../reference/events-and-clocks.md).

## Implementation and limits

Distinguish raw AL access, manager configuration evidence, FMMU inspection,
mailbox bytes, watchdogs and DC primitives from a slave state machine, mailbox
handlers, object dictionary, automatic PDO layout, cyclic schedule or clock
servo. If present, detach protocol decisions from the public driver. Use
synthetic peer behavior in tests only. Preserve hardware ownership checks,
mapping diagnostics and acknowledgement semantics. Never build a replacement
stack.

## Acceptance tests

Build a peer-free caller using currently available operations. Verify arbitrary
payload bytes remain opaque and refused ownership never becomes accepted through
an adapter. For implemented features compare event, final-byte and watchdog
traces including error paths. A missing stack must never disable the chip
library.

## Review and checkpoint

Check whether a legitimate stack can still observe status and explicitly request
every previously legal chip action. Document any missing prerequisite before
further changes.

Record `protocol-boundary` in the [report](../reports/scope/index.md) and [ledger](PROGRESS.md).
