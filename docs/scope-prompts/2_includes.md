# 2 — Isolate framework and board dependencies from the core

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_inventory.md)

## Source audit

[CMake source list](../../cmake/LAN925xSources.cmake), [portable contract](../architecture.md) and the ownership inventory.

## Implementation and limits

Follow every public include and transitive link dependency from a headless
client. Locate actual pin maps, global buses, serial terminals, platform types,
logging, heap or stack dependencies. If a violation exists, preserve the chip
operation and move only the platform glue to the corresponding optional in-tree
example or binding. Retain the callable portable seam. Avoid introducing a
framework to wrap a second framework.

## Acceptance tests

Compile each header first and alone in C++17 without SDK paths. Link a minimal
caller, inspect the map and exercise two independent instances where applicable.
Compare the optional example and default builds. Confirm source-snapshot
consumers and unchanged initializers still compile.

## Review and checkpoint

Inspect a clean build for silent fallback defines, unconditional platform
sources and link-only dependencies.

Record `include-boundary` in the [report](../reports/scope/index.md) and [ledger](PROGRESS.md).
