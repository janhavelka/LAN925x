# 1 — Map the current public surface and protect chip capabilities

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · None

## Source audit

[Ownership contract](../architecture.md), [coverage map](../prompts/COVERAGE.md), [public headers](../../include/LAN925x), [examples](../../examples/README.md) and actual build inputs.

## Implementation and limits

Freeze the reviewed base. Inventory exported types, operations, callbacks,
examples, tests, scripts, optional bindings and linked dependencies. Classify
each by actual behavior as chip primitive, development aid, external policy or
unresolved. For every suspected leak quote a path and symbol, who decides,
observable cost and affected in-tree caller. Protect calculators, diagnostic
visibility, failure context, transport seams and test access explicitly. No
implementation changes in this pass.

## Acceptance tests

Build the existing minimal client and tests. Record which features compile, link
or run by default and which are absent. Cross-check at least one ambiguous
example against its use and build membership. A future prompt is never evidence
of current bloat.

## Review and checkpoint

Reconcile the source list, public includes and actual symbols. Challenge every
proposed removal with a legitimate generic firmware use.

Record `ownership-inventory` in the [report](../reports/scope/index.md) and [ledger](PROGRESS.md).
