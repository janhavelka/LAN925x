# Prompt 19 — Read process RAM through the compatibility FIFO

Status: COMPLETE
Revision: 3e42332115794259162db1e4ceac6f504820ae5b
Output: fifo-read
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`87df57d372bafbdbd116b10a33f5107fc775506d`.
Eligibility selected 19 with 18 complete. Checked the [engine](prompt_18.md),
[window](prompt_17.md), [recovery contract](../architecture.md#recovery)
and [planner regressions](../../tests/test_fifo_plan.cpp) against the
current code. The following focused checks cover the working changes.

- [Controller::FifoRead](../../include/LAN925x/Controller.h) starts a
  scratch read, a whole mapped image or a single span. Only final success
  validates the span and supplies a mapped successor. Only a single read
  covering both manager boundaries validates an image. Keep the destination
  exclusive and discard it on failure or abandonment.
- [PramEngine](../../src/PramEngine.cpp) checks fresh credits before
  each burst. It calls `planFifoBurst` in the lower window and the same
  calculation via `planWindowBurst` for explicitly enabled upper access.
  The [SPI executor](../../src/SystemAccess.cpp) holds one CS at fixed
  address zero, transfers whole DWORDs and copies only valid lanes from
  an exact reply. Admission reserves the remaining headers, payload,
  grants and final poll. Smaller grants can increase this minimum.
  The private write path still moves one DWORD per grant.
- A lost launch can acknowledge a notification through prefetch. A lost
  burst can free every requested slot for refill. Preserve the bounds
  on core progress, first and last byte effects and all open conditions.
  A successful explicit abort clears only the engine flag. Reconcile
  the buffer and notification with the stack and restart before reuse.
  Unknown ownership still requires external reset.
- Registered [fifo_read](../../tests/test_fifo_read.cpp) in CMake and
  the [inventory](../reference/chip-inventory.json). Updated the model,
  controller and private headers, timing note, change log, README, SPI,
  architecture, device support and verification guides. Package inputs
  still use the same file lists.

### Sources and independent review

Verified 32 cached PDFs offline. Reviewed the [Microchip editions](../reference/README.md)
for four-wire compatibility SPI `0x80` with a loaded external configuration
EEPROM. Revisions in the model are synthetic.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Pin selection, PDI and loaded EEPROM | 12–16, 242, 294 | 13–14, 311, 365 | 13–15, 332, 387 |
| Tables 5-2, 5-3 and CS timing | 35–36, 119 | 43–44, 178 | 43–44, 199 |
| READ and FASTREAD figures 10-4/5 and 9-6/7, read effects | 106–108 | 151–153, 166 | 172–174, 187 |
| FIFO procedure, final DWORD note and read port | 210–211, 214–215 | 279, 284–285 | 300, 305–306 |
| Address, command and manager interrupt status | 219–220, 274 | 289–290, 345 | 310–311, 367 |

At 80 MHz the 50 ns CS gap and next 24 clocks give 350 ns for a
50 ns FIFO-to-command requirement. The [wire examples](../spi.md#indirect-access-on-0x80)
cover the terminal FF on 53/54 READ and the byte count before their
FASTREAD dummy. The [model](../../tests/support/ChipModel.h) pops on
the first clocked output byte of each DWORD regardless of reported RX.
On 53/54 the non-core discussion in the direct section refers back to
compatibility behavior. Treat early consumption as possible on all parts.
No outside code, data tables or fixtures were imported.

Two fresh parallel read-only reviews covered source rights and independent
vectors. Neither found a blocker. Corrected the timing comment to describe
the interval between commands. Documented that only the latest successful
`next` can continue a live session. An offline projection cannot establish
prior traffic. Added remap at final publication and abandonment after drain.

### Focused checks

- All three parts at 20, 30, 30.000001, 40 and 80 MHz exercised four
  alignments and lengths 1, 2, 3, 4, 63, 64, 65, 112, 255, 256, 257 and
  400. The 720 guarded cases at a 64-byte cap used varying grants and
  zero-credit waits. Independent enumeration agreed on 4,155 bursts,
  14,565 exchanges and 189,540 wire bytes. Checked MOSI, RX, poison lanes,
  caller guards, unchanged RAM and a distinct suffix past byte 255.
  Also exercised 9 and 69 byte caps, the lower 4 KiB and enabled 8 KiB
  on 53/54. A 9-byte cap keeps the original [one-word engine tests](../../tests/test_pram_engine.cpp)
  exercising their existing bounds in both directions.
- For W padded words and N polls per wait the ceiling is
  `3 + W + (W + 1) * N`. At full credit, 112 aligned bytes at 20 MHz
  used eight exchanges, 160 bytes and 64 µs of wire time. With time
  frozen the exclusive bound refused 64 µs before CS and accepted 65 µs.
  A one-word first grant raised the minimum and stopped before the pop.
- Tested 951 cutoffs with the same unknown zero-byte report. Also checked
  refusal, launch loss, failed status, short and late frames, reset, failed
  release, lost final data or completion, stuck BUSY, reentry, a second
  controller, stale mappings and explicit recovery. A reset ten bytes
  into a burst truncates the frame. Corrected the initial test expectation
  to require `LengthMismatch` and the separate generation change.
  Four temporary mutations failed individually for wrapped offsets,
  ignored first-lane skip, understated possible pops and early successors.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  exceptions and RTTI disabled passed isolated headers and all 21 suites.
  Both Debug builds enabled the upper window. See the corrected phase c
  runs below. Inventory checks passed 309 rows and 132 selectors and
  rejected 11 mutations.
- Verified 46 files per extraction including the component manifest as YAML.
  Both PlatformIO 6.2.0 and 6.1.19 native clients and both CMake client
  modes passed. On each of the three extractions with the upper option
  off and on, optimized NDEBUG UBSan runs passed the registered read
  suite, the guide example and 3,780 additional pairs of deadline tests
  per run. Each run checked 67,926 full-credit bursts across frame limits
  from the smallest legal call through 70 bytes.
- ESP-IDF wrapper activation could not locate esp-clangd. Used the
  side-by-side helper, process-local SDK paths and version, SDK Python
  and Xtensa GCC 15.2 with caching off. Verified the pinned 6.1.1 SDK,
  all 15 component source paths and objects, ELFs and binaries for the
  ESP32-S3 consumer, offline and declared compile-only builds.

### Phase c independent review and correction

Phase c began with main equal to origin/main at
`b4ae3075fe90140a9e0a9e9ccdf445b92d24d628`.
Its phase b working-tree receipt passed both inventory checks, whitespace,
Release configure and build, all 21 suites, eligibility, reports and both
repository checks. Reviewed the full change from the phase b base against
the prompt, planner, window, engine and recovery contracts. Eligibility
still selects 19 with 18 complete.

Two fresh parallel read-only reviews covered source rights and independent
vectors. Both identified a regression in the [model](../../tests/support/ChipModel.h).
The new burst decoder called the FIFO directly, bypassing the READY check
for system accesses. DS00001909A p. 49 and DS00003421B and DS00003422B
p. 59 exclude the FIFO from the registers readable with READY low.
Each pop now goes through the model's existing system access check.
Verified all 32 cached PDFs offline and rechecked the source table above,
including the pin mux, loaded EEPROM, terminal SI, final DWORD notes and
first-byte effects. On 53/54 see also pp. 146/167 for dummy defaults and
150/171 for fixed addressing.

- The [public read suite](../../tests/test_fifo_read.cpp) lowers READY
  after a valid grant, at selection of the first data command. READ and
  FASTREAD on all three models reproduced the failure before the fix.
  All six cases now retain the 16 queued words, 63 prefetched bytes and
  untouched destination. The model signals a forbidden access through
  the test port. The driver reports a failed transfer and an unresolved
  engine. This simulation makes no claim that SPI hardware signals an error.
- A second regression loses the sixth 40 MHz burst of a 400-byte buffered
  read at `0x1103`. Five payload bytes clock two pops despite zero reported
  RX. The host retains 297 confirmed bytes on 52 and 277 on 53/54. The
  possible core progress reaches 400 and 397 bytes respectively, so only
  52 reports a possible last-byte access. No case validates the image.
  Six temporary mutations failed individually, including dropping earlier
  pops from the bound and charging 16 possible pops for a smaller burst.

### Phase c checks

- Both phase b Debug caches contained the literal `$opt` for
  `LAN925X_ENABLE_ALL`. Fresh strict UBSan builds used explicit OFF and ON.
  Verified the upper-window definition on zero and 46 of 46 compilation
  units respectively. Both builds passed isolated headers and all 21
  suites after the fix. Inventory checks passed 309 rows, 132 selectors
  and 11 rejected mutations.
- Matched all 46 package inputs to each phase b extraction, comparing the
  component manifest as YAML. Reran both PlatformIO binaries and both
  CMake consumer tests. All passed. Verified the pinned SDK and all 15
  component source paths and objects, ELFs and binaries in each of the
  three existing ESP32-S3 builds. This correction changes only host tests,
  the model and reports. No package or firmware rebuild was needed.
- Rebuilt the optimized NDEBUG UBSan harness on each extraction with the
  upper option off and on. All six runs passed the revised read suite,
  guide example and 3,780 paired deadline cases covering 67,926 bursts
  each. A temporary sweep interrupted every data burst of a 400-byte
  mapped read at every byte boundary, across all alignments, five rates
  and three parts. Each run passed 26,424 cutoffs and 444 pre-CS refusals,
  including 7,548 cases with more than 255 bytes already staged. Checked
  the guarded prefix, model pops, core progress bounds, boundary effects,
  reuse refusal and preservation of the buffer obligation after abort.

### Phase d acceptance

The wrapper passed the phase c correction checkpoint, including both
inventory checks. Clean acceptance passed on the revision above with
main equal to origin/main. The wrapper verified whitespace, strict C++17
Release configure and build, all 21 suites, eligibility, reports,
repository integrity and all 13 repository tests. The offline LAN9253
example used 592 B and 640 B with four SyncManagers in each case.

Two fresh parallel read-only reviews covered source rights and independent
vectors across the full prompt diff. Neither found a blocker. Verified all
32 cached PDFs and rechecked READY, the loaded EEPROM prerequisite, SPI
termination, FIFO credits, the final DWORD and first-byte notification
effects. Independent enumeration reproduced the 720 guarded transfers
and 951 first-burst cutoffs. The inventory self-test passed 309 rows and
132 selectors and rejected all 11 mutations.

- Both strict UBSan builds passed all 21 suites with the upper window
  verified off and on. All six temporary driver mutations were detected.
- A temporary test interrupted publication after the final idle reply
  with deadline expiry, clock rollback, a generation change or a remap.
  It read a whole 400-byte mailbox or a six-byte header followed by a
  separate 257-byte tail, across all alignments and five rates. The
  enabled build also exercised crossings of `0x1FFF` on 53/54. Each
  build passed 120 controls and 480 interruptions. Guards and gaps stayed
  intact. Only successful whole reads validated an image. Every interruption
  withheld the successor and blocked another read before CS.
- Verified 46 files per existing extraction, both PlatformIO native
  clients, both CMake consumer modes and the pinned SDK and artifacts
  from all three ESP32-S3 builds. Rebuilt the optimized UBSan harness
  for all three packages with the upper option off and on. Each run
  passed the read suite, guide example, 3,780 paired deadline cases,
  26,424 burst cutoffs and 444 refusals.

Closure changes only this report, the index and the ledger. Eligibility
selected [prompt 20](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/20_fifo-write.md) with 19 complete.
Hosted CI remains deferred. No local Clang or ASan run, physical timing,
hardware, interoperability or conformance evidence. Upper range aliasing
and manager effects remain for [prompt 68](../prompts/94_case-68-ram-capture.md)
and [prompt 69](../prompts/94_case-69-manager-capture.md).
