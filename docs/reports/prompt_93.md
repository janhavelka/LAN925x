# Prompt 93 — Rehearse the complete operator workflow and freeze the tested bundle

Status: COMPLETE
Revision: f654e75bd5ba7a14a9e0e96541a3b34de6b3e05c
Output: integrated-bundle
Checks: PASS

## Evidence

The offline rehearsal covered all 21 cases with zero physical credit.
Neither bundle grants physical authority. No device discovery, port access,
provisioning, flashing or physical measurements took place.

The independent review covered the two commits since
`f3ebb26174fcf3876693f6505f29e59f7a210e62`, including the first implementation
at `58da4288c2c4fd0a23e05a9fb301fc1572110242`. The revision above is the
interrupted review checkpoint. The tested changes on top of it tighten
`binding` in [campaign_bundle.py](../../tools/campaign_bundle.py), update
the [bundle tests](../../tests/test_campaign_bundle.py) and complete the
[operator handoff](../campaign-rehearsal.md). This report, the index and
the ledger record the review outside the frozen source map.

### Independent findings

- `C:/esp/build/p93v/before.log` records that the first implementation
  accepted a missing provenance inventory, a synthetic catalogue without
  the synthetic switch and a changed SDK receipt with a locally refreshed
  binding. The checkpoint requires three
  provenance files and matching catalogue scope. It pins the digest returned
  by `verified_fixture_inputs` and verifies it again on admission. The
  offline CLI rebuilds the inputs against the separately retained seal.
- The checkpoint's manual file path still accepted a legacy worksheet in
  a hand-built test manifest with a placeholder receipt. The normal freeze
  already refused it. `legacy-before.log` and `legacy-after.log` reproduce
  the difference without issuing a request. Manual issuance, prerequisite
  review and guided use now all require the declaration and verified build.
  Offline replay remains available. The manual tests use declared fixtures,
  separate permission observations and stub SDK outputs. The independent
  rehearsal used actual compile-only artifacts.
- The earlier evidence under `C:/esp/build/p93` and `p93v` remains historical.
  At the checkpoint four covered files differed from the interrupted
  review's seals even in a clean copy. The package changelog had changed
  too. The review repeated both freezes, both package configurations and
  the affected checks.
  No new chip operation, external code, restricted input or shipped
  dependency was introduced.

The original run under `C:/esp/build/p93` used source map
`df20867c70773e49e2e465880c7bc6aa387572095c5002603b5c4890971c7994`.
Its rehearsal seal
`dbc39815c38d9660852e51172fbc6752409ce48db65c5e2b75502594a646e7b5`
and two-fixture seal
`27088e3eda58cd223176de6d295e2e6115f214b4b2e0911d4dfa9d713ddea6aa`
are superseded. Keep them with their original source copy.

### Reviewed freezes

Audit paths refer to the private workspace `C:/esp/build/p93r`.
`clean` is a tracked-file export of the revision plus the reviewed edits,
with the checkout line endings from `.gitattributes`. Twelve files in the
original working directory had different line endings. Verification uses
the clean copy at the original build path. The source map covers 286 files,
including case instructions, test vectors, acceptance limits, the workflow
and reports 88–92. Its canonical SHA-256 is
`27eb70cecd434283ee18568eca2110c5ad48fc66dc81142e1975f34d518200dd`.

| Format 3 manifest | Verified seal | Scope |
| --- | --- | --- |
| `off/campaign-bundle.json` | `07916ea65088d5289337b59e6924dbd6e5e2c21a8004f2bb9950995670688139` | Empty fixture catalogue |
| `syn/campaign-bundle.json` | `e99705677ae26822f00b0cf52fb8060ff8710ee6c1ec40911475094c3b978a69` | Three synthetic bindings, both attended interfaces refused |

`freeze-off.log` and `freeze-syn.log` record separate CLI freezes and
verification. Each binds 243 recipes, 24 report hashes and 246 binary
and ELF pairs. The plan digest is
`27d2254fe608611aa2c3f16af1c4f22870b461c81ff8df5ad7d10b6d24745c21`.
Only the case filenames changed in the plan since [88](prompt_88.md).
The recipe and report maps still match its independently verified bundle.
The trial inventory SHA-256 is
`347b0d9525f8cbc544ee69504aba173e4173e64e6fff05a4b77bff6eaed9f281`.

### Coverage and independent review

`compare.log` checks the producer reports at the reviewed revisions below.
`coverage.py`, `coverage.json` and `timing.log` reconcile the case register,
feature map, inventory, dependencies, selector slots, commands, evidence
and restoration. The 5,384 rows are unchanged across 243 profiles.
There are 3,691 target selections, 1,296 equipment comparisons and 397
exclusions (314 unsupported, 68 pin routes, 13 pulse modes and two unknown
signal-quality rows). Case 74 derives its clock and prerequisite digests
within each of nine compatibility profiles. Removing case 85 alone left
20 simulated cases and an incomplete aggregate. A single compatibility
profile covered ten cases.

The independent calculation checked 27 wire captures at 20 and 40 MHz,
nine counter gates, 1,615 optional clock observations and 2,537 optional
durations. Model probe latency was 22.5875 to 23.775 µs with a minimum
adjusted margin of 3,800 ps. The 36 workload records contained 144 samples
at each of 64 and 256 bytes. Maximum latency, start jitter and bus occupancy
were 205, 1,005 and 167 µs respectively. Recomputed means, durations and
rates agreed (33,884.84 and 134,648.26 bytes/s) with zero deadline misses.
The model assigned 7,000 ms per comparison, 34,909 seconds in total.
These figures cannot predict physical runtime.

| Reviewed stage | Evidence checked |
| --- | --- |
| [88](prompt_88.md) `34857196b2a86903e01f27a56063ad0ab617ebcd` | Replayed the complete plan, compared all 21 case files and checked each excluded slot for absence of a command. |
| [89](prompt_89.md) `3e6bd01a52a6c6b644c568a7a99a626e4c3c493f` | `prepare.log` records three blank declarations refused, then filled and prepared without permission. Verified the compatibility build and two separate equipment sessions against their SDK receipts. |
| [90](prompt_90.md) `13ff35d0707a969df8160c0732d72de02dd3d484` | Compiled parser and fake streams covered bad greetings, stale or conflicting permits, partial writes, lost replies and cancellation. The retained replay preserved failure 3 and nine exclusions. All 265 later stopped requests stayed stopped. |
| [91](prompt_91.md) `5f56638caffe5948c529cc780b9cc375f7527bcc` | `retained.log` rechecked six prior compile receipts and eight archived equipment exports. Fresh guided acquisition kept measurement, restoration and review separate. |
| [92](prompt_92.md) `f3ebb26174fcf3876693f6505f29e59f7a210e62` | `interruptions.log` and `restart.log` cover silence, denial, keyboard cancellation, late validation, exits at both writes and a changed transcript. A new Python process retained the claim, first failure and outstanding request 2 in all seven cases. Attempts to continue left the evidence unchanged. |

### Integrated controls and timing

`integrated.log` and `decisions.log` cover five approved requests through
the operator CLI. Both unmodified attended interfaces refused the synthetic
seal. Only the test process substituted the synthetic gate, clock, terminal
and byte stream. It asserted that the real endpoint constructor never ran.
An unbound fixture, absent or conflicting authorization, changed firmware
and incomplete closure were refused. `isolation.log` covers model power
loss after issue, missing restoration, live-argument refusals and case
omission. Simulation and preparation earned zero physical credit.

- The compatibility session paused and resumed after review, then sent
  one selector and one approved confirmation. The scripted 3.350-second
  delay took 3.360 seconds with polling. Selector through confirmation
  took 3.470 seconds. Response and close took another 15 seconds, for
  18.480 simulated seconds including open. Both requests were measured,
  restored and independently reviewed. The partial profile stayed open.
- The peer session completed two reviewed file requests. The observation
  session closed after one reviewed request with seven explicit exclusions.
  Both sent zero console bytes. The redacted profile and campaign reports
  agreed with the underlying admission and restoration. The aggregate
  remained incomplete with no physical credit.

The 24 refusals in `negative.log` cover source, instructions, vectors,
coverage, the synthetic marker, case output, replay bytes, worksheet order,
limits, selectors, flags, all three provenance inputs, fixture binary, ELF,
declaration and EEPROM image, rehashed receipt and control binary, missing
provenance or scope, omitted synthetic switch and changed revision.
Restoring the original inputs restored verification against the original seal.

### Local verification

- `artifacts.log` checks ESP-IDF 6.1.1 at
  `051e4c4eb20346e043cdd47bc388fde75ff8af63`, SDK tool fingerprints,
  dependencies, receipts and package contents. The combined component
  inventory SHA-256 is
  `10079b65cd20e1460acf2a5ea41b87298a311d23f8d5ed2e3bb46eece3910d0e`.
  The build used the pinned console Python and process-local tool paths.
  The compatibility fixture, default, driver-absent and diagnostic controls
  were freshly compiled. Both equipment sessions bind the driver-absent pair.
- `matrix-audit.log` rechecks the retained 243-profile matrix, three earlier
  controls and fixture smoke build, including image pairs, link maps,
  generated headers, options, 28 SDK submodule pins and 12 Arduino hashes.
  Relative to the earlier package, only the changelog and root CMake input
  changed. The CMake changes register host tests after the SDK component
  return. The effective embedded sources matched after line-ending checks.
  The matrix and new control binary/ELF pairs occupy about 1.14 GB,
  excluding build trees. A rehearsal uses about 77 MB and the compatibility
  workspace about 111 MB.
- `pack-default.log` and `pack-all.log` record 93 files per PlatformIO
  and ESP-IDF extraction and eight passing isolated consumers across
  target and source-list builds. The disabled client and archive audits passed.
- `focus-final.log` records all ten focused bundle tests. Strict GCC C++17
  passed 73 default Release tests, 74 all-feature Release tests and
  74 all-feature Debug trapping UBSan tests. See `host-*/results.xml`,
  `host-*/coverage.csv`, `host-*.log` and `budget-*.log`. The two Release
  archive audits passed. The budget example reported 592 and 640 bytes.
- `repository.log`, `repository-regressions.log`, `promptset.log` and
  `whitespace.log` record repository validation, all 23 repository
  regressions, prompt metadata, queue inspection and diff checks.
  `crosscheck.log` independently checks the final source and manifest
  hashes and the private inputs against both seals.

### Open inputs

Physical entry remains closed. Each actual fixture needs a separately
reviewed declaration, build and new verified private freeze, explicit
authority, calibrated equipment, endpoint timing, isolation and an
independent stop and restoration procedure. No physical case was started.
Hosted CI is deferred and unverified, including hosted GCC, Clang,
ASan, packages, Arduino and ESP-IDF jobs. Merge and release checks
remain in force.
