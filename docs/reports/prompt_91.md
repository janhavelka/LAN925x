# Prompt 91 — Collect independent equipment and peer observations

Status: COMPLETE
Revision: 8691d15d5a51a239b0cbc7277846e6bc3454d08b
Output: equipment-observations
Checks: PASS

## Evidence

Reviewed `adf9280` and `8691d15` against `13ff35d` and tested the
additional changes in this worktree. The review began on `main` with
two local commits ahead of the local tracking ref and no pending edits.
AgentCore owns synchronization and publication.

The [equipment commands](../../tools/lan925x_hil.py) map each frozen
request to instruments, worksheet fields, units, time limits, separate
permissions, stimuli and restoration channels. Case 74 derives its
result from the baseline. The [importer](../../tools/campaign_equipment.py)
uses [private file exports](../campaign-baseline.md#import-independent-equipment-exports)
for scope or logic traces, power and supervisor observations, EtherCAT
peer records, external hosts and auxiliary instruments. It uses the
worksheet shape to select fields. Each reading comes from an export.
Replay checks exact export bytes by digest. Private identifiers and
native records stay in the session directory.

The [evaluator](../../tools/campaign.py) compares the measurements and
firmware lines using the existing baseline and optional checks. The
[permit check](../../tools/campaign_bundle.py) binds an equipment request
to the ordered admissions. The [transport](../../tools/campaign_transport.py)
retains that requirement through serial capture. File-only trials can
use an empty target command list. No driver, firmware procedure,
chip inventory row or physical case changed.

## Independent review

Paths below are relative to `C:/esp/build/p91a`. The earlier evidence
remains in `p91` and `p91v` alongside it.

- `map.log` identified required roles with no assigned readings. The
  mapping now distinguishes the two ends of a manager transfer,
  assigns the disconnected sleep and no-wait controls to an external
  host, and checks independent gates, signed clock offsets and quiet
  channels. The supervisor always supplies its lifecycle record.
- `before.log` reproduced five false accepts. Offline replay ignored
  a retained permit after removal of the acquisition marker. Import
  accepted a repeated request using a previous success, a console
  export on a silent trial, a late fault stimulus and a displaced
  probe trace. `after.log` records all five refusals. The importer
  checks the log position, room for both records and the file set.
  The export convention sets reset exit to zero for the probe.
  An injected stop must match the abort time.
- The old recorded-format sample assigned reset timing to the scope.
  The checkpoint requires the supervisor to supply it. A fresh
  synthetic export in `recorded-format-final/` passed with a matching
  permit. Removing the permit stopped comparison. See `recorded.log`
  and `current.log` for this check and the repeated checkpoint controls.
  `negative.log` records ten additional refusals, including access
  before the independent clock gate ended, an injection one picosecond
  before the abort and restoration one picosecond over budget.

## Local verification

| Scope | Results and evidence |
| --- | --- |
| Matrix | `shapes.log` covers 4,987 synthetic worksheet round trips across 79 channel layouts and 17 instrument roles. The 397 frozen exclusions comprise 314 unsupported, 68 pin-route, 13 pulse-mode and two unknown trials. |
| Independent samples | All eight [generated samples and CLI imports](../../tests/test_campaign_equipment.py) passed. `examples.log` and `samples/` cover admission, a scope probe, a silent range refusal, clock difference, peer-only input, sleep access, direct external host and planned abort. Five requests had zero target commands. |
| Negative controls | `verified.xml` covers 11 equipment tests and 11 [transport tests](../../tests/test_campaign_transport.py). Checks include missing and stale channels, wrong units, calibration, fixture and origin, ambiguous timing, 200 ps skew accepted and 201 ps refused, duplicate and corrupt samples, changed originals, oversized exports, unavailable instruments, simulated mode for a declared fixture, unauthorized drives, missing stop, late abort and failed restoration. File console lines and fake serial byte captures both bind to the result. |
| Dependencies and privacy | `replay.log` covers full synthetic peer, probe and abort runs. Missing exports and failed restoration each stopped the affected trial and its dependents. No new exclusions appeared. Public output omitted source and operator identifiers, raw marker timestamps and traces. |
| Retained evidence | `retained.log` verified [90](prompt_90.md)'s 243 recipe seals, 24 report hashes, pinned ESP-IDF 6.1.1 toolchain and six compile receipts against their original CMake inputs. The root change registers the host test. The transport replay matched through failure at request three. Its corrected proof removed 265 stopped requests from the exclusion lists and retained the nine frozen exclusions for that profile. |
| Host | `inputs.log`, `host-*.xml`, `host-*.csv` and `hosts.log` cover strict GCC 15.1 C++17 builds. All 72 default Release, 73 all-feature Release and 73 all-feature Debug trapping UBSan tests passed. Each inventory check covered 867 variants. Both Release archives and the 592 B and 640 B budgets passed. |
| Packages | Both fresh packers verified 93 files per export. They matched the prior extracted inputs. Dependency isolation and all eight consumer checks passed for the CMake target and source snapshot with default and all features. See `pack.log` and `packages.log`. |
| Repository | Repository integrity, 23 repository regressions, prompt metadata and whitespace checks passed. See `repository.log`, `repository-regressions.log` and `promptset.log`. Prompt 92 is next. |

The evidence covers synthetic files and peers, fake clocks and streams,
host tests and retained compile-only inputs. Real instrument provenance,
calibration, clock alignment, operator permission, independent stop and
observed restoration remain open. No physical or interoperability
result is claimed. Hosted host, package, Arduino and ESP-IDF jobs remain
deferred and unverified, including Clang and ASan. Merge and release
requirements remain in force.
