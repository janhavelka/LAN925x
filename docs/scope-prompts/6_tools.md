# 6 — Retain useful CLI, tests, examples and fixture controls

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_inventory.md)

## Source audit

[Examples](../../examples/README.md), [fixture cases](../prompts/45_fixture-cases.md), [console plan](../prompts/46_console-parser.md) and actual registered tests.

## Implementation and limits

Audit optional tools by commands, side effects, default startup and linked code.
Preserve help, offline calculations, diagnostics, self-tests, scripted
transcripts, fault injection, board adapters, test reports and gated
maintenance. Remove a dependency on the tools from the core if present. Isolate
any production daemon, product control or automatic provisioning found inside a
tool. Never reduce coverage to meet a size target.

## Acceptance tests

List and run applicable host suites. Replay one valid and one rejected command
if a console exists. Check bus-silent defaults, explicit opt-in, authorization
and no unguarded write. Compare a headless build to an enabled example. Record
absent tools as absent without adding them.

## Review and checkpoint

Replay an indirect command if that path existed. Confirm safety guards and test
reachability after isolation. Review any drop in executed cases.

Record `tool-boundary` in the [report](../reports/scope/index.md) and [ledger](PROGRESS.md).
