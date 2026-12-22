# 39 — Verify the complete standalone driver

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [35](35_portable-consumer.md), [38](38_fixture-runner.md)

## Source audit

[Contributor commands](../../CONTRIBUTING.md),
[CI](../../.github/workflows/ci.yml),
[package conventions](../library-comparison.md) and
[ownership rules](../architecture.md#what-belongs-in-this-repository).

## Implementation and limits

Add a reproducible host acceptance check for the compatibility path and the
optional console. Compile each header first and alone, then exercise a CMake
target, direct source snapshot and clean package extractions. Prove the core
has no console, fixture, SDK, stack, product types, heap requirement or
ambient bus.

Reconcile the inventory. Every row that applies to `0x80` on a part must
resolve to a tested operation, a tested refusal, a peer or board observation
or a named evidence gap. Rows owned by optional prompts count as open and are
listed.

Go through the public API once against the ownership rules. Look for hidden
retry, periodic work, protocol decisions, product identifiers and stored
configuration. Record keep, move or remove with a reason for each suspect.

## Acceptance tests

Run C++17 Release, strict warnings, exceptions and RTTI disabled, and a
sanitizer build. Compile enabled and omitted clients. Inspect symbols and
storage bounds. Exercise a two-controller failure and a scripted console
replay. Remove an operation and its case together and show that the
independent inventory row fails the check. Do not depend on a peer or board.

## Review and checkpoint

Consume only extracted files from outside the checkout. Identify any missing
header, source, migration note or unexplained linked subsystem.

Record `standalone-evidence` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
