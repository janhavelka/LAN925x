# Prompt 38 — Automate chip tests from one host script

Status: COMPLETE
Revision: 19c58b679ce575b48fb23458cfa4da254196eb52
Output: fixture-runner
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`8f2ee7952dfbd5804b52384bb7743bad3259dd12`.
Eligibility selected [38](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/38_fixture-runner.md) with 37 complete.
Checked the [console report](prompt_37.md), [wire format](../../examples/common/Lan925xCli.h),
[model binding](../../examples/01_bringup_cli/main.cpp) and
[case owner](../../examples/common/FixtureCases.h) against the checkout.
Results below cover the working changes on this base.

The [host script](../../tools/lan925x_hil.py) selects one case, adding
startup where required. It lists [inventory](../reference/chip-inventory.json)
names offline and checks them against console help before live commands.
[Usage](../../examples/01_bringup_cli/README.md#run-a-named-case) covers
dry run, maintenance confirmation, failure handling and the optional
serial profile. [CTest](../../CMakeLists.txt) registers the
[runner suite](../../tests/test_hil.py) for the existing host workflow.
No workflow, public API, package list, driver or console changes.
This tool adds no chip operation or new inventory row.

- Default to a fresh model process and a random starting request number.
  Capture boot on the first version reply. Serial requires an explicit
  port, case, fixture reference, independent version declaration, boot,
  generation and unused request range. No port enumeration.
- Match every line by request and boot. Verify the firmware, library,
  source and board profile before execution and again before publishing
  each observation. Check generation including the digital reset increment.
  Bound each request by elapsed time, 64 lines and 384 bytes per line.
- Create one exclusive JSON Lines file. Flush the plan, limits and each
  request before dispatch. Preserve reply lines including native errors,
  open flags and restoration. Only a verified terminal, sample and identity
  can produce an observation. A missing final completion leaves the run
  incomplete. Never replay a command to resolve an uncertain effect.

### Evidence boundary and review

Used the [qualification record](../verification.md#physical-run), the
[worksheet](../reference/LAN925x-bring-up.pdf) page 1 and the
[example boundary](../../examples/README.md). The fixture reference links
to separately maintained wiring, image, limits, trace and recovery evidence.
Serial provenance alone cannot establish qualification. Host and cached
observations cannot establish measurements.

Verified the local reference cache offline. Checked the ID_REV split
and revision-dependent default in DS00001909A §16.1.1 p. 302,
DS00003421B §15.1.1 p. 376 and DS00003422B §15.1.1 p. 398, including
note 1 on each part. SPI ceilings and PDI declarations follow the
[existing probe](../host-probe.md) and [startup](../architecture.md#compatibility-startup)
contracts. See the same editions pp. 103 and 242, 142 and 311, 163 and
332 respectively. The external EEPROM geometry and release checks follow
[prompt 28](prompt_28.md). No change to ownership or disputed rights.

Two parallel read-only reviews covered sources and independent failure
vectors. Confirmed identical cached responses except for request ID,
reset generation 5 to 6 under one boot, model-only firmware binding,
skipped LAN9252 PDI error, late launch and failed release. Integrated
these checks into the runner tests.

### Local checks

- Python 3.12.10, ten test groups. Ran all 17 names per part on LAN9252,
  LAN9253 and LAN9254 with synthetic revisions 1234h and 5678h, four-wire
  SPI 80h mode 3 at 40 MHz and a 64-word external EEPROM. Checked cached
  lookup, skip, unknown and disabled cases separately from simulated
  results. A byte-stream stub tested serial selection, boot, CRLF,
  provenance refusals and cached output. Listing and dry run opened nothing.
- Replayed stale, swapped and mixed replies to identical version and
  resources commands. Compared logged requests and observations against
  the original plan. Rejected changed part, firmware, boot, generation,
  sample, limits, cleanup, source and outcome, truncated and missing
  lines. Checked busy, missing pins, late startup and failed CS release.
  Suppressed replies after model execution of AL consumption, scratch
  and digital reset. EOF, timeout and interruption each left exactly
  one dispatch and no completion. Maintenance-on supplied actual model
  effects. Maintenance-off also exercised lost replies by replaying a
  maintenance-enabled declaration.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  exceptions and RTTI disabled. Verified both library features and
  console maintenance off, then both on. Each passed 43/43 CTest suites
  including `fixture_runner` after the final edits.
- Verified 62 files in each PlatformIO 6.1.19, managed 6.2.0 and ESP-IDF
  extraction, comparing the serialized component manifest as YAML.
  No tools or tests shipped. Both PlatformIO native clients and the
  extracted CMake target and source clients passed.
- ESP-IDF wrapper activation could not locate esp-clangd. Used process-local
  paths to the installed 6.1.1 SDK and tools. The verified component
  built for ESP32-S3 in the packaged consumer, offline and compile-only
  declared examples. Each produced 31 component objects, ELF and binary.

### Phase c independent review

Phase c began with main equal to origin/main at
`7278f6ffa82439062d9bb8fb1f6c2fcda7eb1fc9`.
The native receipt on `8f2ee79` covered the phase b edits. Both inventory
checks, whitespace, Release build, 43/43 tests, eligibility, reports,
repository checks and 13 repository tests passed. Reviewed all eight
paths against [prompt 38](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/38_fixture-runner.md), the console
and case contracts, qualification procedure, worksheet page 1 and
example boundary. Two fresh parallel read-only reviews covered sources
and rights, and independent transcript vectors.

Verified the local PDF cache and revisited the three editions cited above.
Additional page references for the checks follow.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Pin mux and READ, FASTREAD, WRITE figures | 12–16, figs. 10-4/5/11 | 13–14, figs. 9-6/7/13 | 13–15, figs. 9-6/7/13 |
| CSR flows, alignment note 4 and User RAM | 209–210, 218, 293 | 277–278, 288, 364 | 298–299, 309, 386 |
| RAM size, DL status, AL Control note 8, PDI error code | 228, 238–239, 256 | 298, 307–308, 327 | 319, 328–329, 349 |
| EEPROM status and algorithm, SM Status, System Time latch | 261–262, 274, 278 | 332, 345, 349 | 354, 367, 371 |
| PHY ID MSB, timer count, HW_CFG READY bit 27 | 148, 299, 304 | 210, 373, 377 | 231, 395, 399 |

Reproduced false successes with the original request, boot and firmware
IDs intact. Updated the [script](../../tools/lan925x_hil.py),
[tests](../../tests/test_hil.py) and [usage](../../examples/01_bringup_cli/README.md#run-a-named-case)
on top of `7278f6f`.

- A diagnostics reply could stand in for the skipped LAN9252 PDI error
  case. Refuse that selection before connection because 030Eh is
  reserved on this part. Also reject an actual skip on a supported name.
  Bind cached RAM capacity to the part. Reject duplicate profile fields
  and design revision FFFFh before opening a port.
- Check time and exchange budgets before startup. Check wire totals
  against the exchanges of the last operation and require consistent
  progress for every effect. Scratch needs 20 calls, verified restoration
  and the inverse of the saved DWORD. Clock requires a completed latch.
- Reject samples wider than the returned field. Check startup against
  the [EEPROM status mask](../../src/StartupRecipe.cpp) and reset against
  the [READY check](../../src/HostProbe.cpp). No new chip access, change
  of rights or change to the console, library or package inputs.

### Phase c checks

- Reused the strict C++17 Debug UBSan model builds. Checked cache
  switches and compiler definitions. Features and maintenance both off,
  then both on, each passed the four focused console and fixture suites
  and 43/43 CTest suites. Python 3.12.10 ran 14 runner test groups.
- An independent replay used 44 successful model runs with maintenance
  off and 50 with it on, across the three profiles above. Removed each
  line in turn, changed its request number or changed its boot. All
  8,946 variants failed without publishing the selected observation.
  Checked dispatch order and the request, boot, firmware and outcome
  of each successful observation against the original plan and replies.
- In 36 additional byte-stream simulations, reserved the last six
  request IDs of a boot. Checked the flushed record before each write.
  Injected short writes, interruptions, timeouts and wrong final firmware
  for AL consumption, scratch and digital reset on each part. Each run
  stopped after one dispatch of the selected command. No selected
  observation, retry or completed run.
- Matched 62 inputs in each of the three phase b extractions, with
  YAML comparison for the component manifest. Both PlatformIO native
  clients and both CMake client modes passed again. Verified example
  sources, SDK and target metadata, 31 component objects, ELF and
  binary for each previous ESP32-S3 build. No target rebuild.

### Phase d correction

The wrapper verified main equal to origin/main at
`5ec7ca98c1e3b90ba8ba2fe09360709e6daf7510`.
The edit receipt on `7278f6f` passed both inventory checks and all native
and repository checks. Clean acceptance on `5ec7ca9` passed whitespace,
strict C++17 Release configure and build with both switches off, 43/43
tests, the offline budget example, eligibility, reports, repository
checks and 13 repository tests. The LAN9253 example used 592 and 640
bytes with four SyncManagers. This receipt predates the corrections below.

Reviewed the eight paths from `8f2ee79`, the qualification record,
worksheet page 1, offline example boundary and console contract.
Two fresh parallel read-only reviews covered sources and rights and
independent vectors. Reproduced 13 false successes on the accepted
source. A timer reply passed for IRQ. A different manager, PHY or
EEPROM word could pass for index zero. An AL Control read could pass
with the SM0 target or a single exchange. Matching inflated limits
in help and operation output could also pass.

- The [console](../../examples/common/Lan925xCli.h) now appends the
  executed case and index to progress and advertises them in help.
  The [runner](../../tools/lan925x_hil.py) refuses an older console
  before startup. See the [rebuild note](../../examples/01_bringup_cli/README.md#replies-and-integration).
  No new command, chip operation, public API or package input.
- Check the selected case's exact limits, host phase and offset,
  completed CSR direction, width and address, exchange counts and
  full-duplex totals. The last public call in scratch is a four-exchange
  readback within the 20-exchange case. Managed reads include at least
  two status polls and end with release verification.
- Verified 32 cached PDFs and rechecked the SPI figures, CSR flows
  and relevant register pages above. Additional references follow.
  The [CSR reader](../../src/CoreAccess.cpp) ignores reserved CMD bits
  29–19. The runner checks BUSY clear and the same defined fields.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| CSR DATA, CMD, size and alignment | 217–218 table 12-14 | 287–288 table 11-17 | 308–309 table 11-17 |
| INT_STS, FREE_RUN, Product ID straps | 59, 300, 292 note 40 | 66, 374, 363 note 44 | 66, 396, 385 note 44 |
| AL request, EEPROM and MI access state | 252, 261, 267 | 323, 331, 338 | 345, 353, 360 |

### Checks on the correction

- Updated [console](../../tests/test_console.py) and [runner](../../tests/test_hil.py)
  regressions. Corrected the new field-index assertion to follow the
  existing SM3 request on 52 and SM7 on 53/54. Rebuilt strict GCC 15.1
  Debug with trapping UBSan. Both switches off and both on each passed
  four focused suites and 43/43 full tests. Optimized NDEBUG consoles
  against extracted headers passed six console and 17 runner groups
  with each opposite combination of library features and maintenance.
  For a confirmed scratch request, the old executable received only
  version and help. The rebuilt model executed scratch once.
- A temporary model harness replayed 224 successful cases on the three
  parts at 20 and 40 MHz with two and three ports. These included 24
  final-poll reads at 284 exchanges for PHY and 1,108 or 1,112 for EEPROM.
- Checked 94 successful plans and observations against their original
  commands, boot and firmware. Rejected 8,946 individual line omissions,
  stale request numbers and changed boots. Substituted another case's
  genuine reply with matching IDs in 894 runs. All failed. Stopping at
  72 different reply prefixes after AL consumption, scratch or digital
  reset left exactly one dispatch and no selected observation.
- Matched 62 inputs in each of the three extractions and reran both
  PlatformIO native and CMake consumer modes. Verified previous ESP-IDF
  6.1.1 application artifacts for ESP32-S3. Compiled the updated console
  separately with Xtensa GCC 15.2 and extracted headers in both
  maintenance settings. No application rebuild or target execution.

### Phase d sample validation

The wrapper verified main equal to origin/main at
`2cf103fda3f8dd3cb5bc6bee95c17e6f23c46061`.
The edit receipt on `5ec7ca9` passed both inventory checks and all native
and repository checks. Clean acceptance on `2cf103f` passed whitespace,
strict C++17 Release build, 43/43 tests, offline budget, eligibility,
reports, repository checks and 13 repository tests. This receipt predates
the following [runner](../../tools/lan925x_hil.py) change.

Reviewed the ten prompt paths, qualification record, worksheet page 1
and example boundary. Verified 32 cached PDFs. Two fresh parallel
read-only reviews covered sources and rights, and independent replays.
The latter rejected 1,386 case substitutions and 8,946 line faults.
Across 216 partial replies, 12 timeouts and 18 interruptions the selected
effect was dispatched once per run. The source review identified two
impossible successful samples with intact request, boot and firmware.

- [Link](../../src/AlDl.cpp) reports success only with DL Status bit 0
  set. Physical link alone cannot establish that the external EEPROM
  loaded and the PDI is operational. See DS00001909A pp. 238–239,
  DS00003421B pp. 307–308 and DS00003422B pp. 328–329.
- [Field access](../../src/FieldAccess.cpp) masks SM Status with `0xFB`.
  Bit 2 is reserved in the same editions on pp. 274, 345 and 367.
  The runner now checks both producer guarantees before publishing.
  No change to the driver, console protocol or package.

Reproduced both failures on all three parts with both switches off and
both on. The three new [regression vectors](../../tests/test_hil.py)
failed before the fix and passed afterward.

- Replayed 94 valid plans including the last request number of a boot.
  Matched dispatch, request, boot and firmware. Rejected all 12 changed
  samples and 376 stale, reordered or mismatched replies. Checked every
  16-bit link and 8-bit field value per part and both out-of-range
  boundaries. A serial stub accepted six alternate valid samples and
  rejected 24 sample, provenance, boot or firmware faults.
- Strict GCC trapping UBSan passed 43/43 with both switches off and
  43/43 with both on. Both opposite combinations passed six console
  and 17 runner groups each. Matched 62 inputs in each extraction,
  reran both PlatformIO native clients and both CMake consumers and
  verified the three existing ESP-IDF 6.1.1 ESP32-S3 builds.

### Phase d status checks

The wrapper verified main equal to origin/main at
`522a5a611117cedd6fb7616323e6f7c209d13c24`. The edit receipt on
`2cf103f` passed both inventory checks, 43 native tests and the repository
checks. Clean acceptance on `522a5a6` passed whitespace, strict C++17
Release configure and build with both switches off, 43/43 tests including
`fixture_runner`, offline budget, eligibility, reports, repository checks
and 13 repository tests. The receipt predates the status checks below.

Rechecked the qualification record, worksheet page 1 and offline examples.
Two fresh parallel read-only reviews covered sources and rights and
independent replay. Reproduced 30 false link observations and six false
IRQ observations across the three parts using Release and maintenance
models. Reviewed the sample producers for all 17 cases. Two checks were
missing in [the runner](../../tools/lan925x_hil.py).

- The previous link sweep checked readiness and width alone.
  [AlDl](../../src/AlDl.cpp) also applies the [passive mask](../../src/FieldAccess.cpp)
  before reporting DL Status. Reject bits 3, 7, 14 and 15 even with bit
  0 set. See the DL Status pages above.
- [IRQ status](../../src/HostIrq.cpp) goes through
  [readCheckedWord](../../src/Controller.cpp), which treats an all-ones
  word as a floating bus. The [free-running counter](../../src/HostTimers.cpp)
  permits that value before rollover. Rechecked INT_STS and FREE_RUN in
  DS00001909A pp. 59 and 300, DS00003421B pp. 66 and 374 and
  DS00003422B pp. 66 and 396.

The two [replay regressions and 12 reserved-bit checks](../../tests/test_hil.py)
failed before the fix and passed afterward. No driver, protocol or package
change. On the corrected script the following checks passed.

- Matched 94 JSON Lines runs to their commands, boot and firmware.
  Rejected 448 corrupted replies. Interrupted 48 replies to AL consumption,
  scratch and reset without replay or a selected observation. A serial
  stub accepted 24 valid samples and rejected 27 invalid ones.
- Checked every link and field value and the adjacent out-of-range values
  per part. Exactly 2,048 DL Status and 128 SM Status values passed per part.
- Strict GCC trapping UBSan passed 43/43 with both switches off and 43/43
  with both on. Each opposite combination passed six console and 18 runner
  groups. Matched 62 inputs per extraction, reran both PlatformIO native
  and CMake clients and verified the three existing ESP-IDF 6.1.1 ESP32-S3
  builds.

### Phase d acceptance

The wrapper started from clean main at the revision above, equal to
origin/main. The edit receipt on `522a5a6` passed both inventory checks,
43 native tests and the repository checks. Clean acceptance on `19c58b6`
covered the status corrections. Whitespace, strict C++17 Release configure
and build with both switches off, 43/43 tests including `fixture_runner`,
offline budget, eligibility, reports, repository integrity and 13 repository
tests passed. The two LAN9253 layouts used 592 and 640 bytes with four
SyncManagers.

Reviewed all ten prompt paths from `8f2ee79`, the console and case
contracts, qualification procedure, worksheet page 1 and example boundary.
Verified 32 cached PDFs and rechecked the status register pages cited
above. Two fresh parallel read-only reviews covered sources and rights
and independent transcript replay. Neither found a blocker.

- Across LAN9252, LAN9253 and LAN9254, the independent replay matched
  94 successful plans to the case, request, boot, firmware, part,
  generation, sample and source through request 4294967295. It rejected
  9,698 corrupt transcripts including stale and swapped replies. At 216
  reply boundaries, EOF, cancellation or timeout after AL consumption,
  scratch or digital reset left one dispatch and no selected observation.
- In 144 additional serial stub runs, checked the flushed request before
  every write with the maximum boot and firmware IDs. All 18 valid runs
  passed, including reset generation rollover. All 126 stale, mismatched,
  corrupt, short-write or interrupted runs stopped without replay or a
  selected observation. These were byte-stream simulations only.
- Reran the strict trapping UBSan builds with both switches off and both
  on. Each passed 43/43 suites. Each opposite combination passed six
  console and 18 runner groups. Matched 62 inputs in each extraction
  and reran both PlatformIO native clients and both CMake consumer modes.
  Verified the existing ESP-IDF 6.1.1 ESP32-S3 application inputs, 31
  component objects, ELF and binary per build. No target rebuild.

Only the ledger, index and this report changed at closure. Hosted CI
deferred. Clang and ASan unrun. Fixture admission remains closed. No
port access, hardware, target execution, measurements, interoperability
or conformance evidence.
