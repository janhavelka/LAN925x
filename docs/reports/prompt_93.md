# Prompt 93 — Rehearse the complete operator workflow and freeze the tested bundle

Status: COMPLETE
Revision: 4ccffa789f2d410f20c6b60236fc6937869b1aa6
Output: integrated-bundle
Checks: PASS

## Evidence

The offline rehearsal covered all 21 cases with zero physical credit.
Neither bundle grants physical authority. No device discovery, port access,
provisioning, flashing or physical measurements took place.

This run replaces the freeze of `f654e75bd5ba7a14a9e0e96541a3b34de6b3e05c`.
A later audit of the driver and the campaign tools found defects that the
first rehearsal had missed. Their repairs changed driver sources, case
instructions and the operator tools, so every image, package, session and
seal was made again from the revision above. This report, the index and the
ledger stay outside the frozen source map.

### Corrections since the first freeze

- `40b0754cd6dd4dd319948f43d8be5fc39edaa02b` repairs the campaign defects
  and seven driver findings. The [changelog](../../CHANGELOG.md) lists them.
- A fresh reader followed the [handoff](../campaign-rehearsal.md) and stopped
  at the approval prompt. The runner timed its waits with `time.monotonic`.
  With the pinned Python 3.12.10 on Windows that clock moves in steps of
  15.6 ms, and 99 of 300 short waits ended the session. Every earlier
  rehearsal had used a fake clock. The tools now use `time.perf_counter`,
  a registered test runs with the real clock.
- The evidence replay after an approval took part of the eight seconds
  without a reservation. The runner now measures it first and refuses
  before it opens the port if too little time would remain.
- Two independent reviews of the repair and a separate check of each
  finding led to the remaining corrections in the revision above: a permit
  found after its limit, an export that changes while it is read, a partly
  received answer, a stop during the last step and `equipment-import` inside
  a guided session are refused.

The seals of the first freeze
`07916ea65088d5289337b59e6924dbd6e5e2c21a8004f2bb9950995670688139` and
`e99705677ae26822f00b0cf52fb8060ff8710ee6c1ec40911475094c3b978a69` and the
older evidence under `C:/esp/build/p93` and `p93r` are superseded. Keep them
with their original source copies.

### Reviewed freezes

Audit paths refer to the private workspace `C:/esp/build/p93b`.
`clean` is a tracked-file export of the revision with the checkout line
endings from `.gitattributes`. Verification uses this copy at the original
build path. The source map covers 296 files, including case instructions,
test vectors, acceptance limits, the workflow and reports 88–92. Its
canonical SHA-256 is
`b4e542d50eef6b58e465e762978fd54ef9f3291206e1d8d566348b2226f423dd`.

| Format 3 manifest | Verified seal | Scope |
| --- | --- | --- |
| `off/campaign-bundle.json` | `ad8ba7f64a50014ee1c819eeb07c8524383105f7ac6e8a65ccdb2d69b5d1f789` | Empty fixture catalogue |
| `syn/campaign-bundle.json` | `6d47f13eb1a488580f20b63693a94851f813d2341d4c49096bb940664da3bde3` | Three synthetic bindings, both attended interfaces refused |

`freeze-off.log` and `freeze-syn.log` record separate CLI freezes and
verification. Each binds 243 recipes, 24 report hashes and 246 binary
and ELF pairs. The plan digest
`27d2254fe608611aa2c3f16af1c4f22870b461c81ff8df5ad7d10b6d24745c21` is the
one of the first freeze. All 246 images differ from it. Of the recipes 21
differ, through expected values of cases 65 and 71 and instructions of cases
71, 72, 76 and 85. The trial inventory SHA-256 is
`d7b993ae4fda8a625bbe5065482eab8ad9c7156d3e20cad08b24446e0169c05e`.

### Coverage and independent review

`compare.log` checks the producer reports at the reviewed revisions below,
all five are unchanged. `coverage.py`, `coverage.log` and `timing.log`
reconcile the case register, feature map, inventory, dependencies, selector
slots, commands, evidence and restoration. There are 5,384 rows across 243
profiles: 3,691 target selections, 1,296 equipment comparisons and 397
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

In the table, `retained.log` of stage 91 and the retained replay of stage 90
belong to the review of the first freeze under `C:/esp/build/p93r`. They were
not repeated, because both reports and their inputs are unchanged. The other
logs come from this run.

| Reviewed stage | Evidence checked |
| --- | --- |
| [88](prompt_88.md) `34857196b2a86903e01f27a56063ad0ab617ebcd` | Replayed the complete plan, compared all 21 case files and checked each excluded slot for absence of a command. |
| [89](prompt_89.md) `3e6bd01a52a6c6b644c568a7a99a626e4c3c493f` | `prepare.log` records three blank declarations refused, then filled and prepared without permission. The compatibility build and two separate equipment sessions match their SDK receipts. |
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
  took 3.470 seconds. Response and close took another 15.010 seconds, for
  18.490 simulated seconds including open. Both requests were measured,
  restored and independently reviewed. The partial profile stayed open.
- The peer session completed two reviewed file requests. The observation
  session closed after one reviewed request with seven explicit exclusions.
  Both sent zero console bytes. The redacted profile and campaign reports
  agreed with the underlying admission and restoration. The aggregate
  remained incomplete with no physical credit.

`operator-timing.log` holds the scripted approvals on a fake clock, which
advances 5 ms per replay, 10 ms per input check and 0.149 seconds until the
greeting is complete:

| Run | Decision after | Selector to confirmation | Run start to confirmation |
| --- | --- | --- | --- |
| Prompt answer | 1.209 s | 1.392 s | 1.430 s |
| Deliberate answer | 3.354 s | 3.537 s | 3.575 s |
| Slow answer | 6.006 s | 6.189 s | 6.227 s |
| Near expiry | 7.202 s | 7.385 s | 7.423 s |
| Late answer | 7.353 s | expired, no confirmation | |

`realclock.log` repeats the prompt with the real clock, real waits and a
separate worker process in place of the serial library. The prompt showed
7.46 seconds. An approval 0.15 seconds before that limit was confirmed
7.356 seconds after the selector. A late answer sent no confirmation. The
[handoff](../campaign-rehearsal.md) gives the shorter times at the end of a
complete session.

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
  `5ccc47b35ef796a23da2667e863cafc5d2a7e2372f50d35d5a2702500b7940e0`.
  The build used the pinned console Python and process-local tool paths.
  The compatibility fixture, default, driver-absent and diagnostic controls
  were freshly compiled. Both equipment sessions bind the driver-absent pair.
- `images.log` checks all 246 image pairs and link maps of the matrix. The
  243 profiles and three controls were built from
  `40b0754cd6dd4dd319948f43d8be5fc39edaa02b`. No file under `src`, `include`,
  `examples` or `cmake` changed after it. The binary and ELF pairs occupy
  about 2.1 GB, a rehearsal about 80 MB and the compatibility workspace
  about 111 MB. `arduino.log` records three images from the extracted
  package.
- `pack-default.log` and `pack-all.log` record 93 files per PlatformIO
  and ESP-IDF extraction and eight passing isolated consumers across
  target and source-list builds. The disabled client and archive audits passed.
- Strict GCC C++17 passed 73 default Release tests, 74 all-feature Release
  tests and 74 all-feature Debug trapping UBSan tests on the frozen copy. See
  `host-*/results.xml`, `host-*/coverage.csv` and `host-*.log`. The two
  Release archive audits passed. The budget example reported 592 and 640 bytes.
- The seven campaign test files passed with Python 3.12.10 (128 tests, four
  skipped). Repository validation, all repository regressions, prompt
  metadata and diff checks passed. `crosscheck.log` independently checks the
  final source and manifest hashes and the private inputs against both seals.

### Open inputs

Physical entry remains closed. Each actual fixture needs a separately
reviewed declaration, build and new verified private freeze, explicit
authority, calibrated equipment, endpoint timing, isolation and an
independent stop and restoration procedure. No physical case was started.
Hosted CI is deferred and unverified, including hosted GCC, Clang,
ASan, packages, Arduino and ESP-IDF jobs. Merge and release checks
remain in force.
