# Execution contract

1. Read [AGENTS.md](../../AGENTS.md), the [decisions](../decisions.md) and
   [architecture](../architecture.md). Verify the selected prompt, prerequisites
   and producer reports against the current tree. Preserve unrelated work.
2. Follow [SEQUENCE.json](SEQUENCE.json) in array order. Resume eligible
   `PARTIAL` or `NOT_STARTED` work. Keep blocked work open. If a dependency
   changes, reassess downstream evidence and reopen affected rows.
3. Preserve the existing C++17 helpers. Change a public contract only where
   the prompt requires it, and update its tests, guides and consumers in
   the same unit. The caller owns transport, clock,
   buffers and scheduling. Use bounded operations, no hidden tasks or heap
   requirements. Reject unsupported modes before any traffic. Keep device-specific
   behavior traceable to a data sheet, section and revision.
4. Work against a scripted host transport first. Reproduce faults and verify
   recovery. Keep host results, target builds, bench measurements and master
   interoperability separate. Physical actions require an authorized fixture.
5. Update [progress](PROGRESS.md), the [report index](../reports/index.md)
   and the stage report together. Record actual artifacts and limitations.
   Run the relevant tests, the repository checks in [AGENTS.md](../../AGENTS.md)
   and `python3 scripts/check_promptset.py`. Check the
   next candidate with `--next`. The checker validates metadata only.
