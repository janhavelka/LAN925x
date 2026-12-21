# 69 — Qualify power transitions and selected wake causes

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [37](37_wake-sources.md), [60](60_startup-capture.md)

## Source audit

[Rail and pin constraints](../hardware.md#circuit-checklist), the exact power-state and wake sections in the [data sheets](../reference/README.md) and board schematic.

## Fixture and procedure

With recovery power and reset available, enter one supported state at a time.
Use an external stimulus generator and current monitor. Check enabled and
disabled wake sources, filters and PME routing. Isolate CS-induced wake from
packet or link wake. Do not poll an interface that would itself change state.

## Acceptance tests

Record current, entry and exit timing, wake indication, reason before
acknowledgement and revalidation after recovery. Test near-match packets, a
masked cause and two simultaneous sources. Compare both ports and verify no
stale state or output is restored.

## Review and checkpoint

Reconstruct the first wake event from independent traces and identify any
alternate stimulus or indeterminate cause.

Record `wake-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
