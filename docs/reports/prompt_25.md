# Prompt 25 — Read coherent distributed and buffer event times

Status: PARTIAL
Revision: d39d0a11d7c6070278bdc2367318d4faa1051518
Output: dc-snapshots
Checks: PASS

## Evidence

### Phase b delivery

The dispatch receipt matched main and origin/main at the revision above.
Eligibility selected [25](../prompts/25_clock-observations.md) with 24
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
  An unreported external relatch cannot be detected. The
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

### Remaining work

Check the wrapper checkpoint receipt and independently review the full
prompt in phase c. Phase d needs clean acceptance. Hosted CI deferred.
No local Clang or ASan, physical, interoperability or conformance evidence.
Confirm triggers, timing, rollover and polarity on [bench 71](../prompts/71_clock-capture.md).
