# 61 — Verify guarded process RAM transfers on the wire

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [20](20_handoff-faults.md), [60](60_startup-capture.md)

## Source audit

[FIFO limits](../reference/registers.md#process-ram-limits) and [transaction accounting](../spi.md#what-a-complete-exchange-costs).

## Fixture and procedure

Use an approved inactive scratch region, no live manager and no driven outputs.
Save contents. Write distinct bounded sequences and read back with an
independent reference path. Cover unaligned heads and tails, single words,
63/64/65 bytes, multiple refills, both window ends and a disallowed crossing.
Keep disputed upper addresses disabled. Separately test any approved User RAM
below `0x1000` using core commands, independent readback and restoration. Never
include it in the FIFO window. Record an unavailable scratch area explicitly.

## Acceptance tests

Check sentinels, FIFO credits, full-word padding, final state and absence of
traffic for rejected ranges. Capture progress and worst latency. Test a
controlled interruption with no automatic replay. Restore and verify saved
contents when safe. Quarantine uncertain state for independent recovery.

## Review and checkpoint

Decode FIFO addresses and compare transferred word counts with the host planner
and payload independently.

Record `ram-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
