# 52 — Verify the standalone driver and optional tool boundary

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [44](44_portable-consumer.md), [48](48_fixture-runner.md)

## Source audit

[Contributor commands](../../CONTRIBUTING.md), [CI](../../.github/workflows/ci.yml) and [source and package conventions](../library-comparison.md).

## Implementation and limits

Add a reproducible host acceptance check for the ordinary compatibility path and
the optional console. Compile each header first and alone, then exercise a CMake
target, direct source snapshot and clean package extractions. Check the
explicitly reviewed inventory including any shipped examples. Prove the core has
no console, fixture, SDK, stack, product types, heap requirement or ambient bus.
Keep optional target and direct-mode results separate. Compare the public
surface against the part and PDI inventory from stages 45 and 47. Fail on a
missing host test or an unexplained gap in named cases or console visibility.
Inject an omitted operation to prove the check catches it.

## Acceptance tests

Run C++17 Release, strict warnings, exceptions and RTTI disabled, and a
sanitizer build where available. Compile both enabled and omitted clients.
Inspect symbols and storage bounds for representative operations. Exercise a
two-instance failure and a scripted CLI replay. Publish supported chip
primitives, unavailable operations and package sizes. Do not depend on a real
peer or board.

## Review and checkpoint

Consume only extracted files from outside the checkout. Identify any missing
header, source, migration note or unexplained linked subsystem.

Record `standalone-evidence` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
