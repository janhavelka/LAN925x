# Prompt 27 — Configure and consume hardware LATCH captures

Status: PARTIAL
Revision: 4bf4aeca4d272caff4822c385415a5385d00bd2c
Output: latch-capture
Checks: PASS

## Evidence

### Phase b delivery

The dispatch receipt matched main and origin/main at the revision above.
Eligibility selected [27](../prompts/27_edge-capture.md) with 26 complete.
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
[bench 71](../prompts/71_clock-capture.md). The driver reports possible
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
  features OFF and ON. Initially the model test expected a clear AL byte
  despite an earlier manager activation. Corrected the assertions to
  require bit 4 to survive alongside the independent latch request.
  Inventory self-test passed 309 rows, 132 selectors and 11 rejections.
- Verified 53 files in each fresh extraction. PlatformIO 6.2.0 and
  isolated 6.1.19 native clients and both CMake client modes passed.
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

### Remaining work

Await the wrapper checkpoint and native receipt. Phase c must review
the entire prompt independently before phase d acceptance. Hosted CI
is deferred. No local Clang or ASan run, hardware access, physical
timing, interoperability or conformance evidence.
