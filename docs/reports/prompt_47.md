# Prompt 47 — Measure the PHY signal quality on LAN9253 and LAN9254

Status: COMPLETE
Revision: f6b65242e4d40ec5c8e68ab64a374760a1d6949d
Output: signal-quality
Checks: PASS

## Evidence

### Phase b · Chip model

The wrapper verified main equal to origin/main at `1299df0988430186120ce2b78e511656d576d9bf`
after [46](prompt_46.md) closed. Eligibility selected [47](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/47_signal-quality.md).
Checked [14](prompt_14.md) against Reset.cpp and test_reset.cpp and
[45](prompt_45.md) against Mii.cpp, PhyMmd.cpp and test_mmd.cpp.
Selected PHY reset already has a separate scope. Keep signal quality
outside the general MMD read list and reuse the checked selection path.

Verified 32 cached PDFs and compared original [Microchip pages](../reference/README.md).
LAN9252 DS00001909A table 11-14 pp. 175–176 ends device 30 at index 15.
The signal quality fields and sequence match across LAN9253 and LAN9254
in section 10.2.14 and tables 10-9, 10-12, 10-15 and 10-16. Indices below
are decimal in MMD 30 unless marked direct.

| DS00003421B | DS00003422B | Interpretation for the model |
| --- | --- | --- |
| 199, 204–205 | 220, 225–226 | Direct register 20 on both PHYs receives 0x0400, 0, 0x0400. Write 0x7200 to the declared test register, then 0x4401 to direct 20. Neither test register is tabulated. |
| 235–236, 255–256 | 256–257, 276–277 | Indirect via 13 and 14. Read-only 16 holds the 16-bit mean slicer error. At 17 and 18 bit 9 invalidates each 9-bit MSE independently. |
| 257 | 278 | Read-only 19 gives current SQI in 3–1 and lowest SQI in 7–5 without validity bits. At 20 each peak byte independently encodes 0–63, invalid 64–254 or pending 255. Worst peak occupies the high byte. |
| 200–202, 258 | 221–223, 279 | Write bit 15 of control 21 with reserved bits zero. It self-clears. Follow the register descriptions for a new worst-value interval on capture. The prose names configuration for capture and reads for restart. |
| 259 | 280 | Configuration 22 has peak scale 15–14 and filter 13–10, MSE scale 9–8, persistent reset 7, square mode 6, enable 5 and MSE filter 4–0. Interpret the three-digit default for the four-bit peak filter as 5, yielding 0x146E. |
| 200, 260 | 221, 281 | Thresholds 23–29 use bits 8–0. Equality qualifies for the higher index. Latch thresholds, mode, scales and filters on enable rising from zero. Enable defaults high. |

Extended [ChipModel](../../tests/support/ChipModel.h) and
[chip_model](../../tests/test_chip_model.cpp) on this base. Recorded
model coverage on all 17 owned [inventory rows](../reference/chip-inventory.json).
Raw four-wire SPI 0x80 frames exercise both integrated PHYs with a synthetic
external configuration EEPROM. The LAN9252 model rejects test entry and DCQ access.
LAN9253/54 vectors cover order, enable edges, read-only fields, threshold
boundaries, frozen results, MSE 511 and bit 9, peak 63/64/254/255, unread
captures and isolated reset. Stimuli enter after filtering and scaling.
Exceptional codes use single-sample windows. No analog filter, mixed
validity or sampling cadence is inferred.

Direct register 21 is a synthetic fixture input only. The actual
PHY_TSTWRITE address and test exit remain undocumented. See the
[questions for Microchip](../hardware.md#documentation-conflicts-and-errata).
The model assumes selected PHY reset ends test mode. The entire feature
remains bench-unverified until [75](../prompts/94_case-75-phy-capture.md).
No console command or fixture case is safe without a confirmed address,
isolated links and verified recovery for both PHYs.

### Model checks

GCC 15.1 strict C++17 builds of test_chip_model.cpp passed directly
with O2 and NDEBUG and with O1, trapping UBSan and libstdc++ assertions.
The inventory self-test passed 309 rows and all 21 rejection cases.
These results cover the model changes only. Public and package inputs
were unchanged. The wrapper passed inventory, whitespace, native build,
50 tests, eligibility and both repository checks on the model changes.

### Phase b · Configuration and captured fields

The wrapper verified main equal to origin/main at `30a2683f701806cfbc015a042d5681523c5f76bd`.
Eligibility still selected 47. Rechecked the cached editions and fields
above against the model, generic MII rights and MMD selection.
Added the default-off `LAN925X_ENABLE_SIGNAL_QUALITY` option, public
[settings and capture types](../../include/LAN925x/Controller.h),
[field checks and decoding](../../src/SignalQuality.cpp), source list and
both exports. The [API](../architecture.md#signal-quality) performs no I/O.

The new [signal_quality suite](../../tests/test_signal_quality.cpp) checks
8,192 filter and scale combinations, all threshold widths and overflow
before narrowing. Each MSE, SQI and peak word visits all 65,536 bit
patterns. The suite also checks silent generic PHY refusals on all three
parts and MMD refusals when enabled. The [diagnostic_view suite](../../tests/test_diagnostics.cpp)
checks both PHYs for test entry and capture across supported chip modes
and five SPI speeds. Inventory entries distinguish this coverage from
the chip model. No signal quality bus operation is exposed yet.

- Strict C++17 Release passed signal_quality, diagnostic_view, phy_mmd and
  chip_model in three configurations. Tested defaults, signal quality
  alone and all options with trapping UBSan and libstdc++ assertions.
  GNU nm found zero signal quality definitions by default and three in
  each enabled archive.
- PlatformIO and ESP-IDF extractions verified 75 files each. Both passed
  enabled CMake target and source consumers and the signal_quality vectors
  linked against each extracted archive. Native PlatformIO ran the default
  112-byte example.
- The pinned ESP-IDF 6.1.1 launcher could not activate because esp-clangd
  was unavailable. Used the installed side-by-side helper, SDK Python
  and process-local paths to Xtensa GCC 15.2 at SDK commit 051e4c4e.
  Built the extracted ESP32-S3 consumer with signal quality enabled.
  Verified all three symbols in the component archive and the existence
  of the ELF, map and binary. The example does not call the new API.

The wrapper passed inventory, whitespace, native configure and build,
51 tests, eligibility and both repository checks for the field changes.

### Phase b · Prepare both PHYs

The wrapper verified main equal to origin/main at `02b6b189b750c22ef7e5ee9775b53f3616cc72ec`.
Eligibility selected 47 with both producers complete. Verified the cache
and rechecked the preparation note and register fields on both editions.
Table 10-12 leaves gaps but identifies no PHY_TSTWRITE address. Accept
only an explicitly declared direct index outside the listed registers
and control 20. The synthetic test declarations are not board guidance.

Added [startSignalQualityPreparation](../../src/SignalQuality.cpp),
[controller state and MI progress](../../include/LAN925x/Controller.h)
and an [operation identifier](../../include/LAN925x/OperationResult.h).
Moved the selector and readback checks from [PhyMmd.cpp](../../src/PhyMmd.cpp)
to the [shared MI path](../../src/Mii.cpp). Generic rights are unchanged.
One claim spans ten paired-sequence writes, ten additional PHY selections
and eighteen indirect writes with address, index and mode readback.
Reserve the remaining minimum wire time across checks under one deadline.
The [bounds and recovery](../architecture.md#signal-quality) cover the
per-controller masks maintained across workspaces, notification and
startup in Controller.cpp, selected and chip resets in Reset.cpp and
successful soft reset in PhyMaintenance.cpp.

The [signal_quality suite](../../tests/test_signal_quality.cpp) checked
silent refusals including LAN9252, missing declaration, collisions and
overflow. On LAN9253 and LAN9254 with external EEPROM and 40 MHz
compatibility FASTREAD, modes 00 and 11, compared all 8,320 exchanges
at two MI polls and one CSR poll. Checked 82 MI writes, 54 reads, both
latched configurations, exclusive progress, release and selected resets.
Injected refusal, short transfer, lost reply, late return, reset and
failed CS release at the second rising edge on A and final configuration
launch. Checked open flags and no replay. Also lost the reply after an
accepted PHY_TSTWRITE, checked a second controller, retained test mode
on bus loss and prepared from scratch after external reset and startup.

- Seven focused suites passed in each strict C++17 Release build with
  defaults, MMD alone, signal quality alone and all options with trapping
  UBSan. Ran reset_recovery, diagnostic_view, mii_management, phy_maintenance,
  phy_mmd, signal_quality and chip_model. The preparation declaration and
  archive symbol were absent in both disabled builds.
- Both fresh 75-file package extractions passed enabled target and direct
  source consumers and linked signal_quality vectors. Default native
  PlatformIO ran the 112-byte example. The ESP32-S3 consumer compiled
  against the extracted component with signal quality enabled. Verified
  its preparation symbol, ELF, map and binary. The same esp-clangd
  launcher issue required the installed SDK 6.1.1 Python and process-local
  tool paths again. The firmware example does not exercise preparation.

The wrapper passed inventory, whitespace, native configure and build,
51 tests, eligibility and both repository checks for preparation.

### Phase b · Capture and read

The wrapper verified main equal to origin/main at `f80082c83207e02730f934dfe7b87c3452c29b1f`.
Rechecked the 32 cached PDFs and the DCQ chapters and register pages
listed above. Added [capture](../../src/SignalCapture.cpp) and
[read](../../src/SignalRead.cpp) for one PHY after successful preparation
of both in the current startup. Capture writes 0x8000 to 30.21. Read
selects 30.16 through 30.20 separately under one claim. The shared
[MI path](../../src/Mii.cpp) holds all five words until verified release.
An uncertain trigger invalidates the affected capture. See the
[operation bounds and recovery rules](../architecture.md#signal-quality).

On both LAN9253 and LAN9254 the [vectors](../../tests/test_signal_quality.cpp)
compared the full four-wire traces for each PHY, including remapped A.
At two MI polls and one CSR poll, capture took 528 exchanges and read
took 2,232. Delaying to three and two polls reached 695 and 2,965.
Checked raw and decoded extrema, invalid MSE, pending and invalid peaks,
repeat capture, stale startup, controller isolation and reset. Injected
refusal, short transfer, lost reply, late return, reset and CS release
failure. Lost replies after acceptance and at final release readback
checked that neither operation replays and failed reads expose no sample.

- The same seven focused suites passed in all four configurations above,
  including trapping UBSan and libstdc++ assertions with all options.
  Checked declarations and archive symbols for all three operations in
  enabled and disabled builds. The inventory self-test passed.
- PlatformIO and ESP-IDF extractions verified 77 files each. Both passed
  enabled CMake target and direct source consumers and linked signal_quality
  vectors. Native PlatformIO ran the default 112-byte example.
- Built the enabled ESP32-S3 example from the extracted component and
  verified all three operation symbols in the archive and the ELF, map
  and binary outputs. The launcher still lacked esp-clangd. Used the
  installed SDK 6.1.1 helper, Python and process-local Xtensa GCC 15.2
  paths at SDK commit 051e4c4e. The example does not call the operations.

The wrapper passed both inventory checks, whitespace, native configure
and build, 51 tests, eligibility and both repository checks on the
capture and read changes based on `f80082c`.

### Phase c · Independent review and correction

The wrapper verified main equal to origin/main at `95f2294e46a88edfc6928c86d53bef9cc2cc88fb`.
Eligibility selected 47. Two fresh parallel reviews covered the whole
change since `1299df0`. The source and rights review checked the entry
sequence and every DCQ field against both original editions. The vector
review independently derived the exchange counts and checked fault,
reset, passive and disabled paths. Rechecked the findings against the
diff, the pages listed above and the reset and MMD producer contracts.
All 32 cached PDFs verified.

- A failed PHY switch could report the preceding PHY's completed
  transfer on the new target. For example, at exchange 4,519 with two
  MI polls and one CSR poll, only B had latched its configuration.
  [Mii.cpp](../../src/Mii.cpp) now describes A's upcoming selector with
  empty transfer effects and poll history. The 73 completed commands
  and both test masks survive. The new [switch fault vectors](../../tests/test_signal_quality.cpp)
  failed against the earlier archive and passed after the change.
  They lose the selector launch reply at all ten changes on each part
  in mode 11. The successful wire sequence is unchanged.
- Documented the [autonomous reset risk](../architecture.md#signal-quality)
  on fixed full-duplex links in §11.11.6 (53 p. 272, 54 p. 293).
  The caller must exclude these resets between claims. Recorded the
  [conflicting peak save intervals](../hardware.md#documentation-conflicts-and-errata)
  in §10.2.14.4. The model and driver assume no sampling period.

### Phase c checks

- The same seven focused suites passed in strict C++17 Release with
  defaults, MMD alone, signal quality alone and all options with trapping
  UBSan and libstdc++ assertions. The delayed preparation test reached
  11,080 exchanges at three MI polls and two CSR polls. A short deadline
  stopped preparation before CS. GNU nm confirmed three public operation
  definitions when enabled and none when disabled. Inventory self-test
  passed 309 rows and all 21 rejection cases.
- Both fresh 77-file extractions matched the corrected MI source and
  passed enabled CMake target and direct source consumers and linked
  signal quality vectors. Native PlatformIO ran the 112-byte example.
- The ESP-IDF launcher still lacked esp-clangd. Used the installed
  6.1.1 helper and Python with process-local Xtensa GCC paths at SDK
  commit `051e4c4e`. The first example copy lacked its sibling consumer
  header. Restoring that directory from the extraction allowed the
  enabled ESP32-S3 build to pass. Verified the three public operations
  in the component archive and the ELF, map and binary outputs. The
  firmware does not exercise the operations.

### Phase d · Final acceptance

The wrapper passed both inventory checks, whitespace, native configure
and build, 51 tests, eligibility and repository checks on the correction
over `95f2294`. It verified main equal to origin/main at the revision
above. Clean acceptance there passed whitespace, strict C++17 Release
configure and build, all 51 CTest suites, the LAN9253 budget example
(592 B and 640 B used), eligibility, reports, repository integrity and
17 repository tests.

Two fresh parallel read-only reviews confirmed the correction. Reverified
all 32 cached PDFs and compared the paired entry sequence, DCQ fields,
enable edge, capture and reset notes against the original pages above.
At two MI polls and one CSR poll, the nine direct PHY changes launch at
exchanges 127 through 703 in steps of 72. The change back to A at
4,519 retains 73 completed commands and reports no new MI effect.
Independent counts matched all three operation bounds at both poll settings.

All seven focused suites passed again in the four phase c configurations,
including trapping UBSan with all options. Verified the three public
operation symbols in enabled archives and their absence when disabled.
The inventory self-test passed 309 rows and all 21 rejection cases.
All 77 files in each extraction matched the accepted tree, comparing
the repacked component manifest as YAML. Reran both CMake consumer
modes, enabled signal quality vectors and the native PlatformIO example.
Verified the existing ESP32-S3 build inputs, enabled compilation, archive
symbols, ELF, map and binary without rebuilding the target.

Closure changes only this report, the index and the ledger. The entire
module remains bench-unverified until [75](../prompts/94_case-75-phy-capture.md).
Obtain Microchip confirmation of PHY_TSTWRITE before physical use and
verify test exit, capture timing and worst-value restart on each part.
Hosted CI is deferred. No local Clang, ASan, Arduino rebuild, hardware,
interoperability or conformance evidence in this phase.
