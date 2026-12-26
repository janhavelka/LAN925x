# Prompt 19 — Read process RAM through the compatibility FIFO

Status: PARTIAL
Revision: 87df57d372bafbdbd116b10a33f5107fc775506d
Output: fifo-read
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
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
  exceptions and RTTI disabled passed isolated headers and all 21 suites
  with all features off and on. Inventory checks passed 309 rows and
  132 selectors and rejected 11 mutations.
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

### Remaining work

Wrapper checkpoint, phase c independent review and phase d acceptance
remain pending. Hosted CI is deferred. No local Clang or ASan, physical
timing, hardware, interoperability or conformance evidence. Upper range
aliasing and manager effects remain for [prompt 68](../prompts/68_ram-capture.md)
and [prompt 69](../prompts/69_manager-capture.md).
