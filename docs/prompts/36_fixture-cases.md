# 36 — Build named chip test cases with explicit effects

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [35](35_portable-consumer.md)

## Source audit

[Verification levels](../verification.md),
[board selection](../reference/boards.md#selecting-a-fixture) and the
inventory from [prompt 3](3_chip-inventory.md).

## Implementation and limits

Create a small case runner under `examples/common/`, shared by scripted and
target tests and outside the core. Each case declares part, PDI,
prerequisites, scratch ranges, effects, required equipment, maximum calls,
time bound and expected observation. Separate cached, passive, consuming,
reversible and disruptive cases. Start silent. Keep one case active and store
results in bounded records.

Add the case name to each inventory row with an operation, or a specific
safety or equipment reason for having none. Reuse cases with per-part
parameters. Optional prompts add their cases here later.

## Acceptance tests

Run the 52 baseline on the chip model and choose an unsupported 53/54 feature
on 52. Check refusal before traffic for missing identity, conflicting pins and
unknown ranges. Inject cancellation and failed cleanup. Stop on uncertainty.
Report simulated, skipped, blocked and measured separately. Never issue a live
sweep of every register.

## Review and checkpoint

Remove one public operation together with its case. The inventory check must
still fail.

Record `fixture-cases` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
