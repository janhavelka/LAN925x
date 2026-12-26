# Prompt 32 — Operate GPIO and LED functions per package

Status: PARTIAL
Revision: 7aea3bb320bdda4dd96df36800a086f9e9ddc4c0
Output: pin-functions
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [32](../prompts/32_pin-functions.md) with 31 complete.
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

Wrapper native and repository checks for this checkpoint, phase c
independent review and phase d acceptance remain pending. Hosted CI
is deferred. No Clang, ASan, physical, interoperability or conformance
evidence. [Bench 72](../prompts/72_services-capture.md) must verify the
listed nets, indicator response, direction, refusal and restoration.
