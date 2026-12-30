# Prompt 43 — Write one EEPROM word and request a reload

Status: COMPLETE
Revision: c6ef0883def04da95f907affd0b69445022a47c6
Output: eeprom-maintenance
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the phase b base
`91ad0e7a093c926e204edba17a88350eb4b8bd28`.
Eligibility selected [43](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/43_eeprom-maintenance.md) after
42 completed prompts. Checked [recovery](prompt_14.md), the
[external read](prompt_28.md) and [standalone evidence](prompt_39.md)
against the controller, grouped CSR engine, model, inventory, tests and
package inputs. Results cover working changes on this base, using
synthetic revisions, four-wire Microchip SPI 80h and an external EEPROM.

Extended the [model](../../tests/support/ChipModel.h) first. Added
[one word write](../../src/EepromWrite.cpp) and a separate
[reload](../../src/EepromReload.cpp) behind `LAN925X_ENABLE_EEPROM_WRITE`.
The [stepped API](../architecture.md#external-eeprom-maintenance)
and both operations default to off. The source list and both export
manifests include the two files and [shared field and size checks](../../src/EepromAccess.h).
Updated support, verification, change log, register notes, recovery
and the [inventory](../reference/chip-inventory.json). No fixture case
or console command can safely assume a sacrificial word, verified backup
and independent recovery from losing the active PDI. The caller retains
image, identity, authorization and restore policy.

### Source and rights review

Verified all 32 cached PDFs. Compared the [hardware guidance](../hardware.md#eeprom-and-initial-configuration)
and [reload regression](../reference/issue-review.md#changes-verified-in-upstream-history)
with the following [Microchip editions](../reference/README.md).

| Evidence | LAN9252 DS00001909A | LAN9253 DS00003421B | LAN9254 DS00003422B |
| --- | --- | --- | --- |
| SPI and serial EEPROM pins, PDI | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| CSR flows and alignment note 4 | 209–210 figs. 12-10/11, 218 | 277–278 figs. 11-12/13, 288 | 298–299 figs. 11-12/13, 309 |
| Assignment, access, commands, address, data | 260–263 §§12.14.47–51 | 331–334 §§11.16.48–52 | 353–356 §§11.16.48–52 |
| Alias, enhanced link and ASIC | 231, 243–244 | 301, 312–313 | 322, 333–334 |
| MI register and MI link chapter | 265, 204 | 336, 272 | 358, 293 |

All three list READ 001, WRITE 010 and RELOAD 100. Reject reserved 011.
Check 0500 assignment with force clear, take 0501 and verify both owner
bits before use. Retain the read path's conservative interpretation of
LAN9252's disputed access labels (52 note 19, 53/54 note 22). Notes
21 and 24 respectively describe busy acknowledgement for emulation.
Idle external commands may be ignored. Refuse historical errors and
require matching busy followed by clean idle for every command, even
for the verification READ where stale DATA could match. Write enable
is PDI read-only and can expire at frame start (52 note 24, 53/54 note
28). Stage only the low two bytes at 0508. For final word 3FFFFh,
read from 3FFFEh on 52 or 3FFFCh on 53/54 to fit the 4 or 8 byte
window. Address the WRITE at 3FFFFh on every part.

Two independent read-only reviews ran in parallel. The rights review
caught a model discrepancy between ASIC 0143 bit 7 and MI 0510 bit 2.
Confirmed against the register pages above, corrected the model and
tested retention in both directions alongside ERRLED on 53/54.
Manual reload leaves alias and enhanced link settings alone. The MI
chapter also mentions other resets. Use the register notes' conservative
first load after power-on and check again after a cold start.
A successful manual reload closes access until a fresh startup.

The independent vector review confirmed a single possible change per
operation. With two EEPROM polls and one CSR poll, exchange 131 of 212
launches WRITE and 35 of 60 launches RELOAD. A lost launch can leave
`csrCommandOutstanding`, `eepromClaimUnresolved`,
`eepromCommandOutstanding` and `writePossiblyCommitted` together.
Restore CS and ownership first on `busNotReleased`. Resolve CSR, confirm
EEPROM idle and ownership with the master, then verify the word and
configuration independently. Reset externally and advance generation
if unresolved. No retained transfer, FIFO, buffer or MII obligations.
Only polls repeat. A timeout after WRITE busy allows simulated completion
without any further exchange. After external recovery a fresh request
with the former expected word stops at comparison. No replay.

### Focused checks on the working changes

- [Maintenance tests](../../tests/test_eeprom_maintenance.cpp) and
  [model refusals](../../tests/test_chip_model.cpp) cover exact MOSI,
  CS, RX, all other image bytes, enable loss before and after the last
  check, wrong old value, protection, ignored commands, lost acknowledge,
  failed verification, cleanup, abandonment and two controllers.
  Checked 20, 40 and 80 MHz and 64, 1024, 2048 and 262144 words.
  Seven faults at every exchange of both paths across three parts give
  5,712 cases including refused CS, short, lost and late replies, reset,
  failed release and combined native and cleanup errors.
- At 40 MHz a frozen clock rejects exactly 327/357 microseconds for
  WRITE and 93/101 for RELOAD on 52 versus 53/54. One more tick passes.
  At 65535 EEPROM polls the largest admitted CSR bounds are 2423 and
  7277. The next values fail silently. Five polls per EEPROM command
  and three per CSR used all 372 or 108 exchanges.
- Strict GCC 15.1 C++17 Release with just maintenance enabled and
  Debug with trapping UBSan and libstdc++ assertions with all options
  off and on passed isolated headers and 5/5 focused suites each.
  Ran eeprom_maintenance, eeprom_read, reset_recovery, chip_model and
  config_area. Disabled maintenance checks API absence. Inventory
  self-test passed 309 rows, 132 selectors and 21 rejection cases.
  Kept the inventory's fixed citation counts and documented the full
  page ranges here.
- Corrected export ordering after the first pack check. Both fresh
  67-file extractions passed header, standalone client, CMake target
  and direct source checks. The PlatformIO native 1.2.1 consumer ran.
  Both extracted libraries passed the enabled maintenance suite at
  O3 with trapping UBSan. GNU nm found neither operation in either
  default archive and both in the enabled build. All three Release
  archive audits found only abort imported and no writable objects.
- Verified ESP-IDF 6.1.1 at the workflow pin `051e4c4e`. Activation
  could not find esp-clangd. Used the installed side-by-side helper,
  process-local SDK paths and version, SDK Python and Xtensa GCC 15.2.
  Built the extracted ESP32-S3 consumer with maintenance enabled.
  Checked compiler definitions, both component symbols, ELF and binary.
  This is compile evidence only.

### Phase c independent review

The wrapper verified main equal to origin/main at the phase c base
`7498fef8d63c8c6cb306a59ff2ca44063fcb41f0`.
The phase b edit receipt on `91ad0e7` passed both inventory checks,
whitespace, native configure and build, 47 tests, eligibility, reports,
repository integrity and the repository tests. Reviewed the full
24-file change against the three producer contracts and the
[operation result](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/4_operation-result.md) requirements.
Two fresh parallel read-only reviews covered sources and rights and
independently derived test vectors. Reverified all 32 cached PDFs and
checked the tables and notes above. All parts share the three command
codes, two-byte write and first-load exceptions. The read window is
four bytes on LAN9252 and eight on LAN9253/54.
The disputed PDI rights and fixture restrictions still apply.

Reproduced both recovery issues on all three simulated parts before
changing the [driver](../../src/EepromWrite.cpp) and
[result](../../include/LAN925x/Controller.h).

- After a successful reload the old generation still permitted startup.
  At the first possible RELOAD launch the driver now revokes that
  generation using the existing discovery guard. The [tests](../../tests/test_eeprom_maintenance.cpp)
  cover success, abandonment, a lost reply and a confirmed refusal before
  CS at exchange 35. A possible launch blocks startup without CS until
  generation advances. A confirmed refusal leaves the generation usable
  after independent recovery. Updated the [caller contract](../architecture.md#external-eeprom-maintenance)
  and [migration note](../../CHANGELOG.md).
- A comparison at exchange 76 observed 0034h instead of 1234h. A refusal
  at 77 returned only TransferError. The result now retains the original
  `refusal` during cleanup and as the final primary code. A separate
  `releaseFailure` preserves the secondary code alongside transport
  details. Injected pre-CS refusals at all 16 cleanup exchanges after
  a wrong old value, failed verification or missing acknowledgement on
  WRITE or RELOAD. All 192 cases retained both outcomes and the unresolved
  claim. No second change occurred.
- Replaced the reload vectors' filler and reserved bits with four
  synthetic 80h configurations. Checked CRC bytes 68h, EEh, 36h and B0h
  independently and decoded each with the optional configuration codec.
  Only 53/54 enable ERRLED. Alias and both link settings stayed unchanged.

### Phase c checks on the correction

- GCC 15.1 strict C++17 Release with maintenance alone and Debug trapping
  UBSan with libstdc++ assertions, all options off and on, each passed
  isolated headers and 6/6 suites. Ran the five phase b suites plus
  compatibility_startup. The inventory self-test passed 309 rows,
  132 selectors and 21 rejection cases.
- Both fresh 67-file exports passed the standalone clients and CMake
  target and source consumers. GNU nm confirmed both entry points absent
  from the default archives and present in enabled Release. All three
  archives imported only abort and had no writable objects. Repacked
  after the migration note. Only the changelog differed per package.
  The managed PlatformIO native 1.2.1 consumer ran the 112-byte example.
  Both final exports passed the enabled maintenance suite at O3 with
  trapping UBSan.
- Per export, temporary model tests at 20, 30, 30.000001, 40 and 80 MHz
  passed 4,080 deadline checks at dispatch boundaries and 480 unknown
  progress cases at WRITE and RELOAD launch. Only seven clocked bytes
  launched the change, with no replay even on failed CS release.
  Another 960 cleanup faults combined a prior refusal with late return,
  reset, lost reply or native and CS errors. A reset after one byte
  reports a short transfer and generation change together. Corrected
  the temporary expectation and checked full-frame reset separately.
- Verified ESP-IDF 6.1.1 at `051e4c4e`. Launcher activation again failed
  to find esp-clangd. The installed SDK Python and process-local paths
  built the extracted ESP32-S3 consumer. Verified enabled compiler
  definitions, both Xtensa component symbols, ELF and binary.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the accepted
revision above. The edit receipt on `7498fef` passed both inventory
checks, 47 native suites and repository checks. Clean acceptance on
`c6ef088` passed whitespace, strict C++17 Release configure and build
with all options and console maintenance off, 47/47 native suites,
the budget example, eligibility, reports, repository integrity and
17 repository tests. The two LAN9253 layouts used 592 and 640 bytes
with four SyncManagers.

Two fresh parallel read-only reviews covered sources and rights and
independently derived vectors for the 24-file change from `91ad0e7`.
Neither found a blocker. Reverified 32 cached PDFs and rechecked the
EEPROM tables, command notes and first-load exceptions cited above.
Confirmed a single possible WRITE or RELOAD per operation. The old
generation stays revoked after a possible reload, and a failed release
preserves the original refusal.

- Isolated headers and all six phase c suites passed again in enabled
  Release and both trapping UBSan configurations. The inventory self-test
  passed 309 rows, 132 selectors and 21 rejection cases.
- All 67 files in each fresh extraction matched the final phase c
  package byte for byte. Reran the standalone clients, both CMake
  consumer modes and the managed PlatformIO native example. GNU nm
  found neither maintenance operation in the accepted default archive
  or either default package archive. Enabled Release contained both.
  All four host archives imported only abort and had no writable objects.
- Rebuilt the enabled maintenance suite with O3 and trapping UBSan
  against each fresh export. Both passed the registered vectors and
  the phase c deadline, unknown progress and combined fault tests.
  In 768 additional model cases per export, wrote 0000h, FFFFh, 55AAh
  and AA55h at every word of a 64-word EEPROM on all three parts.
  Each changed only the requested word. Losing the reply at each
  exchange from 35 through 60 gave 78 reload cases per export. Probe
  and startup issued no CS with the old generation. Startup passed
  after independent recovery and generation advance without replay.
- Rechecked the pinned ESP-IDF revision, ESP32-S3 build log, compiler
  definitions, both component symbols, ELF and binary. Reused the
  phase c build without running firmware. Only the changelog differed
  between that extraction and the accepted package.

Only the ledger, index and this report changed at closure.
Hosted CI deferred. No local Clang or ASan run, hardware access, programming,
interoperability or conformance evidence. Confirm
actual PDI command rights, enable timing, busy visibility and independent
readback under [bench 76](../prompts/94_case-76-eeprom-capture.md).
