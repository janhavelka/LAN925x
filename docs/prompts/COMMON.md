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

## One stage per checkpoint

Take one eligible row and its named output. The output is an evidence
identifier in the report. List the actual changed paths, public operations,
test cases and remaining exclusions. For a larger matrix, take one part,
instruction or case at a time and use `PARTIAL` until the declared work is
covered. Keep a checklist for the rest. Never infer a pass from another
profile. If an automated run reaches a row with unmet prerequisites,
skip it or report the missing input. Never run its dependent work.

One lead owns public contracts, integration, review and the checkpoint.
With authorization, give one subagent the source and ownership review
and another the independent test vectors or fault cases. Assign disjoint
files and keep shared headers, manifests, ledgers and Git with the lead
or runner. A solo lead performs the same reviews.

## Required evidence

Use the [coverage map](COVERAGE.md) and actual code. Check the original
edition, page, figure, access column and errata for each new behavior.
Keep an independent expected value or trace. Record precise refusals for
unsupported devices, addresses, combinations and unsafe side effects.
Do not silently remove a test, assume a disputed right or promote a study
to a public interface. Do not copy a third-party implementation.

Register new host behavior in CTest with Release checks active. Exercise
the public interface where possible. For bus operations assert exact CS,
MOSI, RX length, effect, maximum calls, reset generation and absolute
deadline. Inject rejection, short or late return, uncertain effect and
cleanup failure. Prove a bad request is silent and a failed effect is never
replayed. Cover a second instance where state is involved.

Keep the core usable without examples, console, SDK, task or test code.
Use the [ownership test](../architecture.md#what-belongs-in-this-repository)
before expanding it. Stages 45 and 47 account for all prior public operations.
For later additions update the same inventory, scripted tests, bounded
cases and CLI visibility or document a specific safety or fixture exclusion.
Recheck coverage with stage 52. The coverage goal includes refusal
and observation for actions owned by the network or external equipment.

## Physical work

All rules above apply. A hardware prompt describes a procedure. It never
authorizes physical access. Require explicit fixture and case authorization,
safe limits and recovery, or report `BLOCKED` with the missing evidence.
Keep external outputs inhibited or connected only to approved isolated
test loads. Stop on unexpected drive, unknown state or uncertain cleanup.
No automatic retry, provisioning, flashing or irreversible test.

Repeat [admission](58_fixture-admission.md) for every new setup. Key results
by model, independently identified revision, board and wiring, PDI, memory
mode and image, adapter, firmware build, clock and case. Set workload,
sample counts, limits, pass criteria and uncertainty **before** measuring.
Require the matching software and negative tests for each exercised path.
An ESP-IDF board needs stages 49 and 50 for that mode and build. Another
live port needs equivalent bounded return and retirement evidence. A
fixture-only interface needs its matching tested equipment and vectors.
Never use an unsupported interface to discover which PDI is present.

Use the [qualification procedure](../verification.md#physical-run). Report
observations and failures, restoration, measured limits and redacted trace
references only. Keep raw captures private. A missing stack or peer affects
only cases that actually require it. No external firmware development or
conformance claim is part of this sequence.
