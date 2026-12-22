# Scope review plan

[Start or resume](START_HERE.md) · [Common rules](COMMON.md) · [Progress](PROGRESS.md) · [Reports](../reports/scope/index.md)

Use this set independently of [driver implementation](../prompts/README.md).
Review the tree as it exists. An evidence-backed decision to keep the current
code is a valid result. No driver milestone is required. The review never
adds missing features just to test them.

[Stage 39](../prompts/39_standalone-checks.md) of the driver plan already
checks the public API against the ownership rules. Run this set only when
that check or a consumer names a suspect. If the inventory in stage 1 finds
none, record each later row as `COMPLETE` with the result **absent** and the
check that shows it. Do not search for something to remove.

[SEQUENCE.json](SEQUENCE.json) gives the order and required producer reports.

## Scope audit

| Stage | Objective | Depends on |
| --- | --- | --- |
| [1](1_inventory.md) | Map the current public surface and protect chip capabilities | None |
| [2](2_includes.md) | Isolate framework and board dependencies from the core | 1 |
| [3](3_lifecycle.md) | Separate device operations from resident services | 1 |
| [4](4_protocol.md) | Retain ESC primitives and isolate protocol decisions | 1 |
| [5](5_policy.md) | Remove product decisions from reusable data paths | 1 |
| [6](6_tools.md) | Retain useful CLI, tests, examples and fixture controls | 1 |
| [7](7_integration.md) | Check packages and callers after the scope review | 2, 3, 4, 5, 6 |
| [8](8_disposition.md) | Publish scope decisions and remaining capability gaps | 7 |
