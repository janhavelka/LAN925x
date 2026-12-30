# Prompt 25 — Read coherent distributed and buffer event times

Status: COMPLETE
Revision: ccbae68a8b7868d4c5431378704ffcfa77c96b98
Output: dc-snapshots
Checks: PASS

## Evidence

### Phase b delivery

The phase b dispatch receipt matched main and origin/main at
`d39d0a11d7c6070278bdc2367318d4faa1051518`.
Eligibility selected [25](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/25_clock-observations.md) with 24
complete. Checked the [field-access producer](prompt_12.md), catalog,
CSR group, tests, recovery rules and package lists. The focused checks
below cover working changes on that base for LAN9252, LAN9253 and LAN9254
with synthetic revisions, four-wire SPI 0x80 and external configuration EEPROM.

- Extended the [model](../../tests/support/ChipModel.h) first with
  independent clock stimulus, qualifying receive captures, network-selected
  buffer events and a PDI system latch. The [model tests](../../tests/test_chip_model.cpp)
  also exercise individual bytes and three independent buffer latches.
- [Controller::DcRead](../../src/DcRead.cpp) checks the ClockSample owner
  and uses a single [session](../../src/ControllerSession.h). The
  [public types](../../include/LAN925x/Controller.h) keep 32-bit samples
  narrow and separate local from system time. A sample carries the read
  generation and source. No cache, extrapolation or synchronization verdict.
  Added the operation ID, CTest registration, source list, both exports,
  usage and recovery guidance, support status and change log.
- The [inventory](../reference/chip-inventory.json) assigns nine rows to
  25 including signed speed counts. Added read evidence at 0910 as well.
  Prompt 44 retains comparison writes. [Generic writes](../../tests/test_csr_write.cpp)
  are refused. Next SYNC times, start and LATCH edge captures use system
  time and stay with prompts 26, 44 and 27 respectively.

### Sources and independent review

Verified all 32 cached PDFs offline and checked these [Microchip
editions](../reference/README.md), including the register notes.

| Evidence | LAN9252 DS00001909A | LAN9253 DS00003421B | LAN9254 DS00003422B |
| --- | --- | --- | --- |
| SPI pins and PDI | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| CSR read flow and alignment note 4 | 209 fig. 12-10, 218 | 277 fig. 11-12, 288 | 298 fig. 11-12, 309 |
| Manager Activate, port, system and processing times | 275–278 | 346–349 | 368–371 |
| Offset, difference and speed counts | 279–281 | 350–352 | 372–374 |
| System time units, next pulses and edge latches | 285–290 | 356–361 | 378–383 |
| Local buffer events | 291 | 362 | 384 |

Two fresh parallel read-only reviews checked rights and independent
vectors. Neither found a production blocker. Rechecked the following
points on the pages above and against the tested diff.

- System time latches on the PDI read of 0910. A network read has a
  separate frame reference. System nanoseconds are explicit for SYNC.
  Local nanoseconds follow from the additive offset relationship.
  The difference is the mean magnitude in system time units. Bit 31
  clear denotes a local copy greater than or equal to received time on
  52 and smaller on 53/54. Preserve the word and comparison even at zero.
  The extreme signed speed vectors stress decoding beyond valid settings.
- The port fields capture 32-bit local preamble times. Only 52 lists
  APWR alongside BWR and FPWR. The 53/54 upper-field text prints
  09000h. Use 0900h from the offset and low-byte trigger. The 64-bit
  processing capture has no documented PDI read latch. Exclude new
  captures and reject a changed upper word across the low read.
- Manager Activate bits 6 and 7 default off and enable ECAT change
  and PDI start/change respectively. Each local DWORD latches on its
  own low byte. Reading a timestamp leaves Activate untouched. Added
  the vector review's checks for both PDI values before another manager
  can overwrite them and for the latch count after a lost launch.

### Phase b checks

- [dc_snapshots](../../tests/test_dc.cpp) checks MOSI, CS, RX, counts
  and effects at 20, 30, 30.000001, 40 and 80 MHz. System commands
  `02 03 04 10 09 04 C0` and `02 03 04 14 09 04 C0` take ten
  exchanges with one busy poll each, 70 bytes per direction for READ,
  78 for 52 FASTREAD and 86 for 53/54 FASTREAD. At most two exchanges
  per step and N + 3 per command. System takes two commands, processing
  three and each other observation one.
- Advancing 32 ns between halves retained `0x00000007FFFFFFF0`.
  The next sample gave `0x0000000800000010`. Covered a second chip,
  competing low read, reported external relatch, command mismatch,
  deadline equality, reset, stale generations and abandonment.
  An identical external relatch can go undetected. The
  [owner](../architecture.md#clock-observations) must exclude it.
- Seven faults at every exchange across eleven sources gave 1,176 cases.
  Pre-CS refusal, short transfer, lost reply, late return, reset, failed
  CS release and combined errors preserved native and cleanup outcomes.
  Checked `busNotReleased`, `csrCommandOutstanding` and
  `writePossiblyCommitted` on ambiguous launches. `transferNotRetired`,
  `fifoEngineActive` and `bufferPossiblyOpened` stayed clear. Resolved
  bus and CSR obligations before startup without replaying the latch.
- The first Debug run exposed a callback left active during restart,
  an insufficient host poll limit after reset and a test continuing
  on the wrong workspace. Corrected the harness. Strict GCC 15.1 C++17
  Debug with trapping UBSan, libstdc++ assertions, no exceptions or RTTI
  passed isolated headers and all 27 suites with features OFF and ON.
  Inventory passed 309 rows, 132 selectors and 11 rejection cases.
- Matched 51 files per extraction. Managed PlatformIO 6.2.0 and
  isolated 6.1.19 native clients and both CMake client modes passed.
  The isolated tool reported an unavailable upgrade check. Six optimized
  NDEBUG UBSan runs across both feature settings on all three extractions
  each passed the suite plus temporary sweeps of 453 generation changes
  and 18 cases at 65,535 polls.
- ESP-IDF activation could not locate esp-clangd. Used the side-by-side
  helper with process-local SDK paths and offline component discovery.
  Verified the 6.1.1 workflow pin, all 20 extracted component objects,
  ELF and binary per ESP32-S3 consumer, offline bring-up and declared
  compile-only build.

### Phase c independent review and correction

Phase c started with main equal to origin/main at
`d5ef3c7607d014810a1f15ced2301c51febaae1c`.
Its phase b receipt on the working changes from `d39d0a11` passed both
inventory checks, whitespace, native configure and build, all 27 suites,
eligibility, reports, repository integrity and 13 repository tests.
That receipt predates the correction below.

Reviewed all 22 changed files since the phase b base. Two fresh parallel
read-only reviews checked source rights and independent vectors. Both
identified the missing check for retained PDI buffer change time after
disabling capture. [dc_snapshots](../../tests/test_dc.cpp) now checks
all three retained values. Reverified the 32 cached PDFs offline and
checked the SPI pin and CSR tables, latch points, triggers, time bases,
widths and polarity against the pages above. The processing register
still requires exclusion of new captures.

The lead reproduced a relatch between DWORDs on each model. After
the low read of `0x00000007FFFFFFF0`, a foreign one-byte read at
`0910` latched the clock 32 ns later. The previous driver published
`0x00000008FFFFFFF0` in eight exchanges. The new regression failed for
all three chip models against the phase b library.

- Only BUSY self-clears in the command register (52 p. 218, 53 p. 288,
  54 p. 309). [DcRead](../../src/DcRead.cpp) now passes the previous
  completion to the [CSR session](../../src/CoreAccess.cpp). Its existing
  idle read checks direction, size and address before the next launch.
  The rollover reproduction now ends at exchange five with `Invalidated`,
  the conflicting CMD, a completed low latch and no sample. The idle
  engine leaves no outstanding command. Access becomes uncertain.
- Registered cases check revalidation and a fresh pair, both processing
  gaps and reserved bits. The [ownership rule](../architecture.md#clock-observations)
  still applies when another reader leaves the same command. No extra
  exchanges or public API changes. Other CSR callers retain their
  previous idle checks.

### Phase c checks

- Strict GCC C++17 Debug with the phase b UBSan flags passed isolated
  headers and all 27 suites with `LAN925X_ENABLE_ALL` verified OFF and ON.
  The inventory self-test passed 309 rows, 132 selectors and 11 refusals.
- Verified 51 files in each fresh extraction. Both PlatformIO versions
  and both CMake client modes passed. Core 6.1.19 again reported an
  unavailable upgrade check.
- Six optimized NDEBUG UBSan runs across all three extractions and both
  settings passed the registered clock suite, 453 generation changes
  and 18 maximum-poll cases each. Each run also flipped every idle CMD
  bit at the three gaps across all parts and five SPI rates. Of 1,440
  cases, 900 rejected changed fields, 45 reported BUSY with an outstanding
  command and 495 ignored reserved bits.
- ESP-IDF 6.1.1 activation again could not find esp-clangd. Used the
  side-by-side helper with process-local SDK paths and component discovery
  disabled. The SDK warned about console encoding. Verified the pinned
  revision and all 20 extracted objects, ELF and binary for the ESP32-S3
  consumer, offline bring-up and declared compile-only builds.

### Phase d acceptance

The wrapper passed both inventory checks and the native checkpoint on
the phase c changes. It verified clean main equal to origin/main at the
revision above. Acceptance on that commit passed whitespace, strict
C++17 Release configure and build, all 27 CTest suites, eligibility,
reports, repository integrity and all 13 repository tests. The offline
LAN9253 example used four managers and 592 B or 640 B for 96 B or 112 B
of input respectively.

Two fresh parallel read-only reviews covered the full change from
`d39d0a11` through the idle command correction. The vector review
confirmed rollover, deadline limits, competing reads and recovery.
The source review found ambiguous wording for bit 31 of `092C`.
Rechecked all three register tables (52 p. 279, 53 p. 350, 54 p. 372)
and clarified the [reference](../reference/events-and-clocks.md#read-the-right-clock)
and [inventory](../reference/chip-inventory.json). The comparison uses
the local copy of system time and received system time. The driver
already decodes this comparison correctly. Verified 32 cached PDFs
offline and checked the latch points, widths and time bases above.
The updated inventory passed all 309 rows, 132 selectors and 11 rejection
cases.

- Both Debug UBSan settings passed all 27 suites again. All 51 files
  in each phase c extraction matched the accepted inputs. Reran both
  PlatformIO clients and both CMake client modes. Reverified the SDK pin,
  20 component objects, ELF and binary per existing ESP32-S3 build.
- Six optimized UBSan runs on those extractions repeated the clock suite,
  idle bit, generation and maximum-poll checks. Each added 540 cases
  across all parts, five SPI rates and zero, one or three busy polls.
  Advancing 32 ns crossed the low word, bit 63 or the full 64-bit wrap.
  All 135 uninterrupted pairs retained the original value and the next
  sample reflected the advance. All 270 byte or word relatches and 135
  reported identical DWORD relatches invalidated the pair without a sample.

Closure changes only the two reference descriptions, ledger, index and
report. Eligibility selects [26](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/26_sync-pulses.md) next.
Hosted CI remains deferred. No local Clang or ASan, physical,
interoperability or conformance evidence. Confirm triggers, timing,
rollover and polarity on [bench 71](../prompts/94_case-71-clock-capture.md).
