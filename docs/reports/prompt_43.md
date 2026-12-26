# Prompt 43 — Write one EEPROM word and request a reload

Status: PARTIAL
Revision: 91ad0e7a093c926e204edba17a88350eb4b8bd28
Output: eeprom-maintenance
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [43](../prompts/43_eeprom-maintenance.md) after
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

Wrapper native and repository receipt, phase c independent review and
phase d acceptance remain pending. Hosted CI deferred. No Clang, ASan,
hardware access, interoperability or conformance evidence. Confirm
actual PDI command rights, enable timing, busy visibility and independent
readback under [bench 76](../prompts/76_eeprom-capture.md).
