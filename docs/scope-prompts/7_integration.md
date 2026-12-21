# 7 — Check packages and callers after the scope review

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [2](2_includes.md), [3](3_lifecycle.md), [4](4_protocol.md), [5](5_policy.md), [6](6_tools.md)

## Source audit

[Contributor verification](../../CONTRIBUTING.md), [package and CI inputs](../../.github/workflows/ci.yml) and the before-and-after records from this set.

## Implementation and limits

Reconcile all changes against the first inventory. Test public include paths,
source variables, optional dependencies, single-instance storage and the in-tree
consumers. Correct only concrete integration leaks or regressions introduced or
identified by the review. Keep supported package layouts and useful example
distribution intact. Document the smallest reproducible failing client if
compatibility remains unresolved.

## Acceptance tests

Build a clean standalone C++17 caller through the source list and target.
Exercise the actual enabled and omitted clients that exist. For affected
packages export and build from clean extractions. Compare symbols, public names,
dependencies, tests and optional CLI reachability to baseline. Account for any
size changes without imposing a size goal.

## Review and checkpoint

Use only documented interfaces from outside the checkout for the extraction
check. Verify a missing private dependency cannot be hidden by a local search
path.

Record `boundary-evidence` in the [report](../reports/scope/index.md) and [ledger](PROGRESS.md).
