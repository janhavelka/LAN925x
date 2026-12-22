# Execution contract

1. Read [AGENTS.md](../../AGENTS.md), the [decisions](../decisions.md) and
   [architecture](../architecture.md). Verify the selected prompt, prerequisites
   and producer reports against the current tree. Preserve unrelated work.
2. Follow [SEQUENCE.json](SEQUENCE.json) in array order. Finish a stage in one
   session. `PARTIAL` means an interrupted stage with actionable work left.
   `BLOCKED` names the missing input, permission, toolchain or evidence, the
   condition for resuming and the next action. `COMPLETE` needs all evidence
   for the scope its report declares. The checker never reopens a row. If a
   prerequisite or tested contract changes, reopen affected rows by hand.
3. Preserve existing public contracts. The first known consumer uses
   `HostProbe.h`, positional `SpiProfile` initialization, `SpiPort`,
   `hostReadBytes`, `probeHost`, the names and numeric values of
   `ProbeStatus` and the [source list](../../cmake/LAN925xSources.cmake)
   variables. Extend them only by appending defaulted fields or adding new
   declarations. Record any other change with a migration note in the
   [change log](../../CHANGELOG.md). Firmware outside this repository stays
   read-only. Tags and package publication need separate instructions.
4. Follow [L925-D15](../decisions.md). The caller owns transport, clock,
   buffers and scheduling. Construction and configuration perform no I/O.
   Each call checks its request first, then ends under one absolute deadline
   in monotonic microseconds and a documented maximum exchange count.
   Anything that waits for the chip longer than a few exchanges has a start
   call and a check call that returns `Pending`, plus an optional blocking
   wrapper. The portable core has no tasks, locks, heap, logging or
   framework types.
5. The caller advances the reset generation after every reset it performs or
   observes. The driver closes its own state when it starts a chip, core or
   digital reset, sees a changed generation or cannot tell what the chip did.
   Only a new startup opens it again. For a reset that the driver started the
   caller advances the generation after the check call has ended.
6. Update [progress](PROGRESS.md), the [report index](../reports/index.md)
   and the stage report together. Record actual artifacts and limitations.
   Run the relevant tests, the repository checks in [AGENTS.md](../../AGENTS.md)
   and `python3 scripts/check_promptset.py`. The checker validates metadata only.

## What belongs in a stage

Implement the chip operation, its refusals and its tests. Leave the decision
to use it with the caller. Use the [ownership test](../architecture.md#what-belongs-in-this-repository)
before expanding a stage. In particular the library never retries, polls in
the background, stores settings, answers a protocol request, chooses an
application state or decides what a value means. A prompt that says the
caller must allow something asks for a plain parameter or a build option.
Do not build permits, leases or an authorization framework. The mapping
token of stage 16 and the window session of stage 17 are plain values that
describe a buffer.

Require device-specific behavior to be traceable to a data sheet page and
revision. Reject unsupported modes before any traffic. Do not remove a test,
assume a disputed right or copy a third-party implementation.

## Required evidence

Add every new file under `src/` and `include/` to the source list,
`library.json` and `idf_component.yml` in the same stage. Tests, `tools/` and
bench examples stay out of the package. If an example joins the package,
update `package_files()` in `scripts/check_repository.py` too. Put each
optional operation in its own source file and guard the whole file with one
build macro `LAN925X_ENABLE_<NAME>` that defaults to off. CI builds both
settings. Register host tests in CTest with
checks active in Release. Test through public calls against the chip model
from [stage 5](5_chip-model.md). Extend that model with the data sheet's behavior before
writing the operation, and keep its tables independent of production code.

For each bus operation assert the exact MOSI bytes, CS count, RX length,
device effect and maximum calls. Inject a refusal before CS, a short and a
late return, a lost reply after the chip accepted a command, a reset and a
failed CS release. Prove that a bad request is silent and that a failed
effect is never repeated. Report every open flag from
[stage 4](4_operation-result.md) and check the matching row of the recovery table from
[stage 14](14_reset-recovery.md). Test a second controller where state is involved.

Update the rows this stage owns in the [chip inventory](COVERAGE.md#close-gaps-by-feature)
with test names or the reason for a refusal. After [stage 36](36_fixture-cases.md) also
add a named case and a console command, or record why neither is safe.

Host results, target builds, bench measurements and master interoperability
are different kinds of evidence. Never infer one from another or carry a
result over to another part.

One lead owns public contracts, integration, review and the checkpoint.
With authorization, give one subagent the source and rights review and
another the independent test vectors. A solo lead performs the same reviews.

Follow hosted CI to its result for a stage that changes a shared contract,
the build or a workflow, and at stages 7, 14, 21, 35, 39, 40 and 51.
Focused local checks suffice for the others.

## Physical work

All rules above apply. A bench prompt describes a procedure. It never
authorizes physical access. Require explicit permission for the fixture and
case, safe limits and recovery, or report `BLOCKED` with the missing input.
Keep external outputs inhibited or connected only to approved isolated
test loads. Stop on unexpected drive, unknown state or uncertain cleanup.
No automatic retry, provisioning, flashing or irreversible test.

A bench stage is `COMPLETE` when its cases ran for at least one named
profile. Record each further part or board as another profile row in the same
report. A second board that is missing or fails does not reopen the first.
A measurement that contradicts the driver reopens the software stage.

Repeat [admission](55_fixture-admission.md) for every new setup. Key results
by model, independently identified revision, board and wiring, PDI, EEPROM
image, adapter, firmware build, clock and case. Set workload, sample counts,
limits, pass criteria and uncertainty **before** measuring. Drive the board
through the port from [stage 7](7_idf-port.md). Another live port needs the same
evidence of bounded return and retirement. Never use an unsupported
interface to discover which PDI is present.

A measurement may need an access that the library refuses. Send it as a
hand-written frame with the bench option from [stage 40](40_idf-exerciser.md), with the
controller closed, and run a new startup afterwards. Never relax a refusal in
the library to make a measurement possible.

Use the [qualification procedure](../verification.md#physical-run). Report
observations and failures, restoration, measured limits and redacted trace
references only. Keep raw captures private. A test peer is equipment. No
slave stack, external firmware or conformance claim is part of this sequence.
