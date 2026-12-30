# Prompt 15 — Expose link and application register handshakes

Status: COMPLETE
Revision: 8a6a693ec0bc0eedc84b69190463351908d71054
Output: al-dl
Checks: PASS

## Evidence

### Phase b implementation

Phase b started on clean main at `6565010dbed71251555e4c0c06f1c4fd0567fe76`,
matching origin/main. Eligibility selected 15 with 14 complete. Rechecked the
[checked-writes producer](prompt_13.md), its DATA staging and
single-launch behavior, [startup](prompt_11.md), field ownership and
[recovery](prompt_14.md) against the current source, tests and manifests.
Results below cover the working changes on that base.

- [Controller.h](../../include/LAN925x/Controller.h) and
  [AlDl.cpp](../../src/AlDl.cpp) add stepped and blocking operations.
  The controller retains the validated Device Emulation setting.
  [CoreAccess](../../src/CoreAccess.cpp) keeps the same session through
  the final field, with one absolute deadline and reserves for later
  frames. No general write grant or read-modify-write. See the
  [limits and recovery](../architecture.md#link-and-al-registers).
  The source list and both export manifests include the new source.
- [FieldAccess](../../src/FieldAccess.cpp) adds the
  [passive masks](../reference/register-catalog.md#passive-reads).
  The link snapshot checks the descriptor against verified straps,
  distinguishes alias from address and reports configured ports only
  in the three decoded masks. The raw masked DL registers retain their
  defined fields. No snapshot consumes AL Control.
- [OperationResult](../../include/LAN925x/OperationResult.h) appends
  operation identifiers. Rebuild consumers for the controller change.
  Keep separate progress for the AL Control read and alias, code and
  status writes. The caller chooses status and code. Neither successful
  consumption nor an error triggers a transition or another attempt.

### Source and direction review

Verified all 32 cached PDFs offline. Reviewed the three
[Microchip editions](../reference/README.md) for four-wire SPI
`0x80` with external configuration EEPROM and synthetic revisions.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Pin mux, PDI and chip mode | 12–16, 242, 296 | 13–14, 311, 368 | 13–15, 332, 390–391 |
| CSR read and write figures | 12-10 and 12-11, 209–210 | 11-12 and 11-13, 277–278 | 11-12 and 11-13, 298–299 |
| DATA and CMD including alignment note 4 | 217–218 | 287–288 | 308–309 |
| Descriptor, address and alias | 229, 231 | 299, 301 | 320, 322 |
| DL Control, offset and status | 236–239 | 305–308 | 326–329 |
| AL notes 8–9, code and RUN override | 239–241 | 308–310 | 329–331 |
| Device Emulation and event bit 0 | 243, 253 | 312, 324 | 333, 346 |

Port Descriptor, station address, DL Control and DL Status are
PDI read-only. DL Control bit 24 enables the alias. Bit 19 is defined
only on LAN9252. The PDI can replace the alias on all three parts.
AL Control has an R/WC hazard label. Note 8 assigns acknowledgement
to either byte read. Expose one word read and no PDI write. The
[event notes](../reference/events-and-clocks.md#who-acknowledges-each-al-event)
explain the bit 8 reference versus byte `0x0141[0]`.

AL Status is PDI-writable only with Device Emulation off. Status Code
is separately R/W. The operation refuses the whole pair when emulation
is on. It checks startup before CS and the live configuration before
staging either word. Exclude reloads. The manuals give no order.
Code first follows stack practice and leaves a visible partial update
if the second write fails. A valid status change disables RUN override.

### Model, review and checks

Extended the [chip model](../../tests/support/ChipModel.h) before
implementing the operation. Updated the [inventory](../reference/chip-inventory.json)
and registered [al_dl](../../tests/test_al_dl.cpp). Extended
[field_access](../../tests/test_field_access.cpp) and
[csr_write](../../tests/test_csr_write.cpp) for passive and denied access.

- The race fixture rejects a second network request until the first
  read executes. A single `02 03 04 20 01 02 C0` launches the read.
  Request B arrives before DATA. Both with and without a lost DATA
  reply, B remains pending alongside the SM2 event. Only an explicit
  second consume clears B. With the same valid EEPROM status and
  Device Emulation on, the model mirrors requests without an event.
- Exercised exact wire bytes, CS, RX, counts, effects and bounds for
  both APIs at 20, 40 and 80 MHz on every supported chip mode.
  Injected seven faults per exchange across the four operations
  (840 cases). Another 96 cases varied clocked launch prefixes from
  zero to seven bytes with identical unknown progress. Only complete
  frames took effect. Checked reentry, abandonment, a second controller,
  stopped time, loss of generation, silent refusals and startup recovery.
  Fixed the initial recovery test to use a fresh deadline after a late
  return.
- Two fresh parallel read-only reviews covered sources and independent
  vectors. The rights review found no blocker. Confirmed the vector
  finding on all three models. Abandonment after exchange 8 of a
  single-poll pair left the code complete with no open flag. Now
  `writePossiblyCommitted` stays set through the gap until status
  completes. Added regressions for abandonment, expiry and reset there.
  Resolve `csrCommandOutstanding` before reuse and restore the whole
  bus on `busNotReleased`. Resolve possible consumption with the peer.
  Native and cleanup errors remain separate. No retained transfer,
  FIFO or buffer obligations arise.
- GCC 15.1 strict C++17 Debug with workflow warnings, trapping UBSan,
  libstdc++ assertions, no RTTI or exceptions passed isolated headers
  and all 17 suites with features OFF and ON. Inventory checks passed
  309 rows, 132 selectors and 11 rejected mutations.
- Verified all 41 files per corrected extraction including the serialized
  component manifest as YAML. PlatformIO 6.2.0 and 6.1.19 used separate
  cached SCons and passed both native clients. The upgrade check was
  unavailable. Both CMake consumer modes passed. On each extraction
  an optimized NDEBUG UBSan run passed the AL/DL suite, 5,632 port mask
  combinations and 24 success or exhaustion cases at 65,535 polls.
  Maximum successes used 327,690 exchanges for a snapshot, 196,614
  for a pair and 65,538 for a consume or alias write. The work space
  measured 704 bytes on Windows x86-64.
- ESP-IDF 6.1.1 at `051e4c4e` with Xtensa GCC 15.2 built the ESP32-S3
  consumer, offline and declared compile-only configurations. Verified
  all eleven component source paths and objects per build. Activation
  lacked esp-clangd. Used the pinned environment helper and process-local
  paths and version. Stopped the stalled earlier compiler cache build
  and built the corrected extraction without that cache.

After LF normalization, repacked all three packages and compared the
41 files per extraction with the tested packages. Only line endings
in the changelog and AlDl.cpp differed. Reran both UBSan modes.
All 1,793 documentation links passed the offline check. Whitespace
passed and eligibility still selected 15 with 14 complete.

### Phase c review and corrections

The wrapper reported clean main equal to origin/main at `b892d4c`.
Its native receipt on the phase b base covered the working changes.
Both inventory checks, whitespace, Release configure and build, all
17 suites, eligibility, repository integrity and 13 repository tests
passed. The receipt recorded `clean_source: false`.

Two fresh parallel read-only reviews covered the complete phase b diff.
The source review confirmed the PDI directions, pin mux, masks and
notes 8–9 above. The independent vectors confirmed the single consume,
the second request surviving DATA loss, the emulation gates and the
gap between writes. At one poll, exchanges 7 and 11 launch Code and
Status. After exchange 8 only Code has completed. Neither review found
a blocker. Rechecked the 32 cached PDFs offline and compared the
three device manuals with the implementation and tests.

The lead reproduced two descriptor inconsistencies on all three parts
and verified these corrections on top of `b892d4c`.

- A standalone read of `3F` on a two-port binding returned the sample
  and still allowed an alias write. [StartupRecipe.cpp](../../src/StartupRecipe.cpp)
  now compares the descriptor with the verified Product ID straps for
  both [single reads](../reference/register-catalog.md#passive-reads)
  and [snapshots](../architecture.md#link-and-al-registers). A single
  read retains the diagnostic value and closes access on mismatch.
  The snapshot discards the partial result. The startup transcript
  and wire counts are unchanged. Extended `field_access` to check
  both APIs and refusal of the following write without callbacks.
- The model latched mode 2 at reset but kept descriptor `1F`.
  [ChipModel.h](../../tests/support/ChipModel.h) now derives the
  descriptor from the latched bits. [chip_model](../../tests/test_chip_model.cpp)
  checks external and chip reset sampling and retention across digital
  and core resets. Reviewed reset domains on pp. 38–42, 46–50 and
  46–50, and Product ID notes 40, 44 and 44 on pp. 292, 363 and 385.
- Added the vector reviewer's publication case to `al_dl`. A generation
  change after timely DATA at observation 11 leaves the consume
  completed, returns no word and closes access with no outstanding
  command. Request B and the SM2 event survive. Only a separate
  consume after startup releases B.

### Phase c verification

- Strict GCC C++17 Debug with trapping UBSan, libstdc++ assertions,
  workflow warnings, no exceptions or RTTI passed isolated headers
  and all 17 suites with features OFF and ON. Both reproductions
  passed after correction in each build. Inventory checks passed
  309 rows, 132 selectors and all 11 mutation refusals. All 1,798
  links and Git whitespace passed. Eligibility still selects 15.
- Repacked 41 files each with PlatformIO 6.2.0, 6.1.19 and ESP-IDF
  6.1.1. Both native PlatformIO clients and both CMake consumer
  modes passed. Used separate cached SCons copies. The offline
  PlatformIO upgrade check was unavailable.
- On each extraction an optimized NDEBUG UBSan harness passed
  `al_dl`, 24 maximum-poll cases, 5,632 link mask combinations,
  and 5,632 descriptor cases covering all byte values, 11 valid
  part/mode combinations and both read paths. Another 9,360 cases
  per extraction injected generation loss, deadline equality or
  rollback at every observation of the one-poll operations through
  both APIs at 20, 30, 30.000001, 40 and 80 MHz. The first rollback
  stimulus subtracted 1 µs during a 3 µs advance. Held simulated time
  steady between samples to produce a real regression and reran.
- ESP-IDF 6.1.1 at `051e4c4e` and Xtensa GCC 15.2 built the ESP32-S3
  consumer, offline and declared configurations. Checked all eleven
  extracted source paths, objects and application outputs for each.
  Activation still lacked esp-clangd. Used the pinned environment
  helper with process-local tools and compiler caching off. Git
  version discovery reported SDK ownership warnings. Verified the
  SDK HEAD directly and the version in all three build descriptions.

### Phase d acceptance

The wrapper passed both inventory checks and the native checks on
the phase c changes. It verified main equal to origin/main at
`8a6a693`. The clean acceptance receipt for that revision passed
whitespace, strict C++17 Release configure and build, all 17 CTest
suites, eligibility, repository integrity and all 13 repository tests.
The offline LAN9253 example used 592 B for 96 B of input and 640 B
for 112 B, with four SyncManagers in each case.

Two fresh parallel read-only reviews found no blocker. Rechecked
the descriptor and reset changes, PDI rights, Device Emulation,
request acknowledgement and independent write progress against the
manuals and tests. All 41 files in each phase c extraction matched
the accepted checkout, comparing the serialized component manifest
as YAML. Verified all eleven component objects in each ESP32-S3 build.

A temporary optimized NDEBUG UBSan test ran on each extraction with
all three chip models, both APIs, one and three polls and the five
clock rates above. Each extraction passed both sets of cases.

- In 360 races, request B arrived at the first observation after A
  was acknowledged. B and the watchdog and SM2 events survived
  normal completion, lost or inconsistent CMD replies, failed CS
  release and lost or late DATA. After any required recovery, only
  the caller's second consume returned B. No status write followed.
- In 360 paired writes, a conflicting address, width or direction
  on the final Code or Status poll left the command outstanding and
  the write possible. A confirmed Code stayed complete on a Status
  fault. No command was replayed.

Closure changes only the ledger, index and this report. Eligibility
selected [prompt 16](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/16_mappings.md) with 15 complete.
Hosted GCC, Clang, sanitizer, package and target jobs remain
deferred. No local Clang or ASan run, hardware, physical timing, master
interoperability or conformance evidence. Peer measurements remain with
[prompt 69](../prompts/94_case-69-manager-capture.md).
