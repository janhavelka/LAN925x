# Prompt 27 — Configure and consume hardware LATCH captures

Status: COMPLETE
Revision: fc4935c23fac1ecd3a78bb84bf7397cc63f89f33
Output: latch-capture
Checks: PASS

## Evidence

### Phase b delivery

The phase b dispatch receipt matched main and origin/main at
`4bf4aeca4d272caff4822c385415a5385d00bd2c`.
Eligibility selected [27](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/27_edge-capture.md) with 26 complete.
Checked the [write](prompt_13.md) and [time](prompt_25.md) producers,
[SYNC routing](prompt_26.md), field owners, CSR session, recovery rules,
model, tests and package lists. The focused checks cover working changes
on that base for LAN9252, LAN9253 and LAN9254 with synthetic revisions,
four-wire Microchip SPI 0x80 and an external configuration EEPROM.

- Extended the [model](../../tests/support/ChipModel.h) first. Qualified
  pin transitions update independent times, pending flags and AL or ECAT
  events. The PDI low-byte read copies the time into a separate shadow.
  [Model tests](../../tests/test_chip_model.cpp) check individual bytes,
  network ownership, reserved bits and survival of other events.
- Added [Controller::LatchCapture](../../src/LatchCapture.cpp),
  [public types](../../include/LAN925x/Controller.h), operation IDs,
  CTest registration, the CMake source and both package exports.
  [SYNC and LATCH](../../src/SyncPulses.cpp) share pad selection,
  PMT_CTRL checks and session release. All three calls check the declared
  route before callbacks and verify the live mux and channel owner before
  accessing a LATCH register. No writes to ownership or EEPROM.
- Updated the [API and recovery rules](../architecture.md#latch-capture),
  [clock reference](../reference/events-and-clocks.md#read-the-right-clock),
  support, verification, README and change log. Added test evidence to
  [all eight owned rows](../reference/chip-inventory.json), plus 0151,
  0980 and pin routing. Classified the four time reads as operations.

### Primary sources and independent review

Verified all 32 cached PDFs offline and checked these
[Microchip editions](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pads, mux and PDI | 12–16, 197, 242 | 13–14, 262, 311 | 13–15, 283, 332 |
| ECAT_DIS and PME selection | No PME pad | 57–59 | 57–59 |
| CSR flows and alignment note 4 | 209–210 figs. 12-10/11, 218 | 277–278 figs. 11-12/13, 288 | 298–299 figs. 11-12/13, 309 |
| EEPROM routing, ECAT and AL events | 247, 251–253 | 317, 323–324 | 338, 345–346 |
| Cyclic ownership, modes, status and time notes | 282, 287–290 | 353, 358–361 | 375, 380–383 |

Two fresh parallel read-only reviews checked source rights and
independent vectors. Neither found a blocker. Rechecked the low/high
DWORD addresses and possible single-event masks against the tables
and the tested diff. All values below are hexadecimal.

| Input | 0980 mask | Control | Status | Rising low/high, mask | Falling low/high, mask |
| --- | --- | --- | --- | --- | --- |
| LATCH0 | 10 | 09A8 | 09AE | 09B0/09B4, 01 | 09B8/09BC, 02 |
| LATCH1 | 20 | 09A9 | 09AF | 09C0/09C4, 01 | 09C8/09CC, 02 |

Status bit 2 is the pin level. Only single events set bits 0 and 1.
The PDI handles AL bit 1 for assigned units. ECAT event bit 0 belongs
to the network. The shared pads are 34/18 on 52 and 53, 43/22 on 54.
With SYNC selected, SPI has no documented alternate on 52, held-low
inputs on 53 and alternate pads 65/66 on 54. Confirm actual wiring.

The tables specify a separate PDI latch of bits 63 through 8 at the
low byte. They tie clearing to reading the time under the assigned
owner. The model clears at low-byte access and drops a pending flag
when switching that edge to continuous. Confirm those assumptions on
[bench 71](../prompts/94_case-71-clock-capture.md). The driver reports possible
loss starting at low command launch even when an earlier status was
clear. A completed low read alone never publishes a timestamp.
Interpret overwrite risk only on a successful capture.

With one completion poll, configure, status and consume take 12, 16
and 24 exchanges on 52, plus one PMT_CTRL read on 53/54. FASTREAD
totals are 92, 124 and 186 bytes each way on 52, 109, 145 and 213 on
53/54. For falling LATCH1 the low launch is
`02 03 04 C8 09 04 C0`. On 52 a pre-CS refusal at exchange 18 leaves
the edge untouched. Loss at launch or poll leaves a possible effect
and outstanding CSR. A short DATA return at exchange 20 retains
completed low-read evidence and mask 2 without a sample.

### Phase b checks

- [latch_capture](../../tests/test_latch.cpp) checks exact MOSI, CS,
  RX and maximum calls at 20, 30, 30.000001, 40 and 80 MHz. Covered both
  channels and edges, unequal high words, mixed modes, intervening
  captures, AL and IRQ release, known and live conflicts, wire limits,
  reentry, two controllers, reset and changed idle echo between halves.
  [Generic writes](../../tests/test_csr_write.cpp) remain closed.
- Refusal, short, lost, late, reset, failed release and combined faults
  at every exchange check native and cleanup errors and no replay.
  Failed DATA staging can set `writePossiblyCommitted` alone. Ambiguous
  CMD launch can also set `csrCommandOutstanding`. A failed release adds
  `busNotReleased`. No retained transfer, FIFO or buffer obligations.
  Recovery preserves replacement edges across startup and status checks.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 29 suites with
  features enabled. Initially the model test expected a clear AL byte
  despite an earlier manager activation. Corrected the assertions to
  require bit 4 to survive alongside the independent latch request.
  Inventory self-test passed 309 rows, 132 selectors and 11 rejections.
- Verified 53 files in each fresh extraction. PlatformIO 6.2.0 and
  isolated 6.1.19 native clients and the CMake source snapshot passed.
  The isolated tool reported an unavailable upgrade check.
  Six optimized NDEBUG UBSan runs across all three extractions and both
  settings each passed the registered LATCH suite, 34,816 route cases,
  1,668 generation changes, 180 lost replies with replacement events,
  6,480 short or lost prefixes and 72 cases at 65,535 polls.
- ESP-IDF activation could not find esp-clangd. Used the installed
  side-by-side 6.1.1 helper with process-local tool paths and offline
  component discovery. Verified SDK pin `051e4c4e`, 22 extracted
  component objects, ELF and binary per ESP32-S3 consumer, offline
  bring-up and declared compile-only build.

### Phase c independent review and regression test

Phase c started with main equal to origin/main at
`e67cd7e0136c55e228630d659e249a2d36cae0cf`.
The phase b receipt on the changes from `4bf4aeca` passed both inventory
checks, whitespace, native configure and build, 29 CTest suites,
eligibility, reports, repository integrity and all 13 repository tests.
That receipt predates the new regression test.

Reviewed all 23 changed files, the prompt and the contracts from
[13](prompt_13.md), [25](prompt_25.md) and [26](prompt_26.md).
Two fresh parallel read-only reviews covered source rights and
independent vectors. Neither found a production defect. Verified all
32 cached PDFs offline and rechecked the three parts against the pages
above, including pin selection, EEPROM routing, PME, CSR figures and
alignment, ownership, AL and ECAT events and the time register notes.
All four low and high address pairs and masks match the table above.
Only the selected single event is at risk from a time read. The pin
level and the other edge remain independent.

The vector review identified a gap in mixed-mode fault coverage.
[mixedModes](../../tests/test_latch.cpp) now stops FASTREAD after
seven bytes of the low DATA exchange on a continuous edge. It checks
completed low-command evidence, zero possible event mask, no sample or
stale status, and preservation of the opposite single event and AL bit 1.
After startup the first single timestamp is still available and the
continuous read count has not advanced. A temporary build that wrongly
set the mask on every short time read passed the previous suite and
failed all 12 new part, channel and edge combinations.

### Phase c checks

- Both phase b Debug caches held literal `$o` for `LAN925X_ENABLE_ALL`.
  Both CMake client caches had the same issue for `USE_SOURCES`.
  The generated commands enabled all features and used the source
  snapshot in both runs. Corrected the phase b evidence above.
- Fresh strict GCC 15.1 C++17 Debug builds with trapping UBSan,
  libstdc++ assertions, no exceptions or RTTI passed isolated headers
  and all 29 suites with features OFF and ON. Verified the cache values
  and feature definitions in the compiler commands. Both CMake clients
  passed against the 6.1.19 extraction. Verified that one linked the
  library target and the other compiled the sources directly.
- The inventory self-test passed 309 rows, 132 selectors and 11
  rejections. Rechecked 53 files in each of the three extractions and
  the existing ESP32-S3 build artifacts against the pinned SDK and
  component sources. No packaged files or build inputs changed.
- Six optimized NDEBUG UBSan runs across those extractions and both
  feature settings repeated the phase b sweeps and the updated suite.
  Each also passed 7,680 short or lost DATA replies across all mode
  combinations, both DWORDs and five clock rates. An edge arrived
  after status and a replacement followed the low read. Revalidation
  and status preserved the replacement for a fresh caller request.

### Phase d acceptance

The wrapper rebuilt the updated LATCH test and passed both inventory
checks and the native checkpoint before `f17a518`. The next commit
changed only AGENTS.md. At the clean revision above, main matched
origin/main with zero commits ahead or behind. The acceptance receipt
passed whitespace, strict C++17 Release configure and build, all 29
CTest suites, eligibility, reports, repository integrity and all 13
repository tests. The offline LAN9253 example used four SyncManagers
and 592 B or 640 B for 96 B or 112 B of input respectively.

Two fresh parallel read-only reviews checked register rights and
independent test vectors across the full change from `4bf4aeca`.
Neither found a blocker. Verified all 32 cached PDFs and rechecked
the four address pairs, event masks and ownership against the three
primary tables above. The inventory self-test passed 309 rows, 132
selectors and 11 rejections.

- Reran `latch_capture`, `chip_model`, `csr_write`, `dc_snapshots`
  and `sync_pulses` in both phase c Debug UBSan builds. All passed.
- A temporary model test passed 4,608 cases per feature setting.
  It selected continuous or single-event mode independently for
  each edge on each channel, varied both pin levels and assigned
  the other channel to either PDI or ECAT on all three parts.
  Successful reads and seven-byte FASTREAD replies at either DATA
  word preserved the other channel's flags and unrelated AL and ECAT
  events. Short replies yielded no partial timestamp. Startup and
  status checks left the selected low read count at one.
- Reverified 53 files per extraction and reran both PlatformIO
  clients and both CMake client modes. Rechecked the SDK pin and
  22 component objects, ELF and binary per existing ESP32-S3 build.

Closure changes only the ledger, index and this report. Eligibility
selects [28](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/28_eeprom-read.md) next. Exact clearing on
partial reads and the effect of mode changes on pending flags remain
for [bench 71](../prompts/94_case-71-clock-capture.md). Hosted CI is deferred.
No local Clang or ASan run, hardware access, physical timing,
interoperability or conformance evidence.
