# Prompt 32 — Operate GPIO and LED functions per package

Status: COMPLETE
Revision: dd8baf2738be21b560bdf691ab099a288d6b0317
Output: pin-functions
Checks: PASS

## Evidence

### Phase b delivery

Phase b started at `7aea3bb320bdda4dd96df36800a086f9e9ddc4c0`.
Eligibility selected [32](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/32_pin-functions.md) with 31 complete.
Checked [prompt 13](prompt_13.md), the actual checked write path, startup
strap checks, field ownership, tests and package inputs. Focused checks
cover the changes on this base for four-wire Microchip SPI 0x80 with an
external configuration EEPROM and synthetic revisions.

- Extended [ChipModel](../../tests/support/ChipModel.h) and
  [IrqModel](../../tests/support/IrqModel.h) before adding the driver.
  The model accepts PDI and network writes to GPO even with MII on the
  pads. It then returns zero for GPI. [Raw model cases](../../tests/test_chip_model.cpp)
  also deny PDI writes to 0F00 and 0F18 and access to 0139 on 52.
- Added [PinFunctions](../../src/PinFunctions.cpp), the
  [controller API](../architecture.md#gpio-and-leds), appended operation
  identifiers, CTest registration, shared source and export lists,
  recovery and support notes. All nine owned [inventory rows](../reference/chip-inventory.json)
  name the suite. Grouped CSR admission now reserves a trailing system
  write when required. No generic field write permission changed.
- The [pad list](../hardware.md#gpio-and-indicator-pads) reconciles
  GPIO0–15 and LINK0–2, RUN and ERR with both SPI columns. CHIP_MODE
  00 (also 01 on 53/54) allows GPIO. Modes 10 and 11 use MII and LINK2
  and refuse GPIO before CS. The package and connected masks are caller
  declarations. Exclude any unresolved net. Only physical checks can
  establish continuity, pulls, sampled levels, output drive and load.
  Check 54 pins 36, 62 and 58 against the checklist conflicts. Check
  pin 9 on 53/54 for a ground tie and PME use before fitting the part.

### Primary sources and independent reviews

Verified 32 cached PDFs offline. Checked original package tables and
notes in the [indexed Microchip editions](../reference/README.md).

| Printed pages | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Package tables 3-1 and 3-2 where applicable, chip mode | 12–16, 296 | 13–14, 368 | 13–15, 390–391 |
| GPIO, extended PDI word, output and input rights | 201, 248–250, 292–293 | 267, 318–320, 363–364 | 288, 339–342, 385–386 |
| LED routing, current indication, automatic cancellation and ASIC selects | 208, 241 | 275–276, 310, 313 | 296–297, 331, 334 |
| PMT_CTRL, polarity and table 5-2 timing | 47–49, 208, 35–36 | 56–59, 377–378, 43–44 | 56–59, 399–400, 43–44 |
| Indirect DATA and CMD | 217–218 | 287–288 | 308–309 |

The normal 50 ns CS interval and 24 header clocks give at least 350 ns
at 80 MHz. This covers the 165 ns PMT readback and 170/160 ns delays to
IRQ_CFG and INT_STS. LED_DIS preserves wake configuration and never
copies W1C status, sleep or clock disable requests. HW_CFG changes
preserve PHY controls. Polarity on 52 remains strap-only.

Two fresh parallel read-only reviews checked rights and independent
vectors. Confirmed the coupled polarity requirement in section 11.12.3
on 53/54. Added explicit matching, inverted and independent wiring,
checked the resulting pair before drive and tested both split refusal
and paired changes. Widened the LED_DIS constant before shifting. Added
the suggested deadline boundary. At 40 MHz two host reads take 18 bytes.
With 9 microseconds left, the remaining 41 bytes cannot finish strictly
before the deadline. The operation stops before CSR idle.

### Focused checks

- [pin_functions](../../tests/test_pins.cpp) checks exact MOSI, CS,
  RX, maximum polls, effects and bounds at 20, 30, 30.000001, 40 and
  80 MHz. Tested all override codes, explicit release, AL change and
  new error cancellation, disabled routing, wrong package, sparse
  masks, EEPROM mismatch, PME conflict, grounded ERR and two controllers.
  A network write of zero between the GPO read and write lost to the
  stale merge DA8B. A later network write of 7 won. Exclude the other
  writer throughout the update. Readback cannot establish drive.
- Injected pre-CS refusal, short transfer, lost reply, late return,
  reset, failed CS release and combined errors at every frame in the
  base operation vectors. Checked native and cleanup errors, reentry,
  publication failure, restart and no replay. Restore CS first on
  `busNotReleased`. Resolve `csrCommandOutstanding` before reuse.
  `writePossiblyCommitted` may refer only to DATA or CMD. Inspect
  the separate target effect and follow [recovery](../architecture.md#recovery).
  No retained transfer, FIFO, buffer, EEPROM or MII obligations arose.
- Strict C++17 Debug GCC with trapping UBSan, libstdc++ assertions, no
  RTTI or exceptions passed isolated headers and all 34 suites with all
  options off and on. Reran chip_model and pin_functions in both builds
  after adding the raw rights vectors. Inventory passed 309 rows and
  132 selectors.
- Verified 60 files in each of three extractions. Native clients passed
  with managed PlatformIO 6.2.0 and isolated 6.1.19 and both CMake
  integration modes. Six optimized NDEBUG UBSan runs across the three
  extractions with options off and on each passed the pin suite and a
  temporary sweep of 262,144 pair configurations across the four package
  profiles.
- ESP-IDF 6.1.1 matched workflow pin `051e4c4e`. Activation through
  the SDK wrapper could not find esp-clangd. Used the installed
  side-by-side helper, process-local paths, SDK Python and Xtensa GCC
  15.2. Verified 29 component objects including PinFunctions, ELF and
  binary for each ESP32-S3 build against the extracted component
  (consumer, offline and declared compile-only).

### Phase c independent review and fixes

Phase c started at `7c13b052315437aa00bbbb8f49a53f4da0ec6239`.
Its phase b working-tree receipt passed both inventory checks, whitespace,
Release configure and build, all 34 suites, eligibility, reports,
repository integrity and 13 repository tests. That receipt predates
these fixes. Reviewed the full phase b diff, the prompt 13 contract,
shared CSR session, recovery, model, inventory and package inputs.
Two fresh parallel read-only reviews covered source rights and test
vectors. Both finished. Reverified 32 cached PDFs and checked the
package, chip mode, GPIO, LED and register pages above.

- [PinFunctions](../../src/PinFunctions.cpp) now ignores reserved bits
  7–5 on RUN and ERR reads. All three editions pp. 5 and 7 leave their
  read values unspecified. The override tables require zero on writes.
  The new [pin tests](../../tests/test_pins.cpp) reproduced six failures
  before correction. DATA byte BDh now reports override with blink
  code 13 on every supported package and indicator.
- [ChipModel](../../tests/support/ChipModel.h) now checks the new AL
  Status before canceling RUN override for PDI writes and mirrored
  AL Control. See 52 pp. 239–241, 53 pp. 308–310, 54 pp. 329–331.
  All four profiles previously lost override on mirrored state 5.
  The model retains the malformed request for diagnostics, keeps the
  override and then returns automatic flicker on entry to Bootstrap.
- Corrected the synthetic two-port straps on 53/54 (table 3-11 p. 32).
  With 100FD_B high, CHIP_MODE0 also sets 100FD_A in mode 01.
  Polarity updates now check HW_CFG writes of 0500000Ch in mode 00
  and 0780000Ch in mode 01. Both retain GPIO access. Three-port
  modes still refuse GPIO. The shared GPO merge still needs exclusion
  of network writes through completion.
- Updated the [pin conflicts](../hardware.md#documentation-conflicts-and-errata).
  DS00003663C p. 31 names both 36 and 49 for MII_LINK. Check both
  and 62 on 54. Reconciled figure 11-10 with the strap table and
  HW_CFG note 4 on 53/54. A load error forces the ERRLED driver
  enabled only for active-low polarity (p. 28 and section 11.12.2).

### Phase c checks

- GCC 15.1 strict C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed ten isolated headers and 34 suites each
  with all options off and on. Inventory self-test passed 309 rows,
  132 selectors and 11 rejection cases.
- Verified 60 files per fresh extraction. PlatformIO 6.2.0 and 6.1.19
  native clients and both CMake integration modes passed. Each of six
  optimized NDEBUG UBSan runs across the three packages and both
  feature settings passed the pin suite and temporary model checks
  covering 262,144 GPIO configurations, 1,536 LED read bytes, eight
  poll boundary cases and 160 ambiguous writes.
- At 80 MHz with a frozen clock, three commands completing on poll
  65,535 each used 196,614 exchanges in total. Exhaustion on the
  first command stopped at 65,537 with only `csrCommandOutstanding`.
  At all five rates, six and seven clocked bytes with identical
  zero-progress errors produced different target outcomes. Only
  seven delivered the write (52 p. 113, 53 p. 160, 54 p. 181).
  Both kept `writePossiblyCommitted`, plus `csrCommandOutstanding`
  for indirect launches. Neither replayed the write.
- ESP-IDF 6.1.1 at workflow pin `051e4c4e` again lacked esp-clangd
  during activation. Used the installed side-by-side helper, process-local
  paths, SDK Python and Xtensa GCC 15.2. Verified 29 component objects
  including PinFunctions from the new extraction, ELF and binary for
  the consumer, offline and declared compile-only ESP32-S3 builds.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. The phase c edits passed both inventory checks. Clean acceptance
passed whitespace, strict C++17 Release configure and build, all 34
suites, eligibility, reports, repository integrity and 13 repository
tests. The LAN9253 budget example used 592 and 640 bytes with four
SyncManagers.

Two fresh parallel read-only reviews found no blocker. Verified all
32 cached PDFs. Compared all 64 GPIO positions and the LED pads across
the four package profiles with the SPI tables. Rechecked GPIO sections
on pp. 201, 267 and 288, the mode tables, both masters' GPO rights,
read-only GPI and PDI protection of 0F00. DS00001909A p. 223 reserves
0139. The corrected override reads, cancellation tests and two-port
PHY masks agree with the pages above.

- Both Debug UBSan configurations again passed all 34 suites. Inventory
  checks covered 309 rows, 132 selectors and 11 rejected mutations.
- Matched all 60 inputs in each phase c extraction to the accepted
  tree, comparing the component manifest as YAML. Reran both PlatformIO
  clients, both CMake modes and all six optimized UBSan sweeps above.
  All passed. Rechecked the SDK pin, application sources, ESP32-S3
  target, 29 packaged objects, ELF and binary for each unchanged
  phase c firmware build.
- An additional temporary test against the extracted component passed
  with features off and on. Each run toggled every nonzero 16-bit GPO
  mask on all four profiles (262,140 updates). Removing one selected
  connection refused all 262,140 requests without traffic. In 28 model
  races, a network write of 1440h before the latch sample yielded
  9441h after the merge. Between sample and commit the stale DA8Bh
  won. After commit the network value remained 1440h.

Closure changes only this report, the index and the ledger. Eligibility
selects [prompt 33](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/33_diagnostics.md) with 32 complete.
Hosted CI is deferred. No Clang, ASan, physical, interoperability or
conformance evidence. [Bench 72](../prompts/94_case-72-services-capture.md)
must verify the listed nets, indicator response, direction, refusal
and restoration. Include LAN9254 pins 36, 49, 58 and 62 and pin 9
on LAN9253/54 in the continuity checks.
