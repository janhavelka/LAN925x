# Prompt 86 — Implement the campaign runner and compatibility measurements

Status: COMPLETE
Revision: 32941871d2e570727f2727efb2066f2636ef823d
Output: campaign-baseline
Checks: PASS

## Evidence

The independent audit resumed at the revision above with a clean tree.
The preceding implementation resumed from
`fa312ed7d3985844f6717752e3d5156fb17b436a`. Compared
[64](prompt_64.md) at `5502750f037dba034d31898aa1b5deeb13901321`
with its repairs through `6ea2cd3336322c9d137ff7371e5ade9a4836b1b1`
and checked all 23 paths in the checkpoint against that base. The inventory supplies
per-variant bench mappings and exclusions. Used the current package
consumer checks. Reviewed [7](prompt_7.md), [36](prompt_36.md),
[37](prompt_37.md), [38](prompt_38.md), [39](prompt_39.md) and
[40](prompt_40.md), the shared CLI, fixture cases, target and polling
port, the [measurement rules](../verification.md#physical-run) and
[case coverage](../prompts/COVERAGE.md). The solo review covered source
rights and independent vectors. No production API, register right,
package driver source or physical outcome changed.

### Paths and independent checks

Use the [numbered procedure](../campaign-baseline.md) with
`tools/lan925x_hil.py --campaign-plan` and the separate `--campaign`
modes. `sample`, `prepare`, `simulate`, `issue` and `replay` operate
only on private files. [Admission and evidence](../../tools/campaign.py)
join the existing case registry to the checked inventory. The firmware
selector accepts the generated firmware ID, fresh boot and request once.
The [table generator](../../tools/campaign_firmware.py) omits denied
operations. See [trial generation and comparisons](../../tools/campaign_trials.py),
[raw serial checks](../../tools/campaign_capture.py), [firmware dispatcher](../../examples/esp_idf_bringup/main/Campaign.h)
and [owner](../../examples/esp_idf_bringup/main/main.cpp).

| Case | Request and target | Evidence and independent test |
| --- | --- | --- |
| 65 | `admit` and every new setup, external only | Exact identity, pin and safety keys, EEPROM CRC, rail and pad thresholds. `test_declarations`, `test_issue_only_after_admission`. |
| 66 | `probe-*`, Probe and Reject | `wire_compare` matches literal MOSI, little-endian replies, dummy, edges, CS and receiver margin against [SPI timing](../spi.md#pin-and-register-timing). `campaignPaths`, `test_configurations`. |
| 67 | `blocking-*` and `stepped-*`, StartupCapture | Original DATA bytes and bounded call times, reader and strap masks, exact command list through deliberate mismatch. `campaignStartup`, `test_target_import`. |
| 68 | `reference`, UserRam, lower and upper Fifo, Alias, Range, lane and cut | Master is the second path. `fifo_compare` reconstructs lanes and counts from credit and DWORD traces. `campaignPaths`, `test_each_trial_requires_complete_evidence`. Upper access remains disputed. |
| 69 | Al, Manager, Remap, Repeat and Launch | Peer compares both maps, AL, first and last byte, release and repeat transitions. One staged launch at 0308/030C with no FIFO pop. `campaignPaths`, `test_dispatcher_transcripts`. |
| 70 | Monitor, Refresh, peer-observed expiry and IrqClock | `irqTrial`, ISR and CS correlation, repeated, masked and suppressed edges. Compare expiry to last refresh and gated crystal count. `notifications`, `interrupted`, `campaignPaths`. |
| 71 | Rollover, Difference, Latch, Pulse, ClockWrite, Start and Extension | Distinct clock domains, signed difference, compensated pad times, assignment and inactive readback. Separate 0300/0304 low-word trials for bits 3 and 4. `test_configurations`, `test_each_trial_requires_complete_evidence`. |
| 72 | FreeRun, Timer, Pin, Link, WrongPort and Eeprom | Independent interval, pad mV, partner and counter deltas, reader window by word, refusal and restore. `test_equipment_is_local`, `test_target_import`. |
| 73 | Load, Reset, Fault and new-boot revalidation | `workload` computes response, jitter, CS occupancy and rate. Order the supervisor transitions and reject replay, stale generation and failed cleanup. `test_statistics_and_deadline`, `test_dispatcher_transcripts`, `test_cut_requires_linked_validation`. |
| 74 | `evaluate` and `summary.json` | Allowlisted case keys, status, metrics and record digests only. `test_workspace_replay`, `test_equipment_is_local` and `test_interruption_is_terminal` trace success, exclusion and failure. |

Both disputed launches use the closed controller, two fixed frames,
a single deadline and fresh startup after complete retirement. Any
uncertainty ends that owner. The monitor never reads a consuming source
to recover evidence. Reviewed [manager ownership](../reference/process-data.md),
[clocks and event acknowledgement](../reference/events-and-clocks.md)
and [register and FIFO semantics](../reference/registers.md).
Remaining silicon questions stay with the existing inventory rows.

### Earlier resume review

- The previous two Release XML files contained only focused tests.
  Regenerated complete suites and replayed the actual C++ dispatcher's
  terminal output with `test_dispatcher_transcripts`. The paths covered then
  include the no-edge refusal, both startup forms, checked SM0 transfer,
  repeat, remap, timer and supervisor generation step. The importer
  checks the operation number, traffic, effects, completion and ordered
  data. `test_serial_issue_chain` checks the saved request before the
  next serial confirmation. `test_group_stops` injects lost, stale,
  reset, duplicate, malformed and unretired records in cases 65–73.
- Admission checks the saved channels, specific isolation conditions,
  selected service pads and supply and reset observations. Reviewed
  [reset limits](../hardware.md) in DS00001909A tables 18-9–18-12 and
  DS00003421B and DS00003422B tables 17-9–17-12. Short reset pulses,
  unknown wiring and missing state block issuance.
- Corrected FIFO input vectors and validation against the independent
  [FIFO rules](../reference/registers.md#process-ram-limits) and
  64-byte port. Check exact burst capacity, monotonic core progress
  and idle credits in both directions. Recheck the new manager base
  before attempting the stale token.
- AL Control acknowledgement belongs to the PDI under note 8 on
  pp. 239, 308 and 329 respectively. Only the selected campaign owner
  enables this action. The lost-DATA trace stops at exchange 15 after
  a single 0120 command. The ordinary monitor stays passive. Verify the
  final PDI refresh and both watchdog counter pairs independently.
- Split timed pulses from single acknowledgements. Compare 0910 as
  LATCH0 stimulus on 53/54 (pp. 349 and 371). Use steady RUN code 15
  and release the override (pp. 241, 310 and 331). Check peer bytes
  per load sample, actual read patterns, competition during faults
  and the first interrupted burst. Keep the profile proof and
  exclusions separate from any consumer qualification.

### Earlier local verification

Evidence is under `C:/esp/build/p86/resume` outside Git. The synthetic 40 MHz
LAN9254 example has 277 trial rows, 268 simulated, eight excluded by
pin routing and one by pulse mode. The reciprocal and acknowledgement
images cover the other routes. The tests
also exercise LAN9252 and LAN9253 and both rates. In the example the
first four lines cover admission. The stale-boot replay fails at the
second admission and stops all later trials. Removing pin equipment
leaves the timer and link comparisons available. Removing the peer
blocks RAM, manager handoff and dependent load tests. Replayed all
seven `verified/` workspaces and compared the two generated headers
and embedded seals with the linked images in `validation.log`.

- Strict MinGW C++17 Release default and all-feature builds, full CTest
  67/67 and 68/68. Debug all-feature UBSan trap with library assertions
  68/68. See `host.log`, `default-final.xml`, `all-final.xml` and
  `ubsan-isolated.xml`. A repeat UBSan pass during package builds
  timed out in `phy_observations` at 15.04 s. The first run passed
  in 13.00 s and the full isolated rerun passed in 14.50 s with the
  unchanged 15 s timeout. The `*-affected.xml` runs cover fixture
  cases, runner, campaign and exerciser after the LED correction in
  all three builds. The budget reports 592 and 640 B.
- Repacked PlatformIO and ESP-IDF archives, verified 93 files each and
  built and ran both extracted consumers in both source modes.
  `packages.log` records four passes. Only the CMake test registration
  differs from the original verified package extracts.
- Pinned ESP-IDF v6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`.
  Compiled 56 component units per configuration against the verified
  extraction with the pinned Xtensa compiler. Used retained SDK
  configuration, compile and linker inputs from the prompt 56 SPI2 build.
  Recompiled the current example, linked and inspected the maps and
  converted ELF files to binaries. See `images.log`, `relink.log`
  and `pads.log` for the final campaign relink. The six variants in `xtensa/` are
  offline, read, fast, bench with maintenance, campaign20 and campaign40.
  The check excludes polling from the undeclared image, ordinary bench
  selection from campaign builds and campaign tables from normal images.
- Repository checker and 21 mutation tests, inventory self-test, prompt
  metadata and eligibility, and whitespace checks passed. Next software
  prompt is 87. Python used a console interpreter and the local Windows
  sandbox adapter for subprocess pipes and temporary-directory permissions.
  No adapter or generated declarations ship with the project.

Fresh SDK configuration was unavailable during that run. The wrapper could
not activate esp-clangd. The sandbox denied the direct SDK subprocess
pipe and the escalation request failed. Direct CMake stalled at the
compiler ABI test. Those compile-only images used the pinned retained SDK inputs above.

### Independent audit of the checkpoint

Reviewed all three commits since `6ea2cd3`. Rechecked the stale
`audit/focused.log` failure against the current startup importer.
All fourteen Python tests passed with the checkpoint exerciser before
the new repairs. The earlier XML files predate the final checkpoint
changes. Keep them as evidence of that earlier run only.

- **65–67.** Checked the frozen table and `campaignStraps` against
  Product ID notes 40 and 44 (52 p. 292, 53 p. 363, 54 p. 385).
  Retain ignored first reads and every READY sample. Check each startup
  duration and the minimum total wire time. `test_discovery_and_injected_mismatch`
  and `campaignStartup` cover retry limits and mismatch termination.
- **68–69.** Reproduced FIFO traffic for an empty inbound and a full
  outbound mailbox. `handoff` now checks the same passive SM0 snapshot
  before a transfer and also rejects a buffer still open. `campaignPaths`
  checks the refusal on all three parts and both rates. In
  `campaignReplay` the test master publishes three different images,
  observes indices 1, 2, 1 and verifies one read of the latest image.
  Match the final index to the original status and release, using
  [manager ownership](../reference/process-data.md#open-and-close-a-buffer-exactly-once)
  (52 p. 274, 53 p. 345, 54 p. 367).
- **70–72.** A watchdog train shifted by 9 ms previously passed.
  Check all twelve refresh offsets and intervals including uncertainty.
  Separate the pre-select timestamp from physical CS, reject unexpected
  IRQ causes and require the calibrated crystal gate. Check negotiation
  completion on both stable link samples. See the [clock and watchdog
  tables](../reference/events-and-clocks.md) and [PHY observations](../architecture.md#read-a-phy-deliberately).
  `test_dispatcher_transcripts` now covers timed and acknowledged pulses,
  the first of two pending latch edges, rollover, signed difference,
  cycle writes, pins and optional ownership guards.
- **73–74.** A single CS previously sufficed for a complete FIFO workload.
  Reconstruct each frame from the independent poll counts and DWORDs.
  Check both sentinels, the terminal byte count and individual wire
  durations. The model times frames by size and exports its actual
  per-session trace. Validate reset commands against the
  [reset scopes](../reference/registers.md#reset-scopes), distinguish
  host, shared and retirement cuts, require confirmed retirement and
  high CS before recovery reset, and bind revalidation to the interrupted
  boot and supervisor clock. See `test_each_trial_requires_complete_evidence`,
  `test_cut_requires_linked_validation` and `test_statistics_and_deadline`.
  `test_serial_issue_chain` checks the saved request ledger through
  the last replayed command. Keep the model and serial records separate.

### Audit verification

The private audit directory is `C:/esp/build/p86/review86`. The console
Python interpreter used the local Windows adapter for scratch permissions
and subprocess pipes. No test changed system settings.

- `reproduce.log` records the checkpoint tests. `mail.log` and
  `negative-before.log` capture the defects. `negative-after.log` shows
  eight rejected controls. An additional EEPROM busy poll is legal.
  `test_target_import` requires the matching extra indirect read in
  the target byte count and rejects a transcript without it.
- Replayed seven new 277-row workspaces in `verified/` and recomputed
  each summary from its private records. The example simulated 268
  trials. The stale boot stopped at request 2. Missing peer equipment
  blocked dependencies and missing pin equipment left timer and link
  trials available. `validation.log` records the outcomes and six
  binary checks. Both campaign headers and embedded seals match their
  frozen inputs. No workspace granted physical credit.
- Rechecked both retained 93-file extractions against the package
  manifests and current source in `inputs.log`. The four extracted
  consumer runs in `../resume/packages.log` still cover these inputs.
- Configured and built campaign40 from scratch with the pinned v6.1.1
  SDK and the verified component extraction. Used the SDK console
  interpreter directly with component downloads disabled. See
  `C:/esp/build/r86/build40-external.log`. For campaign20 and the
  offline, read, fast and maintenance bench images, reused that build's
  SDK configuration, libraries and compiler and linker inputs. Compiled
  56 component sources per feature set, sharing the ordinary objects,
  and built each application's own main unit and board declaration.
  Linked and checked the maps and binaries in `target-final.log`.
- Both strict C++17 MinGW Release suites passed, default 67/67 and
  all features 68/68. See `default-full.xml` and `all-full.xml`.
  The Python importer checked 42 default and 47 all-feature dispatcher
  transcripts (`default-replay.log`, `all-replay.log`). The console,
  silent default image and campaign dispatcher remain separate.
  The budget example reports 592 and 640 B.
- In the unoptimized Debug UBSan run, 66/68 passed, including the
  campaign. `mii_management` and `phy_observations` exceeded their
  15 s limits both during the full suite and on a separate rerun
  (`ubsan-full.xml`, `ubsan-isolated-pair.xml`). Both unchanged binaries
  completed directly with exit code zero in 21.26 s and 22.78 s
  (`ubsan-mii-exit.log`, `ubsan-phy-exit.log`).
- The full all-feature Debug suite rebuilt with `-O1`, UBSan traps
  and `_GLIBCXX_ASSERTIONS` passed 68/68 (`ubsan-o1-full.xml`).
  The two tests took 3.68 s and 3.73 s with unchanged CTest limits.
  Verified all three passing XML reports against their registered
  test counts with no skips or disabled tests.
- Repository checks, all 21 mutation tests, the 309-row inventory
  self-test with 24 negative controls, campaign plan generation,
  prompt metadata and whitespace checks passed. See `repository.log`,
  `mutations.log`, `inventory.log`, `plan.log`, `promptset.log` and
  `next.log`. Prompt 87 is the next eligible software prompt.

### Limits

Arduino, Clang and AddressSanitizer
were not run for this stage. Hosted CI is deferred and unverified.
Merge and release gates remain in force. No discovery, serial connection,
flashing, real measurements, peer interoperability or conformance checks
ran. All physical rows remain open under 89. The optional profiles,
complete rehearsal and attended handoff retain their own prerequisites.
