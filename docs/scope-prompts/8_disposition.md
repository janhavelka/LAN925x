# 8 — Publish scope decisions and remaining capability gaps

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [7](7_integration.md)

## Source audit

[Inventory](1_inventory.md), [coverage map](../prompts/COVERAGE.md), previous reports and [ownership rules](../architecture.md).

## Implementation and limits

Produce a short table of retained operations and tools, isolated behavior,
evidence of each actual violation, replacement owner and migration note, and
unresolved items. When no change was justified, say so explicitly. Cross-check
all touched driver evidence and reopen stale rows with the proper report
updates. Keep the two ledgers independent. Record chip gaps for future driver
work without starting implementation.

## Acceptance tests

Verify every proposed reduction has a baseline, tests and a reason. Check one
consumer, one optional tool if present and one fault path against the final
tree. Reconcile all required package and CI results. Confirm no hardware,
support or conformance claims changed incidentally.

## Review and checkpoint

Perform a separate review or enlist an authorized reviewer. Look for lost chip
capabilities and residual product decisions in the core. Resolve substantiated
findings before closing.

Record `scope-disposition` in the [report](../reports/scope/index.md) and [ledger](PROGRESS.md).
