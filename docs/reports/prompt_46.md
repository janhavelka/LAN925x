# Prompt 46 — Run loopback, cable tests and PHY mode changes

Status: COMPLETE
Revision: f83cdca360ef78684940851110f7e807645ffe6d
Output: phy-maintenance
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at `274d38ab36e7873eb0841d4f75b2042b27d1c1b3`
after 45 closed. Eligibility selected [46](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/46_phy-maintenance.md).
Checked [14](prompt_14.md), [30](prompt_30.md) and [39](prompt_39.md)
against reset recovery, MII ownership, the chip model, registered tests
and package consumers. Results below cover the working changes on this
base for LAN9252, LAN9253 and LAN9254 with synthetic revisions, four-wire
Microchip SPI 0x80 and external configuration EEPROM.

Extended [ChipModel](../../tests/support/ChipModel.h) first. Added
[Controller::Mii::startMaintenance](../../include/LAN925x/Controller.h),
the [operation identifier](../../include/LAN925x/OperationResult.h),
[steps](../../src/PhyMaintenance.h) and [implementation](../../src/PhyMaintenance.cpp)
behind LAN925X_ENABLE_PHY_MAINTENANCE, off by default. The shared
[MII sequence](../../src/Mii.cpp) holds one claim under one absolute
deadline. Updated CMake and both manifests, README, [API and recovery](../architecture.md#phy-maintenance),
[catalog guidance](../reference/register-catalog.md) and the 14 owned
[inventory rows](../reference/chip-inventory.json). No fixture case or
console command can establish isolation, a controlled partner, the
physical loop interval or a safe restoration decision with the existing
board declaration. Keep these tests out of the passive diagnostic path.

### Source and rights review

Verified the 32 cached PDFs. Compared the [Microchip editions](../reference/README.md)
and [board constraints](../hardware.md#port-and-strap-review). Pages below
use printed numbering. These editions explicitly consolidate A and B
descriptions. Checked each bank separately using table 11-11 on 52 and
table 10-12 on 53/54, including A at 2 in mode 11 and B at 1.

| Subject | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Address, pins and A/B inventory | 120, 142–143, 203, 296 | 32, 179, 203–205, 270 | 32, 200, 224–226, 291 |
| TDR flow and matched length, figs. 11-5 and 10-5 | 136–140 | 195–199 | 216–220 |
| Both loopbacks, figs. 11-6/7 and 10-6/7 | 140 | 202–203 | 223–224 |
| Basic Control, advertisement and next page | 144–145, 150–151, 155 | 206–207, 212–213, 217 | 227–228, 233–234, 238 |
| Power-down, NASR, modes and address | 131, 159–163 | 190, 221–224 | 211, 242–245 |
| PHY 24, 25, 27, 28 and 31 | 164–165, 167–169, 174 | 225–226, 228–229, 234 | 246–247, 249–250, 255 |
| Core actions, link status, enhanced settings and MI control | 205, 238–239, 243, 264–267 | 272, 307–308, 312, 335–338 | 293, 328–329, 333, 357–360 |
| HW_CFG ANEG and AMDIX disables | absent | 377–378 | 399–400 |

MI detection can reconfigure the PHY. Enhanced detection can restart
AN or reset a PHY. LAN9253/54 describe 0x3300 and 0xA100 respectively.
Reject either detection path for the selected port before a claim.
With both disabled the standard PHY controls can override defaults.
HW_CFG updates preserve the other port and LED polarity. Never write
PHY 18. Soft reset leaves NASR intact. General power-down belongs to 48.

Use the near-end bit only for internal loopback. Connector loopback
uses the caller's physical loop. For TDR preserve SQE, applicable FEFI
and filter selection while applying the documented pair and 100 full
settings. Separate the raw open/short count from the matched length
nibble. The indexed text of [Microchip KB 000014918](https://support.microchip.com/s/article/Updates-to-LAN9253-LAN9254-Documentation)
dated 17 January 2024 confirms system-dependent errors. The live page
returned a CSS error. Its two embedded correction images remain
unverified. Recheck them before release and characterize each cable,
connector, PCB and fault location on [bench 75](../prompts/94_case-75-phy-capture.md).
No conversion or accuracy claim.

### Review and local verification

Two fresh parallel read-only reviews checked register rights and
independently derived wire vectors. Verified the findings and corrected
both PDI-ready samples, the energy detect power-down guard for TDR and
loopback, the width of poll arithmetic and HW_CFG shifts, and the
ambiguous unchanged sticky completion. A first poll identical to the
prior completed TDR result now withholds data after restoring settings.

- [Public tests](../../tests/test_phy_maintenance.cpp) and the
  [rig](../../tests/support/MiiRig.h) check both selectors, manual MDI
  and MDIX, all four results, matched link and speed, forced modes,
  soft reset, restart, both loopbacks, settings, active detection,
  wrong medium, busy state, failed restoration and two controllers.
  At 40 MHz with two PHY polls, two MI polls and one CSR poll, TDR uses
  1,120 CS sessions. The PHY write launches are 431, 551, 687, 871 and
  991 including the added energy-mode read. Three MI polls and two CSR
  polls use 1,480 sessions. Checked exact MOSI, RX lengths, total wire
  bytes, deadline and effects. Start uses at most two exchanges and
  check at most three. [Passive diagnostics](../../tests/test_diagnostics.cpp)
  issue no MI commands.
- Injected pre-CS refusal, short transfer, lost reply, late return,
  chip reset, failed CS release and combined errors at command launches.
  Preserve native and cleanup errors. Resolve busNotReleased first,
  then csrCommandOutstanding, miiCommandOutstanding and miiClaimUnresolved
  with the master. Check writePossiblyCommitted and individual effects
  including the trigger and both restores. No retained transfer, FIFO,
  buffer or EEPROM obligations. Lost PDI readiness ends traffic.
  Keep the port isolated on restoreRequired. Never resume or replay.
  Reset externally and revalidate on uncertain ownership or mode.
- Strict GCC 15.1 C++17 Release with options off, maintenance alone
  and all options, plus Debug trapping UBSan with libstdc++ assertions
  off/on for library options, each passed isolated headers and 8/8
  focused suites. Ran phy_maintenance, phy_mmd, phy_observations,
  mii_management, pin_functions, diagnostic_view, chip_model and
  reset_recovery. GNU nm found startMaintenance once in each enabled
  Release archive and zero times by default. Inventory self-test passed
  309 rows, 132 selectors and 21 rejection cases.
- PlatformIO and ESP-IDF extractions verified 74 files each. Both passed
  isolated headers, standalone clients, CMake target and source consumers
  and the enabled maintenance vectors. Native PlatformIO ran the 112-byte
  example. ESP-IDF 6.1.1 at workflow pin 051e4c4e could not activate
  through the launcher because esp-clangd was unavailable. Used the
  installed side-by-side helper, SDK Python and process-local paths to
  Xtensa GCC 15.2. The extracted ESP32-S3 consumer built with maintenance
  enabled. Checked the definition, component symbol, ELF, map and binary.

### Phase c independent review and fixes

The wrapper passed inventory, whitespace, native configure and build,
50 tests and repository checks on the phase b changes over `274d38a`.
It verified main equal to origin/main at `dc43771836b8739230266b4b2c4ac4bd75e73931`.
Two fresh parallel read-only reviews covered source rights and independent
wire vectors. Checked the full phase b diff, verified all 32 cached PDFs and
compared the cited A and B register tables with the commands, detection
guards, interrupted writes, cleanup and disabled paths. The two-poll
TDR trace still takes 280 CSR accesses and 1,120 CS sessions.

Reproduced both defects in the maintenance-only Release build before
fixing them in [PhyMaintenance.cpp](../../src/PhyMaintenance.cpp).

- PHY 18 MODE 101 is reserved and 110 means power down. See table
  11-12 on 52 pp. 162–163 and table 10-13 on 53 p. 224 and 54 p. 245.
  Both banks now refuse either mode after one PHY read even when Basic
  Control looks normal. No PHY write or test follows.
- PHY 25 bit 14 selects the filter on 52 p. 165, 53 p. 226 and 54 p. 247.
  A changed bit in the completed sample previously allowed a false
  restoration claim. Verify it against the saved setting after restoring
  0 and 27. The new fault case checks a single trigger, both completed
  restores, `CleanupError`, `restoreRequired` and no published data.
  RX vectors now verify the exact restore of 0x0100 on both banks.
  TX retains the 0x3100 case.

On these changes all five configurations above passed the eight focused
suites each, including both trapping UBSan runs. Inventory self-test
passed all 21 rejection cases. Both fresh 74-file package extractions
passed header, standalone, CMake target and source consumer checks and
the updated enabled vectors. Native PlatformIO ran the 112-byte example.
The 6.1.1 launcher again failed activation on esp-clangd. The installed
SDK helper and process-local paths at pin 051e4c4e built the extracted
ESP32-S3 example with maintenance enabled. Verified the component
symbol, ELF, map and binary.

### Phase d acceptance

The wrapper passed both inventory checks, whitespace, native configure
and build, 50 tests and repository checks on the phase c corrections
over `dc43771`. It verified main equal to origin/main at the revision
above. Clean acceptance there passed whitespace, strict C++17 Release
configure and build, 50/50 tests, the LAN9253 budget example (592 B and
640 B used), eligibility, reports, repository integrity and 17 repository
tests.

Two fresh parallel read-only reviews found no software blocker. Verified
the 32 cached PDFs and rechecked the corrected paths against the cited
Microchip pages for both banks. Confirmed the MODE refusals, restoration
of 0x0100 and 0x3100, and the changed-filter failure without a second
trigger. The independent wire counts agree with the phase b traces.
The fault loop covers 61 launch positions per part plus four HW_CFG
path positions on each of 53 and 54. Seven injections per position
give 1,337 cases.

Reran all eight focused suites in each of the five configurations,
including both trapping UBSan builds. All passed. GNU nm confirmed
that only the enabled Release archives export startMaintenance.
The inventory self-test passed all 21 rejection cases. Rechecked all
74 inputs in each phase c extraction, comparing the repacked component
manifest as parsed YAML. Reran standalone clients, both CMake consumer
modes, enabled vectors and the native PlatformIO example. Verified the
existing ESP32-S3 component symbol, option, ELF, map and binary without
a target rebuild.

Closure changes only the ledger, index and this report. Recheck the
two KB 000014918 images before release. Bench 75 retains link transitions,
loop traffic, BUSY visibility, core rewrites, fault measurements and
physical restoration. Hosted CI is deferred. No Clang, ASan, Arduino
rebuild, hardware, interoperability or conformance evidence in this phase.
