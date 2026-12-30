# Prompt 91 — Collect independent equipment and peer observations

Status: COMPLETE
Revision: 13ff35d0707a969df8160c0732d72de02dd3d484
Output: equipment-observations
Checks: PASS

## Evidence

The [equipment commands](../../tools/lan925x_hil.py) map each frozen
request to its source roles, worksheet fields, units, timing limits
and restore channels. Case 74 retains its derived comparison. The
[export format](../campaign-baseline.md#import-independent-equipment-exports)
covers scope and logic analyzer traces, power and supervisor records,
EtherCAT peer observations, external host captures and worksheet exports
for auxiliary instruments. It accepts files from the private workspace.

The [importer](../../tools/campaign_equipment.py) correlates common
time markers within the declared uncertainty and checks calibration
validity, source identity, fixture and trial association. It preserves
exact export bytes and hashes optional native records. It verifies
separate authority for active permissions and checks the supervisor's
setup, capture, abort and restoration windows. Replay uses the existing
measurement and transcript comparators. An equipment-marked request
binds acquisition to issuance and its permit. An unavailable observation
stops comparison and leaves dependent requests stopped.

## Local verification

Evidence paths are relative to `C:/esp/build/p91`.

| Scope | Results and evidence |
| --- | --- |
| Executable imports | `final-samples/` contains the generated admission, peer-only, external-host and planned-abort samples. All four public import commands passed. `sample-audit.log` records the independent readings, isolated restoration and empty console command lists. `recorded-format-final.log` exercised recorded-format parsing, the existing permit gate and redacted replay using synthetic records. |
| Negative controls | CTest `campaign_equipment` rejected missing and stale channels, wrong units, calibration, fixture and origin, excessive skew, duplicate and corrupted observations, a substituted native record, simulated mode for a declared fixture, unauthorized stimulus, approval at the trigger, inconsistent abort timing and failed restoration. The tests include an inclusive timing boundary and a silent bus control. `downgrade-final.log` confirms that deleting the export, result reference and acquisition marker still fails the original permit. The serial fake verified that a valid console transcript cannot complete a request that also requires equipment exports. |
| Retained evidence | `retained-final.log` matched all 243 rehearsal recipes, 24 report hashes, 4,987 simulated comparisons and 397 exclusions. It rechecked the pinned SDK, six target receipts and byte-bound transport replay from [90](prompt_90.md). The root CMake change registers the new host test. Effective firmware inputs matched the retained receipts. |
| Host and packages | Strict GCC 15.1 C++17 passed 72 default Release, 73 all-feature Release and 73 Debug trapping UBSan checks. The final affected suites passed in all configurations. A rehearsal rerun that overlapped editing refused the changed fingerprint and was rerun on the settled tree. See `host-*.xml`, `final-*.xml` and `host-audit.log` for the inventory, archive and budget checks. The two packers verified 93 files per export and all eight extracted consumer checks passed. See `package-default.log` and `package-all.log`. |
| Repository | Repository integrity, repository regressions, prompt metadata and whitespace checks passed. Prompt 92 is next. |

Real instrument exports, calibration and clock alignment, operator
authority, and independent stop and restoration evidence remain open
for attended work. The results here come from files, synthetic peers,
host checks and retained compile-only evidence. Hosted host, package,
Arduino and ESP-IDF jobs remain deferred and unverified, including
Clang and ASan. Required merge and release checks remain in force.
