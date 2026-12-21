# Execution contract

1. Read [AGENTS.md](../../AGENTS.md), the [decisions](../decisions.md) and
   [architecture](../architecture.md). Verify the selected prompt, prerequisites
   and producer reports against the current tree. Preserve unrelated work.
2. Follow [SEQUENCE.json](SEQUENCE.json) in array order. Resume eligible
   `PARTIAL` or `NOT_STARTED` work. `PARTIAL` means actionable work remains.
   `BLOCKED` names the missing input, authorization, toolchain or evidence,
   the condition for resuming and the next action. `COMPLETE` needs all
   evidence for the scope its report declares. The checker never reopens a
   row. If a dependency, prerequisite or tested profile changes, reassess
   downstream evidence and reopen affected rows by hand.
3. Preserve the existing C++17 helpers. Change a public contract only where
   the prompt requires it. Prefer additive changes that keep existing
   declarations, aggregate initialization, status values and the
   [source list](../../cmake/LAN925xSources.cmake) variables working.
   Otherwise record the migration in the [change log](../../CHANGELOG.md)
   and version metadata. Update tests, guides, examples and in-repository
   consumer fixtures in the same unit. Firmware outside this repository
   stays read-only. Give its owners a migration note instead. Tags and
   package publication need separate instructions.
4. Follow [L925-D15](../decisions.md). The caller owns transport, clock,
   buffers, reset and scheduling. Construction and configuration perform no
   I/O. Each public operation preflights its request, then runs to a terminal
   result under one absolute deadline in nonnegative monotonic microseconds.
   It uses single-attempt `SpiPort` exchanges and documents its maximum
   exchange count. Consumers convert their own time units at the boundary.
   The portable core has no tasks, locks, heap, logging or framework types.
   Reject unsupported modes before any traffic. Keep device-specific
   behavior traceable to a data sheet, section and revision.
5. Work against a scripted host transport first. Reproduce faults and verify
   recovery. Keep host results, target builds, bench measurements and master
   interoperability separate. Physical actions require an authorized fixture.
6. Update [progress](PROGRESS.md), the [report index](../reports/index.md)
   and the stage report together. Record actual artifacts and limitations.
   Run the relevant tests, the repository checks in [AGENTS.md](../../AGENTS.md)
   and `python3 scripts/check_promptset.py`. Check the
   next candidate with `--next`. The checker validates metadata only.
