# Execution contract

1. Read [AGENTS.md](../../AGENTS.md), the [decisions](../decisions.md) and
   [architecture](../architecture.md). Verify the selected prompt, prerequisites
   and producer reports against the current tree. Preserve unrelated work.
2. Follow `prompts` in [SEQUENCE.json](SEQUENCE.json) in array order. Finish a
   software prompt in one session. The attended campaign can span multiple
   setups. `PARTIAL` means an interrupted prompt with actionable work left.
   `BLOCKED` names the missing input, permission, toolchain or evidence, the
   condition for resuming and the next action. `COMPLETE` needs all evidence
   for the scope its report declares. If a tested contract changes, rerun the
   affected suites, fix them and record it in the current report. Leave
   completed rows and prompt numbers alone. Only the lead reopens a row, and
   then with every completed prompt that depends on it.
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
   and the prompt's report together. Record actual artifacts and limitations.
   Run the relevant tests, the repository checks in [AGENTS.md](../../AGENTS.md)
   and `python3 scripts/check_promptset.py`. The checker validates metadata only.

## What belongs in a prompt

Implement the chip operation, its refusals and its tests. Leave the decision
to use it with the caller. Use the [ownership test](../architecture.md#what-belongs-in-this-repository)
before expanding a prompt. The library never replays an uncertain effect
or polls in the background. The caller owns persistent settings. The
stack handles mailbox protocols and application state requests. A prompt that says the
caller must allow something asks for a plain parameter or a build option.
Do not build permits, leases or an authorization framework. The mapping
token of [prompt 16](../reports/prompt_16.md) and the window session of [prompt 17](../reports/prompt_17.md)
are plain values that describe a buffer.

Every chip function that the host can use gets an implementation, even if no
current product needs it ([L925-D19](../decisions.md)). Functions outside the
standard path are build options and stay off by default. A gap or conflict in
the data sheets is no reason to drop a function. Implement the documented
form, mark it bench-unverified and name the bench prompt that decides.
Refuse only what the silicon or network ownership forbids to the host.

Require device-specific behavior to be traceable to a data sheet page and
revision. Reject unsupported modes before any traffic. Do not remove a test,
present a disputed right as confirmed or copy a third-party implementation.

## Required evidence

Add every new file under `src/` and `include/` to the source list,
`library.json` and `idf_component.yml` in the same prompt. Tests, `tools/` and
bench examples stay out of the package. If an example joins the package,
update `package_files()` in `scripts/check_repository.py` too. Put each
optional operation in its own source file and guard the whole file with one
build macro `LAN925X_ENABLE_<NAME>` that defaults to off. Build both
settings. Register host tests in CTest with
checks active in Release. Test through public calls against the chip model
from [prompt 5](../reports/prompt_5.md). Extend that model with the data sheet's behavior before
writing the operation, and keep its tables independent of production code.

For each bus operation assert the exact MOSI bytes or bus cycles, CS count,
RX length, device effect and maximum calls. Inject a refusal before CS, a short and a
late return, a lost reply after the chip accepted a command, a reset and a
failed CS release. Prove that a bad request is silent and that a failed
effect is never repeated. Report every open flag from
[prompt 4](../reports/prompt_4.md) and check the matching row of the recovery table from
[prompt 14](../reports/prompt_14.md). Test a second controller where state is involved.

Update the rows this prompt owns in the [chip inventory](COVERAGE.md#close-gaps-by-feature)
with test names or the reason for a refusal. Add a [named case](../../examples/common/README.md)
and a console command, or record why neither is safe.

Host results, target builds, bench measurements and master interoperability
are different kinds of evidence. Never infer one from another or carry a
result over to another part.

One lead owns public contracts, integration, review and the checkpoint.
With authorization, give one subagent the source and rights review and
another the independent test vectors. A solo lead performs the same reviews.

## Commits, CI and unattended runs

Under AgentCore the runner commits after each session and pushes after a
review that ends `COMPLETE`. Leave your changes in the worktree and never
commit, push or start CI. `Revision` in the report is the commit the session
started from. Describe the tested changes on top of it. In a manual session
the lead follows [AGENTS.md](../../AGENTS.md).

The [owner's CI rule](../../AGENTS.md#ci-and-local-verification) covers
the whole [sequence](SEQUENCE.json) (`runner_ci` is `deferred`). All runners
apply it to every prompt, including physical work, retries, reviews and
resumes. Do not dispatch, inspect, poll or wait for hosted CI. Neither a
completed selection nor a blocked bench session requires a CI handoff.
GitHub can still run workflows automatically on push or pull request.

Once local checks, required reviews and any required measurements pass,
mark the ledger `COMPLETE`. AgentCore reviewers end with `RESULT: COMPLETE`.
Hosted CI is outside the task, so never return `RESULT: CI_PENDING` for it.
Keep failures and missing prerequisites open. Record hosted CI as deferred
and list unrun jobs separately from passing local checks. The lead checks
the exact final published revision outside the queue after the whole plan
or on explicit request. Preserve required merge and release checks.

Where a prompt mentions CI, add the job or configuration and run the same
commands locally. Leave checks available only on
the hosted runner for later verification. On Windows these may include
Clang and the address sanitizer. Run the required local builds and tests
using the Windows commands below.

| Check | Command |
| --- | --- |
| Host tests | CMake with `-DLAN925X_BUILD_TESTS=ON`, then `ctest --no-tests=error` |
| Undefined behavior | The same with `-DCMAKE_CXX_FLAGS="-fsanitize=undefined -fsanitize-trap=all -D_GLIBCXX_ASSERTIONS"` |
| PlatformIO package | `python scripts/check_package.py platformio <new folder>` |
| ESP-IDF package | The Python of the pinned SDK, `C:/esp/v6.1.1/tools/python_env/idf6.1_py3.12_env/Scripts/python.exe scripts/check_package.py esp-idf <new folder>` |
| ESP32-S3 build | `C:/esp/idf.cmd 6.1.1 -C <example> -B C:/esp/build/<name> -D IDF_TARGET=esp32s3 -D LAN925X_ROOT=<library> build` |

Never ask a question in an unattended session. Choose the option that follows
the [decisions](../decisions.md) and record it. An uncertain chip fact, a page
that cannot be downloaded or missing hardware does not block a software
prompt. Record it as an evidence gap in the inventory. Report
`RESULT: BLOCKED` only if the required code or local checks cannot be
finished, for example because the pinned ESP-IDF is missing. First finish
everything that does not need the missing part. Bench prompts follow the rules
in the next section.

If the sandbox refuses the short ESP-IDF build folder outside the repository,
build in an ignored folder such as `build-idf/` instead.

## Physical work

Finish all software through [93](93_integrated-rehearsal.md) before the
single attended [campaign 94](94_hil-campaign.md). Existing references to
bench prompts 65–85 mean the [case specifications](README.md#hil-cases).
They supply measurement procedures and evidence keys only. Implement and
rehearse all commands, firmware, controls, comparison and reporting offline.
Return defects to software preparation and requalify affected results.

All rules above apply. A bench prompt describes a procedure. It never
authorizes physical access. Require explicit permission for the fixture and
case, safe limits and recovery, or report `BLOCKED` with the missing input.
Keep external outputs inhibited or connected only to approved isolated
test loads. Stop on unexpected drive, unknown state or uncertain cleanup.
No automatic retry, provisioning, flashing or irreversible test.

A case needs passing checks on at least one named profile for its declared
scope. Record each further part or board as another profile row in the same
report. A second board that is missing or fails does not reopen the first
profile. Campaign completion requires a complete result for every case.
If a measurement contradicts the driver, record the affected report and
return the defect to offline preparation. Reopen affected active work
under lead control and repeat rehearsal. While preparing a new handoff, mark 94
and its started cases `BLOCKED`. Retain the old evidence under its exact
build. Rehearse again before a new measurement.

Repeat [admission](94_case-65-fixture-admission.md) for every new setup. Key results
by model, independently identified revision, board and wiring, PDI, EEPROM
image, adapter, firmware build, clock and case. Set workload, sample counts,
limits, pass criteria and uncertainty **before** measuring. Drive the board
through the port from [prompt 7](../reports/prompt_7.md). Another live port needs the same
evidence of bounded return and retirement. Never use an unsupported
interface to discover which PDI is present.

A measurement may need an access that the library refuses. Prepare and
review the exact frame offline. Only the rehearsed, separately authorized
procedure may send it with the bench option from [prompt 40](../reports/prompt_40.md),
with the controller closed. Run a new startup afterwards. Never relax a
refusal in the library to make a measurement possible.

Use the [qualification procedure](../verification.md#physical-run). Report
observations and failures, restoration, measured limits and redacted trace
references only. Keep raw captures private. A test peer is equipment. No
slave stack, external firmware or conformance claim is part of this sequence.
