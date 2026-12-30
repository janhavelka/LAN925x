# Prompt 88 — Rehearse all cases offline and freeze the HIL bundle

Status: COMPLETE
Revision: 04e36d8078bb4cabbf9f1b3af9b47a7065781375
Output: campaign-bundle
Checks: PASS

## Evidence

Reviewed `347195c` and the clean checkpoint `04e36d8` against
`b32cf3135186332db7dbc6225a68f228dc81c1dc`. The checkpoint adds exact
fixture image binding, independent prerequisite signoff and a per-fixture
claim that survives a lost reply. The original boot-bound request journal
remains the source of issued commands. The [operator handoff](../campaign-rehearsal.md)
gives the commands, setup checklist, timing, recovery and storage limits.

The independent review used `C:/esp/build/p88v` and preserved the
checkpoint evidence under `C:/esp/build/p88`. In a clean source copy,
the runner compared the plan against all 21 case specifications,
dependency lists and applicable inventory entries. The execution review
used the scopes, measurements and exclusions in
[64](prompt_64.md#bench-measurements), [86](prompt_86.md#paths-and-independent-checks)
and [87](prompt_87.md#case-coverage).

| Scope | Callable paths and checked results |
| --- | --- |
| 65–67 | Admission observations, compatibility probe and startup selectors, bounded wire comparisons and explicit setup, part, image and boot checks. |
| 68–70 | Compiled FIFO, User RAM, mailbox and event trials, independent master and supervisor observations, dispatcher transcript replays, refusal, interruption and revalidation controls. |
| 71–74 | Clock and LATCH/SYNC selectors, timers, pins, link, EEPROM and periodic load/recovery. Three additional image declarations exercise both clock routes and acknowledgement modes. Case 74 derives its result from its prerequisites. |
| 75–83 | Optional firmware dispatcher, host direct-SPI and EEPROM-write transcript replays, and instrument replay for PHY, EEPROM, wake, SPI rates, lanes, parallel bus, Beckhoff SPI and EEPROM emulation. |
| 84–85 | Equipment and peer acquisition paths for digital I/O, port routing, media and test pins. Applicable acquisitions use empty host-command lists. |

`rehearsal/trial-inventory.json` identifies each trial's profile, action,
attended path, disposition and evidence digest. The full run executed 4,987
trial comparisons across 243 profiles, with 397 explicit exclusions.
`callable-coverage.json` matched the generated selector slots or instrument
paths to the replay records and verified that deleting a required
observation field caused rejection for each of the 4,987 comparisons.
All 21 case reports have simulated status and zero physical credit.
The single-profile run remained incomplete. Dropping case 85 prevented
a full pass. The audit independently reproduced the latency, jitter,
busy time, duration, throughput and misses for 36 workload rows.

The negative controls covered missing equipment, denied permission,
undeclared and mismatched observed silicon, mixed images, duplicate keys
and trials, missing results, wrong time units, stopped runs, failed
restoration and stale boots. The test re-admitted at an exact verified
boundary. The restart tests held the issued request and fixture claim
after a possible effect, including on an attempted replacement session.
The external dependency replay required a completed comparison on the
same fixture and a distinct reviewer's signoff.

The clean copy exercised the documented attended command with a
compile-only synthetic fixture image and synthetic records. It refused
missing live selection, a missing permit, a changed manifest or source,
and a disputed request. The gate regression also refused substituted
firmware after its hash was recorded in the local authorization. The
clean-copy inspect and issuance pair
took 1.41 s for the exercised firmware trial. All preparation used files,
fakes, models and compile-only builds.

## Independent audit and current freeze

The checkpoint accepted a freeze after all the aggregate reports and
the trial inventory were omitted. It also accepted a manifest with empty
recipe and image tables, and treated a stopped optional trial as an
exclusion. See `before.log`. The repaired runner rebuilds all 24 reports
from the per-profile evidence and negative controls, checks them before
freezing and verifies their digests on attended entry. Profile-only
reports cannot close the campaign. Case 74 records the measured clock,
open conflicts and per-case evidence digests for a single profile.

The [registered rehearsal checks](../../tests/test_campaign_bundle.py)
cover the complete format, omissions, mixed firmware and ELF, changed
worksheets and switches, and restart and authorization failures. Each
permit binds the log through the current admission. A changed reading
within limits invalidates a prior approval. An interrupted or uncertain
session retains its claim. A failed session cannot supply prerequisite
signoff. The runner checks each generated selector or equipment slot
against the trial and exercises its missing-channel rejection.

The following paths are relative to `C:/esp/build/p88v`.

- `clean_audit.log` records the independent plan, inventory, dependency,
  redaction, vector, workload and bounded execution review. The clean
  tracked-file copy ran the public rehearsal and freeze commands.
  `callable-coverage.json` covers 3,691 target selections and 1,296
  equipment comparisons. The 397 exclusions comprise 314 unsupported
  rows, 68 pin routes, 13 pulse modes and two unknown signal-quality
  rows. The single compatibility profile covered 10 cases and remained
  incomplete.
- The rehearsal-only manifest is `rehearsal/campaign-bundle.json`,
  format 3, with no fixture entries. Its seal is
  `6c1b3a7611ba41e842f819cc8f28499749941efc99cef1c9919a12987be20f3b`.
  The plan digest is
  `04fabbfb9a5e52ba40405de6c506820e0e3df6176bca6b1fe21978c124a0ce53`.
  The source revision identifies the audit base. The manifest's 265
  file hashes capture the reviewed worktree including the runner, tests
  and handoff. Their canonical map digest is
  `bbd8bb652148ed5dcd77aac1a195269a3189d191ec2fc820c80bb718d6488f08`.
- `gate_audit.log` records a separate synthetic fixture replay with the
  compiled test image. It refused implicit live mode, missing approvals,
  direct serial issuance, changed manifest, source, reports, worksheet,
  switches and firmware. Inspection and issuance took 1.109 s for the
  exercised selector. Losing the reply stopped the profile and blocked
  dependents. No transport or physical equipment was involved.
- `inputs.log` records the retained build comparison. The 28 SDK
  dependency revisions, configurations, component inputs, 247 application
  and ELF pairs, selectors and link maps matched. The Arduino staging
  sources including `LanePlan.h`, twelve output hashes and the three
  console selections matched. The retained Arduino image catalogue has
  SHA-256 `d6eb61eee9d56da30c7781b1bfdc7e1e035d1bc45c65b159e69b03cf9aa61d11`.
  The SDK Python package list has SHA-256
  `0f1fac5665028fca6ac4610801614ab2cea691c0ec0aaa90f014131025ad2966`.
  Both pinned packers ran again in `new-pkg` and verified 93 files
  each. All eight extracted consumer and isolation checks passed.
- `default.xml`, `all.xml` and `ubsan.xml` record 69 default Release,
  70 all-feature Release and 70 all-feature Debug UBSan passes. The
  first isolated Python test could not create its temporary files in
  the sandbox. The full suites used the console interpreter and a
  dedicated temporary directory. `coverage.log` reconciles all 867
  inventory variants, both Release archives, budget examples, the
  byte-identical fresh exports and the final seal. The review changed
  no firmware or package input.

## Retained checkpoint evidence

The following paths refer to the earlier `C:/esp/build/p88` runs.
The format 3 freeze above supersedes the earlier seal.

- The rehearsal-only manifest is `qualified-final/campaign-bundle.json`.
  Its seal is `17427b7dc7a078c5ce0205ae1e97b65d8dd822ab8c867c910d1ec064f325c088`.
  It records the source snapshot, plan, test vectors and per-profile
  procedure, worksheet, evidence and summary digests. The profile seals
  bind the acceptance limits, workload and capture definitions. Use
  `audit88-final.log` and `artifacts.json` to verify the compilation inputs.
- ESP-IDF 6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63` supplied
  Xtensa GCC 15.2.0, GNU ld 2.45, CMake 4.0.3 and Ninja 1.12.1. The
  SDK and host console interpreters were Python 3.12.10. The artifact
  catalogue records SDK configuration, 28 submodule revisions and the
  retained and fresh component file digests. `sdk-python-packages.json`
  records the installed SDK Python dependencies. The local wrapper could not
  activate because its clangd executable was unavailable. The builds used
  the installed SDK interpreter and pinned tool binaries directly.
- The pinned SDK rebuilt nine compatibility images, default, driver-absent
  and diagnostic controls, and a synthetic fixture-bound image. The
  default and driver-absent links lacked campaign and SPI initialization
  paths. The declared diagnostic linked the normal console. The optional
  234 images from `C:/esp/build/p87v` matched their ELF and binary
  hashes, feature settings and all 120 S3 declarations and embedded
  seals. The 114 equipment profiles use driver-absent images. The one
  difference in the extracted component inputs is the host CTest
  registration below the ESP-IDF component return.
- Strict GCC 15.1 C++17 passed 69 default and 70 all-feature Release
  checks, and 70 all-feature Debug checks with trapping UBSan, `-Og` and
  library assertions. The `host-*-final.xml` reports include the three
  campaign suites and standalone consumer checks. The file-only rehearsal
  passed again after the Arduino staging helper repair in `rehearsal-recheck.xml`.
- PlatformIO Core 6.1.19 and the pinned ESP-IDF Component Manager each
  verified both 93-file exports. The extracted-target and direct-source
  consumer checks passed with features off and on. They verified header
  independence, consumer dependency isolation, disabled linking and
  archive symbols. The pinned PlatformIO native consumer ran. See
  `pinned-{default,all}.log` and `pinned-native-final.log`.
- The offline, declared compatibility and declared direct-SPI Arduino
  builds passed with ESP32 platform 55.03.311 and Arduino core 3.3.11.
  The staging helper now includes the shared port's lane-planning header.
  `arduino-final.log` records the console-selection checks and
  `arduino-images.json` fingerprints the three compile-only outputs.
- `host-audit-final.log` records 867 inventory variants across all three
  host configurations, the two Release archive checks and budget examples.
- Repository integrity, repository regressions, inventory checks, prompt
  metadata and whitespace checks passed. Prompt 89 is next and requires
  an attended operator. Hosted host, package, Arduino and ESP-IDF jobs
  remain deferred and unverified, including their Clang and ASan coverage.
  Merge and release checks remain in force.

## Remaining physical evidence

Campaign 89 needs a named operator and authorized, isolated fixtures with
independently reviewed declarations and matching firmware. All 21 case
measurements, peer observations and restoration records remain open.
Preserve profile exclusions, including unsupported HBI combinations,
mutually exclusive clock routes and the signal-quality measurement that
requires the vendor register address. New board inputs return to offline
preparation and freeze before presentation to the operator.
