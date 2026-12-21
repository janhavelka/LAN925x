# 45 — Build a chip exerciser with explicit access limits

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [44](44_portable-consumer.md)

## Source audit

[Verification levels](../verification.md) and [board selection](../reference/boards.md#selecting-a-fixture).

## Implementation and limits

Create a small in-tree case runner shared by scripted and target tests, outside
the core. Each case declares part, PDI, prerequisites, scratch ranges, allowed
effects, required equipment, maximum calls, time bound and expected observation.
Separate cached, live passive, consuming, reversible and disruptive cases. Start
silent. A caller supplies the device and explicit case permit. Keep one case
active and store results in bounded records.

Inventory all existing public operations by supported part and PDI, including
optional controls, maintenance and direct mode where implemented. Link each to a
scripted test and a named case or a specific safety or equipment exclusion.
Reuse shared cases with per-part parameters. Never execute a list of live cases
implicitly.

## Acceptance tests

Run the 52 baseline on a scripted port and choose an unsupported 53/54 feature
on 52. Check refusal before traffic for missing identity, unapproved writes,
conflicting pins and unknown test ranges. Inject cancellation and failed
cleanup. Stop on uncertainty. Report simulated, skipped, blocked and measured
separately. Never issue a live sweep of every register.

## Review and checkpoint

Try to run maintenance through a read-only case and verify the access check
happens before the first bus call.

Record `fixture-cases` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
