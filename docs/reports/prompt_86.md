# Prompt 86 — Implement the campaign runner and compatibility measurements

Status: COMPLETE
Revision: 6ea2cd3336322c9d137ff7371e5ade9a4836b1b1
Output: campaign-baseline
Checks: PASS

## Evidence

The revision identifies the reviewed input to this worktree. Compared
[64](prompt_64.md) at `5502750f037dba034d31898aa1b5deeb13901321`
with its repairs through the revision above. The inventory now supplies
per-variant bench mappings and exclusions. Used the current package
consumer checks. Reviewed [7](prompt_7.md), [36](prompt_36.md),
[37](prompt_37.md), [38](prompt_38.md), [39](prompt_39.md) and
[40](prompt_40.md), the shared CLI, fixture cases, target and polling
port, the [measurement rules](../verification.md#physical-run) and
[case coverage](../prompts/COVERAGE.md). The solo review covered source
rights and independent vectors. No production API, register right,
package source or physical outcome changed.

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
| 69 | Al, Manager, Remap, Repeat and Launch | Peer compares both maps, AL, first and last byte, release and repeat transitions. One staged launch at 0308/030C with no FIFO pop. `campaignPaths`, `test_target_import`. |
| 70 | Monitor, Refresh, peer-only expiry and IrqClock | `irqTrial`, ISR and CS correlation, repeated, masked and suppressed edges. Compare expiry to last refresh and gated crystal count. `notifications`, `interrupted`, `campaignPaths`. |
| 71 | Rollover, Difference, Latch, Pulse, ClockWrite, Start and Extension | Distinct clock domains, signed difference, compensated pad times, assignment and inactive readback. Separate 0300/0304 low-word trials for bits 3 and 4. `test_configurations`, `test_each_trial_requires_complete_evidence`. |
| 72 | FreeRun, Timer, Pin, Link, WrongPort and Eeprom | Independent interval, pad mV, partner and counter deltas, reader window by word, refusal and restore. `test_equipment_is_local`, `test_target_import`. |
| 73 | Load, Reset, Fault and new-boot revalidation | `workload` computes response, jitter, CS occupancy and rate. Order the supervisor transitions and reject replay, stale generation and failed cleanup. `test_statistics_and_deadline`, `test_interruption_is_terminal`. |
| 74 | `evaluate` and `summary.json` | Allowlisted case keys, status, metrics and record digests only. `test_workspace_replay`, `test_equipment_is_local` and `test_interruption_is_terminal` trace success, exclusion and failure. |

Both disputed launches use the closed controller, two fixed frames,
a single deadline and fresh startup after complete retirement. Any
uncertainty ends that owner. The monitor never reads a consuming source
to recover evidence. Reviewed [manager ownership](../reference/process-data.md),
[clocks and event acknowledgement](../reference/events-and-clocks.md)
and [register and FIFO semantics](../reference/registers.md).
Remaining silicon questions stay with the existing inventory rows.

### Local verification

Evidence is under `C:/esp/build/p86` outside Git. The synthetic 40 MHz
LAN9254 example has 275 trial rows, 269 simulated and six excluded by
pin routing. The reciprocal image covers the other routes. The tests
also exercise LAN9252 and LAN9253 and both rates. In the example the
first four lines cover admission. The stale-boot replay fails at the
second admission and stops all later trials. Removing pin equipment
leaves the timer and link comparisons available. Removing the peer
blocks RAM, manager handoff and dependent load tests.

- Strict MinGW C++17 Release default and all-feature builds, full CTest
  67/67 and 68/68. Debug all-feature UBSan trap with library assertions
  68/68. See `matrix.log`, the three test logs and XML reports. The
  fixture runner, campaign suite, console and exerciser run inside CTest.
- PlatformIO and ESP-IDF component archives verified 93 files each.
  `clients.log` covers both extracted consumers in both source modes
  and the standalone library audit.
- Pinned ESP-IDF v6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`.
  Compiled 56 component units per configuration against the verified
  extraction with the pinned Xtensa compiler. Used retained SDK
  configuration, compile and linker inputs from the prompt 56 SPI2 build.
  Recompiled the current example, linked and inspected the maps and
  converted ELF files to binaries. The six variants in `xtensa/` are
  offline, read, fast, bench with maintenance, campaign20 and campaign40.
  The check excludes polling from the undeclared image, ordinary bench
  selection from campaign builds and campaign tables from normal images.
- Repository checker and mutation tests, inventory self-test, prompt
  metadata and eligibility, and whitespace checks passed. Next software
  prompt is 87. Python used a console interpreter and the local Windows
  sandbox adapter for subprocess pipes and temporary-directory permissions.
  No adapter or generated declarations ship with the project.

### Limits

Fresh SDK configuration was unavailable locally. The target evidence
covers the pinned retained SDK inputs. Arduino, Clang and AddressSanitizer
were not run for this stage. Hosted CI is deferred and unverified.
Merge and release gates remain in force. No discovery, serial connection,
flashing, real measurements, peer interoperability or conformance checks
ran. All physical rows remain open under 89. The optional profiles,
complete rehearsal and attended handoff retain their own prerequisites.

