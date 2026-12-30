# Prompt 49 — Configure PHY wake sources and PME

Status: COMPLETE
Revision: b926c6d7050890b2c372a706848adb60adf642b0
Output: wake-sources
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at
`99d4dc98ff6c2a52241ff39b6241d36f059c7ea7`.
Eligibility selected [49](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/49_wake-sources.md). Checked
[45](prompt_45.md) against MMD selection, [48](prompt_48.md) against
power, readiness and IRQ handling, and both against the current
model, tests and package lists. Evidence below covers working changes
on that base. All three profiles use four-wire Microchip SPI 0x80,
external configuration EEPROM and synthetic revisions.

Extended [ChipModel](../../tests/support/ChipModel.h) first. Added
default-off `LAN925X_ENABLE_WAKE`, [Controller::Wake](../../include/LAN925x/Controller.h),
operation IDs, [wake programming](../../src/Wake.cpp), CMake registration
and both exports. [Mii.cpp](../../src/Mii.cpp) keeps the guarded
selector sequence and separate claims. ControllerSession.h and
CoreAccess.cpp reserve later host writes as well as reads. Reset.cpp
invalidates a saved sample after selected PHY reset. Updated README,
[API, bounds and recovery](../architecture.md#phy-wake-sources) and
all 18 owned [inventory rows](../reference/chip-inventory.json).
The console and fixture have no safe case for replacing interrupt masks,
changing link power and driving shared pads. These need independent
stimulus, pad capture and restoration in [77](../prompts/94_case-77-wake-capture.md).

### Device and rights review

Verified the 32 cached PDFs. Compared the [Microchip originals](../reference/README.md)
including the following pages and notes.

| DS00001909A | DS00003421B | DS00003422B | Interpretation |
| --- | --- | --- | --- |
| 43–49 | 51–59 | 51–59 | Section 6.3 and figure 6-1. Any enabled PHY interrupt can latch a port event. Use PMT_CTRL bits 14/15 for gates and 16/17 for W1C. Preserve PM_WAKE at 27 per the register table. Clear the PHY before PMT and service host IRQ last. |
| 13–16, 44 | 13–14, 28, 33, 52–53, 58 | 13–15, 28, 33, 52–53, 58 | Table 3-1 SPI pads. LAN9252 has IRQ only. PME selections 1 through 4 use pins 9, 10, 34, 18 on LAN9253 and 9, 10, 43, 22 on LAN9254. Require the declared package, route and explicit pad availability for PME. Check ERRLED strap, EEPROM errors and drive before mapping. |
| 129–131, 161, 170–173 | 188–190, 223, 230–233 | 209–211, 244, 251–254 | Tables 11-2/3 and 10-2/3. Use primary interrupt mode. PHY 17.13 enables EDPD. PHY 30 selects link up/down at 9/4, energy at 7 and WoL at 8. PHY 29 read consumes all flags. Mask a serviced INT7 per note 3. |
| 132–135, 175–186 | 191–194, 235–247 | 212–215, 256–268 | Tables 11-4 and 10-4, MMD maps 11-14 and 10-15 and individual PCS registers. Packet matching requires valid length and FCS. WUCSR low nibble enables broadcast, magic, filter and exact DA in ascending order. The next nibble and filter A bit 14 are W1C. |

**Conflicting reset rules.** LAN9252 p. 179, LAN9253 p. 242 and
LAN9254 p. 263 say only pin reset or power cycling clears WoL registers.
Notes 17/18/18 say RESET_CTL PHY reset clears NASR fields and Basic
Control soft reset preserves them. The model uses the notes. Discard
stale observations, never skip programming based on the configured
bit and check retention on hardware.

### Independent vectors and corrections

The [wake suite](../../tests/test_wake.cpp) uses the independent
[wire builder](../../tests/support/MiiRig.h) shared with test_mmd.cpp.
For MAC 00-11-22-33-44-55, PCS 32865–32867 hold 0011, 2233, 4455
in hex. Offset 14 and all three address options give filter A 870E.
Selected byte indices 0, 10, 17, 34, 51, 68, 85, 102 and 127 give
words 8000, 0040, 0020, 0010, 0008, 0004, 0002, 0401 in ascending
PCS order 32801–32808. Independent parallel byte equations and the
serial driver agree for ASCII 123456789 across those positions.
The [RevEng CRC-16/MODBUS check](https://reveng.sourceforge.io/crc-catalogue/16.htm#crc.cat.crc-16-modbus)
is 4B37. Reversing the output bits gives ECD2 for filter B.
The data sheets label one update CRC-32 but define sixteen equations
and no numeric example.

Two fresh parallel read-only reviews checked sources and rights, and
independently derived packing, CRC and wire counts. Confirmed their
findings against the tables, code and failing regressions. Unmask INT8
under the disabled PMT gate before enabling packet detection to avoid
missing a rising edge during programming. Service retained PHY flags
even when the sampled host status was clear, without issuing PMT W1C.
Acknowledgement no longer consumes PHY 29 a second time. Late energy
can hold PMT asserted and stays available for the next service.
Identical repeated causes may still coalesce. Disarm leaves PME mapped.

At two MI polls and one CSR poll the full arm, observation and corrected
acknowledgement use 9,265, 1,565 and 2,512 exchanges. The last count
drops one 164-exchange read from the initial review. Verified exact MOSI,
CS, RX, aggregate counts and effects on B and remapped A. Three MI polls
and two CSR polls reached 12,175 and 2,041 for arm and observation.
Tested each source and near miss, simultaneous and masked events, wrong
clear order, final enable loss, both reset paths, abandonment, two
controllers, disabled startup and all four PME selections. Injected
pre-CS refusal, short, lost, late, reset and failed release at PCS write,
consuming PHY read and host enable and clear. Checked open flags,
non-replay and external reset recovery with a new deadline. The
[combined test](../../tests/test_signal_quality.cpp) checks PHY power
mode writes invalidate both captures and preserve test masks.

### Phase b focused checks

- Strict GCC C++17 Release and public headers passed with defaults,
  wake alone and all options with trapping UBSan and libstdc++ assertions.
  Passed wake_sources, power_states, phy_mmd, mii_management, host_irq,
  reset_recovery, phy_maintenance, phy_observations and signal_quality.
  GNU nm found the three starts in enabled archives and none by default.
  Inventory self-test passed 309 rows and 21 rejection cases.
- Corrected export ordering. Both actual package extractions verified
  80 files. CMake target and direct-source consumers passed with wake
  enabled, as did wake vectors linked to each extracted archive.
  Managed PlatformIO native ran the 112-byte example with a process-local
  copy of installed SCons 4.11.1.
- The ESP-IDF launcher failed activating esp-clangd. Used the installed
  6.1.1 helper, SDK Python and process-local paths at SDK 051e4c4e.
  Built the extracted ESP32-S3 example with its shared consumer header
  and wake enabled. Verified ELF, map, binary and all three starts in
  the component archive. The example does not exercise wake.

### Phase c independent review and fixes

The wrapper verified main equal to origin/main at
`bf7c65188ed4a777d4c906946d1f938d46a890aa`.
The native receipt for the phase b edits on `99d4dc98` passed both
inventory checks, whitespace, configure, build, 53 tests, eligibility,
reports and both repository checks. Eligibility still selects 49.

Two fresh parallel read-only reviews covered the 22-file change,
one for sources and rights and one for independent vectors. Reverified
the 32 cached PDFs and checked the three editions, pin assignments,
register tables and footnotes above against the implementation.
Rebuilt the MAC, mask and filter A words and confirmed filter B
`ECD2` from the external MODBUS check above. Confirmed the primary
INT7 service rule, PHY-before-PMT clear order, preservation of the
other port and the single consuming read. Rechecked open flags and
recovery against the MII, reset and power paths from 45 and 48.

Reproduced three failures before the corrections below. The checks
cover the working changes on top of the revision above.

- [Mii.cpp](../../src/Mii.cpp) now invalidates both saved observations
  when signal quality preparation starts on A and also programs B.
  [signal_quality](../../tests/test_signal_quality.cpp) verifies that
  acknowledgement of the old B sample returns Invalidated before CS
  on 53/54. Documented the caller's duty to exclude autonomous resets
  during service per 52 p. 205 and 53/54 pp. 272/293.
- [ChipModel](../../tests/support/ChipModel.h) now evaluates WOL_INT
  edges on WUCSR writes as well as packets. Re-enabling a retained
  broadcast flag raises INT8 under its mask, per tables 11-2 and 10-2
  note 2. A PHY event now reaches automatic wake through the selected
  PMT gate and PM_WAKE per section 6.3.2 and figure 6-1.
- [wake_sources](../../tests/test_wake.cpp) checks address match in D1
  on remapped A and energy in D2 on B, manual wake and peer-only gates,
  fresh startup and retained causes on all parts. Checked both reset
  paths in the model. Basic Control preserves the wake words and
  RESET_CTL clears them under the NASR notes. The conflicting
  hardware descriptions remain unresolved.

### Phase c checks

- At 20, 40 and 80 MHz checked refusal before CS at the exclusive
  wire limit and success one microsecond later with a fixed model
  clock. At M=2 and C=1, arm used 6,526 reads and 2,739 writes,
  observe 1,104 and 461, acknowledge 1,772 and 740. The full
  acknowledgement took 2,512 exchanges and reached 3,294 at M=3
  and C=2. A deadline refusal after admission uses up the saved sample.
- Public headers and 13 focused suites passed in strict GCC 15.1
  C++17 Release with defaults, wake alone and all options. The last
  used trapping UBSan and libstdc++ assertions. Covered the nine
  phase b suites plus chip_model, pin_functions, sync_pulses and
  latch_capture. GNU nm confirmed the three public starts only in
  enabled archives. Inventory self-test passed 309 rows, 132 selectors
  and 21 rejection cases.
- Verified 80 files per fresh PlatformIO and ESP-IDF extraction.
  Both CMake consumer modes and archive-linked wake and signal quality
  tests passed with wake, power, signal quality and PHY maintenance
  enabled under trapping UBSan. Managed PlatformIO native ran the
  112-byte example using a process-local copy of SCons 4.11.1.
- The launcher could not activate esp-clangd. Used the installed
  ESP-IDF 6.1.1 helper, SDK Python and process-local paths, including
  the ROM ELF directory on the final build. Git ownership checks
  prevented automatic SDK revision lookup. Verified SDK HEAD directly
  at the workflow pin `051e4c4e`. Built the extracted ESP32-S3 example
  with wake, power and signal quality enabled. Verified the three
  definitions, 11 component start symbols, ELF, map and binary.
  The example does not exercise those operations.

### Phase d final acceptance

The wrapper passed both inventory checks, whitespace, native configure
and build, 53 tests, eligibility, reports and repository checks on the
phase c edits over `bf7c6518`. It verified main equal to origin/main
at the revision above. Clean acceptance on that revision passed strict
GCC C++17 Release configure and build, all 53 CTest suites, the offline
LAN9253 budget example (592 B and 640 B used), whitespace, eligibility,
reports, repository integrity and all 17 repository tests.

Two fresh parallel read-only reviews found no blocker. Reverified 32
cached PDFs and compared the three editions on the pages above. Page 7
of each defines LAN9252 WC and LAN9253/54 W1C as write one to clear.
Rebuilt the mask and MAC words from the register bit ranges. All three
sets of byte equations yielded `ECD2` for the outside check above,
with filter A `870E`. Independent exchange counts agreed for both poll
limits, including 2,512 and 3,294 for full acknowledgement. Rechecked
the single PHY 29 read, INT7 mask, selective PHY and PMT clears, late
events, pad conflicts, reset invalidation and all three phase c fixes.

The 13 focused suites and public headers passed again with defaults,
wake alone and all options, the last with trapping UBSan and libstdc++
assertions. Verified the three wake starts in both enabled archives
and none by default. Inventory self-test passed 309 rows, 132 selectors
and 21 rejection cases.

All 80 files in each phase c extraction matched the accepted tree,
comparing the repacked component manifest as YAML. Both CMake consumer
modes, newly linked wake and signal quality tests against each archive
and the managed PlatformIO native example passed. Verified the existing
ESP-IDF 6.1.1 ESP32-S3 build inputs, three feature definitions, 11 start
symbols, ELF, map and binary without rebuilding the firmware.

Closure changes only this report, the index and the ledger. Hosted CI
deferred. No Clang, ASan, Arduino, physical, interoperability or
conformance result in this phase. Verify pin drive, reset retention,
packet ordering, interrupt races and timing on an authorized fixture
in [77](../prompts/94_case-77-wake-capture.md).
