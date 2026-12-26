# Prompt 38 — Automate chip tests from one host script

Status: PARTIAL
Revision: 8f2ee7952dfbd5804b52384bb7743bad3259dd12
Output: fixture-runner
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [38](../prompts/38_fixture-runner.md) with 37 complete.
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

Phase c independent review and phase d clean acceptance remain open.
Wrapper Release and repository checks are pending for this checkpoint.
Hosted CI deferred. Clang and ASan unrun. No port access, hardware,
measurements, interoperability or conformance evidence.
