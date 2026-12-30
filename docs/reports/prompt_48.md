# Prompt 48 — Enter and leave low-power states

Status: COMPLETE
Revision: 4eca40a464c87d42ccc131282524be2ee9607cfa
Output: power-states
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`6886e7fe668ac1617cd9054cbedffd4a8e96f5de`.
Eligibility selected [48](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/48_power-states.md) with 47 complete.
Checked [21](prompt_21.md) against FIFO and buffer handoff,
[22](prompt_22.md) against host IRQ and PMT_CTRL, [30](prompt_30.md)
against MI ownership and PHY status, and [39](prompt_39.md) against
the inventory, tests and package checks. Results below cover changes
on that base for LAN9252, LAN9253 and LAN9254 with synthetic revisions,
four-wire Microchip SPI 0x80 and external configuration EEPROM.

Extended the [chip model](../../tests/support/ChipModel.h) and
[IRQ model](../../tests/support/IrqModel.h) first. Added default-off
`LAN925X_ENABLE_POWER`, the [public API](../../include/LAN925x/Controller.h),
operation identifiers, [power transitions](../../src/Power.cpp) and
[PHY power-down](../../src/PhyPower.cpp) to CMake and both package
exports. [MII](../../src/Mii.cpp) checks detection settings and shares
its restoration and release sequence. D3 uses separate A and B claims,
a cumulative wire budget and a final host check. Controller.cpp blocks
discovery during sleep and clock stops. ControllerSession.h and
CoreAccess.cpp reserve the remaining host frames. PramEngine shares its
idle check with power entry. See [bounds and recovery](../architecture.md#power-states)
and the [SPI conflict](../spi.md#cold-start-and-register-spaces).

### Source and retention review

Verified the cached [Microchip originals](../reference/README.md)
including AN1911 DS00001911A. Compared the following pages and notes.

| DS00001909A | DS00003421B | DS00003422B | Interpretation |
| --- | --- | --- | --- |
| 44–46 | 53–55 | 53–55 | Section 6.3.3 and table 6-2 with notes 1–3. Two consecutive ones at bit 21 gate the core without resetting it. Zero clears the count. D0 is normal. D1 stops system clocks. D2 also requests PLL shutdown, conditional on both PHYs in energy detect or general power-down. Network clocks depend on their sources. D3 gates network clocks and stops PLL and XTAL, including CLK_25 output on 53/54. |
| 45–46 | 55 | 55 | Same order in section 6.3.4.1 on all three. Select mode and wake, arrange detection then notification, quiesce, then issue sleep separately. D3 requires both integrated PHYs down and manual exit. |
| 47–49 | 56–59 | 56–59 | Use PM_MODE 31–29, sleep 28, wake 27 despite figure 6-1 labeling wake as 28. Preserve LED disable, event enables and applicable PME routing, buffer, indication, polarity and enable. Never echo W1C bits. Only BYTE_TEST, HW_CFG, PMT_CTRL and RESET_CTL can be read before READY. No writes. |
| 46, 104 | 55, 145 | 55, 166 | Section 6.3.4.2 and AN1911 p. 5 support a manual SPI wake attempt. Sections 10.2.2 and 9.2.2 describe pin activity as ineffective and require a rising CS after D0. Discard the first BYTE_TEST, poll for signature then READY within 2 ms and require fresh startup. |
| 131, 136, 144–145 | 190, 195, 206–207 | 211, 216, 227–228 | Basic Control bit 11 leaves PHY management available. Clearing it resets the transceiver without resetting or reloading PHY registers. Exclude automatic link reconfiguration and resets (52 p. 205, 53 p. 272, 54 p. 293). |

D1, D2 and D3 all retain configuration and register contents except
for documented field effects. READY drops on entry and rises on return
to stable D0, raising the ready event. PM_MODE and PM_SLEEP_EN clear.
PM_WAKE and unacknowledged sources survive. The model checks selected
retained registers and leaves RAM intact. The driver discards access
validation and makes no promise of image freshness. PME detection and
routing setup belong to prompt 49. The model injects a qualified event.

### Phase b checks

- [Raw model tests](../../tests/test_chip_model.cpp) check conflicting
  mode and sleep writes, the ECAT_DIS counter, transceiver reset,
  retention, ignored wake, delayed READY and the four legal registers.
  The first driver run exposed a simulated wake delay surviving external
  reset. Cleared that delay on reset while preserving the existing
  independent cold-start stimulus.
- [Power tests](../../tests/test_power.cpp) cover exact MOSI, RX and CS
  counts, selected ports including mode 11, silent refusals, busy engines,
  disabled and independent controllers, no automatic sleep, partial
  disable and explicit recovery. Injected pre-CS refusal, short transfer,
  lost reply, late return, generation change and failed release. Checked
  open flags, no replay, ignored transactions, stalled wake and restart.
  PHY vectors span 20, 40 and 80 MHz. At 40 MHz, two MI polls and one
  CSR poll, D3 used 341 exchanges, 2,627 bytes on 52 and 2,867 on 53/54.
  Checked both sides of the minimum wire deadline.
- Two parallel read-only reviews checked original sources and rights
  and independently derived the vectors. No implementation blocker.
  Verified the suggested lost PHY B read command at exchange 255,
  local attempt 87. The new vector confirms unresolved MI ownership,
  outstanding MI and CSR commands, possible write and no sleep or retry.
- Strict GCC C++17 Release passed public header compilation and 17
  focused CTest suites with defaults, power alone and all options with
  trapping UBSan and libstdc++ assertions. Covered power_states,
  chip_model, access_state, compatibility_startup, field_access,
  reset_recovery, host_irq, pin_functions, sync_pulses, latch_capture,
  mii_management, phy_maintenance, phy_mmd, signal_quality,
  phy_observations, pram_engine and buffer_handoff. GNU nm found the
  five public starts in enabled archives and none by default.
- All five owned [inventory rows](../reference/chip-inventory.json)
  name the model and power tests. Inventory self-test passed 309 rows
  and 21 rejection cases. No console command or fixture case is safe
  without isolated links, independent wake and reset, and instrumentation
  for power and dependent clock outputs.
- Verified 79 files in each PlatformIO and ESP-IDF extraction. Both
  passed enabled CMake target and direct source consumers and power
  vectors linked against the extracted archives. Native PlatformIO
  reported the 112-byte measurement ready.
- The ESP-IDF 6.1.1 launcher failed activation because esp-clangd was
  unavailable. Used the installed side-by-side helper, SDK Python and
  process-local Xtensa GCC paths at SDK commit `051e4c4e`. The extracted
  ESP32-S3 example built with power enabled. Verified all five starts
  in the component archive and the ELF, map and binary. The firmware
  example does not exercise the new calls.

### Phase c · Independent review and fixes

Phase c began with main equal to origin/main at
`174c3be6cf791d9941f6b03e5a3872928ccd3885`.
Its native receipt for the phase b changes on `6886e7fe` passed both
inventory checks, whitespace, configure, build, 52 tests, eligibility,
reports and both repository checks. Eligibility still selected 48.

Two fresh parallel read-only reviews covered the full 27-file change.
One checked sources and access rights. The other independently derived
the wire counts and reviewed the model, vectors, open flags and recovery.
Rechecked the findings against the implementation and producer contracts.
Verified all 32 cached PDFs and compared the three editions and AN1911
on the pages above. The entry and retention rules agree. LAN9252 p. 45
explicitly names both PHYs. Applied that requirement also to the singular
wording on LAN9253/54 p. 54, consistent with table 6-2 note 3.

The new power and signal quality regressions failed before correction.
The following changes and checks are on top of the revision above.

- [Power.cpp](../../src/Power.cpp) now revokes ordinary access when
  PHY B's first exchange is refused after A completed. The local B
  result still reports no clocks. [Power tests](../../tests/test_power.cpp)
  refuse attempts 1, 169 and 337 and check cumulative bytes, releases
  and access state. Only the first leaves the controller ready.
- A partial ECAT_DIS pair and unverified disable or enable now report
  `writePossiblyCommitted` through Pending. Tests check both writes,
  abandonment, explicit recovery and clearance on verified readback.
  Clock regression during the sleep write or at wake admission now
  requires external reset. A simultaneous expired deadline remains
  visible even when the clock error takes precedence.
- [Mii.cpp](../../src/Mii.cpp) invalidates both signal quality captures
  and preparation at a possible PHY power change. The transceiver reset
  preserves registers, so the test masks remain. [Combined tests](../../tests/test_signal_quality.cpp)
  check both channels on 53/54, remapped A, an unchanged request, both
  edges and silent rejection of stale measurements and repeat preparation.
- Widened the PMT_CTRL shifts and D3 poll sums before arithmetic so
  they do not depend on 32-bit unsigned int. No 16-bit build was run.
  At three MI polls and two CSR polls the delayed D3 vector reached
  215 exchanges per claim plus five host exchanges. The 332 reads and
  103 writes total 3,377 bytes on LAN9252 and 3,709 on LAN9253/54.

### Phase c checks

- The same 17 focused CTest suites and public headers passed in strict
  GCC C++17 Release with defaults, power alone and all options with
  trapping UBSan and libstdc++ assertions. The headers, mii_management,
  power_states and signal_quality also passed with signal quality alone.
  GNU nm confirmed all five power starts in the enabled archives and
  none by default. Inventory self-test passed 309 rows and 21 rejections.
- Verified 79 files in each fresh PlatformIO and ESP-IDF extraction.
  Both passed CMake target and direct source consumers plus the power
  and signal quality vectors linked to the extracted archives with both
  options enabled. Managed PlatformIO native ran the 112-byte example
  with a process-local copy of SCons 4.11.1.
- The ESP-IDF launcher could not activate esp-clangd. The installed
  6.1.1 helper, SDK Python and process-local Xtensa GCC paths at
  `051e4c4e` built the extracted ESP32-S3 example with both options.
  Checked the ELF, map, binary and all eight starts in the component
  archive. The example does not exercise the operations.

### Phase d · Final acceptance

The wrapper passed both inventory checks, whitespace, native configure
and build, 52 CTest suites, eligibility, reports and repository checks
on the corrections over `174c3be6`. It verified main equal to origin/main
at the revision above. Clean acceptance on that revision passed strict
GCC C++17 Release configure and build, all 52 suites, the LAN9253 budget
example (592 B and 640 B used), whitespace, eligibility, reports,
repository integrity and all 17 repository tests.

Two fresh parallel read-only reviews found no blocker. Reverified all
32 cached PDFs and compared entry order, table 6-2 notes, retention,
PHY reset and wake restrictions against the three editions and AN1911
listed above. The independent wire counts matched the 341 and 435
exchange D3 vectors. Rechecked the corrected claim boundaries, pending
clock writes, clock regression handling and signal quality invalidation.

The 17 focused suites passed again with defaults, power alone and all
options under trapping UBSan. The three signal-only checks also passed.
Verified the public headers and five power starts in enabled archives
and their absence in disabled builds. Inventory self-test passed 309
rows and 21 rejection cases.

All 79 files in each phase c extraction matched the accepted tree,
comparing the repacked component manifest as YAML. Reran both CMake
consumer modes, linked and ran both vector suites against each extracted
archive, and ran the managed PlatformIO native example. Verified the
existing ESP32-S3 build inputs, both feature definitions, eight component
symbols, ELF, map and binary without rebuilding the firmware.

Closure changes only the report, index and ledger. Hosted CI deferred.
No local Clang, ASan, Arduino rebuild, hardware, interoperability or
conformance evidence in this phase. Confirm the conflicting SPI wake
descriptions, timing, retention and CLK_25 effects on each authorized
fixture in [77](../prompts/94_case-77-wake-capture.md).
