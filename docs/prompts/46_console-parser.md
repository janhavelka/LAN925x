# 46 — Add a shared bounded diagnostic CLI for examples

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [44](44_portable-consumer.md)

## Source audit

[Library boundary](../architecture.md) and [peer conventions](../library-comparison.md).

## Implementation and limits

Add a portable line processor under `examples/common/` with a host console
target, injected I/O and a documented command grammar. Keep startup and local
commands bus-silent. Include help, version, selected profile, capabilities,
offline RAM and burst checks, selectors with effects and cached status.
Distinguish stale, unavailable and live values. Do not put parsing, serial I/O
or printing in the library.

## Acceptance tests

Drive the executable with a deterministic transcript. Cover CRLF and fragmented
input, maximum line and token sizes, overflow, negative or truncated integers,
invalid enum and index, excess arguments and recovery at the next newline.
Verify exact machine-readable result codes, no partial execution and no traffic
for malformed or local commands.

## Review and checkpoint

Review ambiguous abbreviations and test that a pasted second command cannot
extend a rejected one.

Record `console-parser` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
