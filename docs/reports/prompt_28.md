# Prompt 28 — Claim and read an external EEPROM window

Status: COMPLETE
Revision: 6042cdba3db4179bdaed930caebeead8fd2a2c4a
Output: eeprom-read
Checks: PASS

## Evidence

### Phase b delivery

Phase b started on main at `177b0527bb89e901e1e8c20ca0f7d02f93fdd4b1`,
matching origin/main.
Eligibility selected [28](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/28_eeprom-read.md) with 27 complete.
Checked the [prompt 13 producer](prompt_13.md), startup declaration,
field ownership, grouped CSR engine, model, tests and package inputs.
Results here cover working changes on this base for four-wire Microchip
SPI 0x80 with an external EEPROM and synthetic revisions on all three parts.

- Extended [ChipModel](../../tests/support/ChipModel.h) first. It models
  the two owner bits independently, supports delayed reads from a byte
  image and can ignore a claim, READ or release. The [port tests](../../tests/test_chip_model.cpp)
  distinguish the silicon assignment notes from the stricter driver.
- Added [Controller::EepromRead](../../src/EepromRead.cpp) and
  [result types](../../include/LAN925x/Controller.h). The stepped
  sequence uses the existing checked CSR group and a single deadline.
  It preserves the DL and initial EEPROM words, verifies claim, word
  address and completion, and publishes bytes only after release readback.
  No write to assignment or EEPROM data, write enable, reload, error
  clear, emulation service or change to startup.
- Added the source to CMake and both package manifests. Updated all five
  [inventory rows](../reference/chip-inventory.json), the
  [API and recovery rules](../architecture.md#external-eeprom-read),
  [register notes](../reference/registers.md#external-eeprom-status),
  support, verification, README and change log.

### Primary evidence and independent reviews

Verified the 32 cached PDFs offline and checked these
[Microchip editions](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI and serial EEPROM pins, PDI | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| CSR flows, alignment note 4 | 209–210 figs. 12-10/11, 218 | 277–278 figs. 11-12/13, 288 | 298–299 figs. 11-12/13, 309 |
| DL bit 0 | 239 | 308 | 329 |
| Assignment, command, address and data | 260–263 §§12.14.47–51 | 331–334 §§11.16.48–52 | 353–356 §§11.16.48–52 |

For 0501 writes require assignment with force clear (52 note 19,
53/54 note 22). Require both assignment and a read-back claim to use
the interface. The 52 table gives different access bit labels. Use
take/release as on 53/54. Command bits 10–8 have conditional PDI rights
with notes about emulation (52 note 21, 53/54 note 24). Follow the
assignment notes for external READ only. Reject historical errors before
launch because commands can clear errors or be ignored (52 notes 20/22,
53/54 notes 23/25). Require observed busy with command 001 followed by
clean idle. Missing the busy interval can reject a fast successful read.
This avoids returning stale DATA when the chip ignores the command.
Verify rights, timing and contents against an external reader under
[bench 72](../prompts/94_case-72-services-capture.md).

Two fresh parallel read-only reviews covered source rights and
independent vectors. Confirmed and corrected a possible 16-bit unsigned
wrap in both poll sums before division. A simulated load held DL bit 0
low and previously hid the initial status. Now sample the pair before
refusing. Added regression checks for both observations, large independent
limits and the actual claim after delayed CSR completion.

- The last legal start in a 4 Mbit device is word `3FFFE` for 52 or
  `3FFFC` for 53/54. Stage that address unchanged at 0504. Compare
  two or four remaining words by subtraction before any traffic.
- Two EEPROM observations and one poll per CSR cost 92 CS sessions on
  52 and 96 on 53/54. Exchange 55 launches READ via
  `02 03 04 02 05 02 80`. A late launch can leave
  `writePossiblyCommitted`, `csrCommandOutstanding`,
  `eepromCommandOutstanding` and `eepromClaimUnresolved` together.
  A completed CSR alone does not clear either EEPROM obligation.
  A six-byte release launch at exchange 87 or 91 leaves the model
  claimed. A full launch with lost reply can clear the claim. Both
  withhold data and require ownership reconciliation.
- Restore CS and exclusive control first on `busNotReleased`. Resolve
  the CSR, confirm EEPROM idle and coordinate ownership with the master.
  Discard partial data. No automatic replay. If unresolved, reset
  externally, advance generation and revalidate. No retained transfer,
  active FIFO or buffer obligations arise.

### Phase b checks

- [eeprom_read](../../tests/test_eeprom.cpp) verifies exact MOSI, CS,
  RX and effects at 20, 40 and 80 MHz, both density ranges, crossings,
  wrong algorithm and window, emulation, assignment changes, loading,
  errors, ignored and stuck commands, release verification, abandonment,
  reset and two controllers. Seven fault types at each exchange cover
  1,988 cases. The initial recovery test allowed one host poll after
  external reset. Reproduced a zero first BYTE_TEST before the required
  CS rise. Allowed two host polls in the test and reran both settings.
- GCC 15.1 strict C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 30 suites with
  features OFF and ON. Checked cache and compiler definitions. Inventory
  self-test passed 309 rows, 132 selectors and 11 rejection cases.
- Repacked after the corrections. Verified 54 files in each PlatformIO
  6.2.0 and 6.1.19 extraction and the ESP-IDF component. Both native
  1.2.1 clients and both CMake modes passed. Verified target linkage
  and direct source compilation in the respective build logs.
- Across all three extractions and both feature settings, six optimized
  NDEBUG UBSan runs each passed the registered EEPROM suite, 6,240
  additional reads at 20, 30, 30.000001, 40 and 80 MHz across 13
  densities and six maximum-limit cases. A frozen clock reached 65,535
  EEPROM polls on each part for both final completion and exhaustion.
- ESP-IDF 6.1.1 at `051e4c4e` matched the workflow pin. Activation
  failed to locate esp-clangd. Used the side-by-side environment helper,
  process-local tool paths, SDK Python and Xtensa GCC 15.2. Packaged
  consumer, offline bring-up and compile-only declared ESP32-S3 builds
  passed. Verified all 23 component objects, ELF and binary per build.

### Phase c independent review and fixes

Phase c started on main at `cc223bb99fc64e7c480d94395e018a5d63603fb2`,
matching origin/main.
The native receipt on the phase b working tree passed both inventory
checks, whitespace, Release configure and build, all 30 suites, eligibility,
reports, repository integrity and 13 repository tests. That receipt
predates the corrections below.

Two fresh parallel read-only reviews covered source rights and independent
vectors. Reviewed the full change from the phase b base through the
dispatch revision against prompt 28 and the checked CSR contract.
Verified all 32 cached PDFs offline and checked the pin tables, PDI,
CSR figures, alignment, DL and EEPROM pages cited above.

- The 10-bit and 18-bit fields count words. In a 4 Mbit image the
  final windows span bytes `7FFFC–7FFFF` on 52 and `7FFF8–7FFFF` on
  53/54. Only the model doubles the word offset to index bytes.
- Recorded the disputed LAN9252 claim semantics and the idle READ
  right on each part in the [inventory](../reference/chip-inventory.json).
  Added an idle, assigned DATA write refusal to
  [chip_model](../../tests/test_chip_model.cpp) so BUSY cannot mask
  the model's exclusion of provisioning. Actual command acceptance,
  observable busy time and contents still need bench 72.
- [EepromRead](../../src/EepromRead.cpp) dropped the time for the
  second status read when entering the first poll. After the READ
  write completes at exchange 56, success still requires eight CSR
  reads on 52 or nine on 53/54, plus one release write. At 40 MHz
  that costs 278 or 338 bytes, rounded up to 56 or 68 microseconds.
  At exactly that remaining time the old build issued exchanges
  57–60 before reporting `Deadline`. Reproduced on all three models.
  The driver now reserves time for idle until it sees READ busy. The new
  [pollBudget test](../../tests/test_eeprom.cpp) stops before exchange
  57 with both EEPROM obligations open. One more microsecond under
  the frozen clock permits 92 or 96 exchanges and verified release.

### Phase c checks

- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no exceptions or RTTI passed isolated headers and all 30 suites with
  features OFF and ON. Inventory self-test passed 309 rows, 132 selectors
  and 11 rejection cases.
- Repacked with PlatformIO 6.2.0 and 6.1.19 and ESP-IDF. All 54 inputs
  matched each extraction, comparing the component manifest as YAML.
  Both native 1.2.1 consumers and both CMake modes passed.
- Six optimized NDEBUG UBSan runs across those extractions and both
  feature settings each passed the EEPROM suite, the 6,240 reads and
  six limit cases above. Additional temporary model tests per run
  covered five clock rates and all three parts.
  - 1,420 pauses checked the exclusive deadline at every dispatch
    boundary of the shortest successful sequence and one tick beyond
    its minimum wire budget.
  - 960 cases reported unknown progress after zero through seven
    clocked bytes of claim, address, READ or release launch, with and
    without failed CS release. Only seven bytes launched. The driver
    retained the possible effect, open CSR and claim, and the command
    obligation on a lost READ launch. No replay or data publication.
  - 60 losses of the access bit before address, command, data or
    release stopped the operation without releasing another claim.
- The pinned ESP-IDF 6.1.1 launcher again failed to find esp-clangd.
  Verified SDK HEAD against the workflow and used the side-by-side
  helper, SDK Python, process-local paths and Xtensa GCC 15.2.
  ESP32-S3 consumer, offline and declared compile-only builds passed.
  Verified all 23 component objects and the ELF and binary per build.

### Phase d acceptance

The wrapper passed both inventory checks and all 30 Release suites on
the correction. It verified clean main equal to origin/main at the
accepted revision above. The acceptance receipt for that revision passed
whitespace, strict C++17 Release configure and build, all 30 suites,
the LAN9253 budget example (592 B and 640 B used), eligibility, reports,
repository integrity and all 13 repository tests.

Two fresh parallel read-only reviews of the full change from `177b0527`
found no blocker. Reverified 32 cached PDFs and checked the three EEPROM
tables and footnotes above. Confirmed the word limits, assignment checks,
READ busy requirement, corrected time reservation and unresolved claim
after a late launch. The inventory self-test passed 309 rows, 132 selectors
and 11 rejection cases.

- Reran `eeprom_read`, `chip_model`, `csr_write`, `reset_recovery` and
  `compatibility_startup` in both phase c Debug UBSan builds. All passed.
  At 65,535 EEPROM polls, 7,276 CSR polls fit the wire counter bound.
  The next value failed before any clock sample or CS. All 30 boundary
  cases passed across three parts and five SPI rates.
- Reverified 54 files per extraction and reran both PlatformIO clients
  and both CMake modes. Rechecked the SDK pin, application inputs, board
  selection, 23 component objects, ELF and binary per ESP32-S3 build.
- Rebuilt all six optimized UBSan runs against the verified extractions.
  Each passed the phase c vectors and 3,840 additional cleanup faults.
  After an ignored READ, immediate completion or either command error,
  the model injected a refusal, late return, failed CS release or lost
  reply at each of 16 cleanup exchanges. Both status words survived. No DATA
  read or replay occurred. The claim stayed unresolved even when the
  model had released it and only the readback failed.

Closure changes only the ledger, index and this report. Eligibility selects
[29](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/29_mii-management.md) next. Physical rights, timing and
contents remain for [bench 72](../prompts/94_case-72-services-capture.md).
Hosted CI deferred. No local Clang or ASan run, hardware access,
interoperability or conformance evidence.
