# Rules for a scope review

Read [repository guidance](../../AGENTS.md), the [decisions](../decisions.md)
and [ownership contract](../architecture.md). Review one [sequence](SEQUENCE.json)
row at a time in dependency order. This set audits the existing tree
offline. Do not start a driver prompt, flash a target or touch other repositories.

## Decide from evidence

1. Trace the actual path and cost to a caller. Keep the ability to exercise
   every supported chip feature. Keep source data, public primitives, error
   details, useful diagnostics, examples, adapters, CLI, simulations,
   maintenance safeguards, hardware procedures, CI and tests. An opt-in tool
   can be valuable even if no product links it.
2. Identify the product or protocol decision, unwanted dependency or implicit
   side effect. Reproduce the problem with a focused consumer, symbol check,
   build or scripted test before editing. If absent or correctly isolated,
   report **keep** or **absent**, the supporting check and limitations.
   A report-only checkpoint is valid. Do not create speculative abstractions.
3. For an established violation, isolate just that decision. Preserve
   generic chip mechanics and public source compatibility. Retain a small
   demo only if it tests chip behavior. Describe the external owner and
   migration instead of copying policy into another folder. Never move
   application code into a sibling. If removal would break a consumer or
   lose a chip capability, record the unresolved choice and block that change.
4. Compare the same checks before and after each focused change. Require a
   regression test for behavior changes and no lost test capability.
   Keep the [change log](../../CHANGELOG.md) and affected documentation
   accurate. Reassess any affected driver evidence in the same checkpoint.

## Work and report

One lead owns the decision, integration, affected tests and checkpoint.
When delegation is authorized, assign one read-only consumer review and
one independent test or dependency audit. Partition files explicitly.
A solo lead performs the same independent checks in a separate pass.
Follow the Git and CI rules in [AGENTS.md](../../AGENTS.md).

List every suspect path for the selected review. Work through one
independent family at a time. Leave a remaining checklist and mark
`PARTIAL` between checkpoints. Close only after all listed paths have
a disposition and the required evidence.

Verify each producer report against current files. Resume eligible
`NOT_STARTED` or `PARTIAL` rows in order. Skip `BLOCKED` work until the
named missing input or authority arrives. Mark `COMPLETE` only with passing
checks for the actual reviewed surface. Record decisions, paths, evidence
and residual risks in the [scope reports](../reports/scope/index.md) and
[ledger](PROGRESS.md). Use `python3 scripts/check_promptset.py --set scope --next`
and the repository checks. Neither set can award the other a pass.
