# Prompt 8 — Define the closed startup validation recipe

Status: PARTIAL
Revision: 5b7660aad73682acfe8754acc189c27c477aec77
Output: startup-recipe
Checks: PASS

## Evidence

Phase b tested the working changes above the dispatch revision on main,
equal to origin/main at dispatch. The prompt checker selected 8. The
[profile matrix](prompt_1.md) still has five probe maps. The catalog,
capabilities header and register tests match `57cf4954`. The probe and
[operation result](prompt_4.md) headers match `0b10fc38`. The shared
`hostReadBytes` preflight checks revision, external EEPROM defaults, map,
mode and actual clock. The recipe further restricts the PDI to `0x80`.

### Phase b delivery

- [StartupRecipe.h](../../include/LAN925x/StartupRecipe.h) and
  [StartupRecipe.cpp](../../src/StartupRecipe.cpp) implement the
  [ordered checks](../reference/registers.md#offline-read-order).
  `StartupBoard` adds expectations without changing `SpiProfile`. The host
  probe checks the part and design revision. Separate core observations
  check the silicon revision and straps. `pdiName` includes the unloaded
  default and all documented PDI modes, including the 54-only demultiplexed
  choices. Only a complete ordered transcript can match.
- `next` and `observe` use no port or clock. At most 10 fixed observations
  on 52 or 11 on 53/54 plus two per allowed poll. Each busy result requires
  a fresh DL and EEPROM pair or ends at the limit. The result retains both
  words. Historical command errors and ESC device emulation are diagnostic.
  EEPROM emulation fails on an idle sample. The caller must discard stale
  observations after reset or reload. No access grant, wire effects, open
  transfer flags, EEPROM commands, image tools or application policy.
- [ChipModel.h](../../tests/support/ChipModel.h) supplies the synthetic
  Product ID and models read rights for the added fields. The
  [model tests](../../tests/test_chip_model.cpp) check literal commands
  including refused 52 SPI configuration and Product ID writes.
  The [inventory](../reference/chip-inventory.json) updates all 11 owned
  rows. HW_CFG remains with the probe. Tests reject extra Port Descriptor
  and Features observations during validation.
- The umbrella header, CMake source list and both export manifests include
  the new API. The README, changelog, part comparison, [usage example](../architecture.md#offline-startup-recipe),
  register guide and verification table distinguish offline and live checks.

### Source and rights review

Verified all 32 cached PDFs offline. Compared the fixed list with the PDI
columns and notes in the [pinned manuals](../reference/README.md).

| Check | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Strap inputs and chip mode | 26, 296 | 27–29, 368–369 | 27–29, 390–391 |
| EEPROM fields and CSR alignment note 4 | 201, 218 | 268, 288 | 289, 309 |
| Type through RAM size | 227–228 | 297–298 | 318–319 |
| DL Status including bit 0 | 238–239 | 307–308 | 328–329 |
| PDI Control, ESC and SPI configuration | 242–243 | 311–312, 314–315 | 332–333, 335–336 |
| EEPROM status and command notes | 261–262 | 332–333 | 354–355 |
| Product ID notes 40 or 44 and host ID | 292, 302 | 363, 376 | 385, 398 |

All reads are PDI-readable bytes or aligned pairs. DL event clearing is
on the ECAT side. The EEPROM command notes describe write effects.
LAN9252 has no SPI comparison at `0150`. On 53/54 EE_EMUL0 shares the
E2PSIZE pin. The mask `00EB` compares the three emulation straps, size and
chip mode. Bit 2 reports the NAND of EE_EMUL1 and EE_EMUL2 and stays
in the raw word. A separate read-only source review
agreed on these points and flagged the need for one coherent transcript.
The usage guide records that limitation.

### Phase b focused checks

- GCC 15.1 strict C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions and the workflow warnings passed all ten CTest
  suites and isolated public header compilation with all features off and on.
  The [startup_recipe suite](../../tests/test_startup_recipe.cpp) exercises
  every bit, absent and conflicting declarations, all 256 PDI bytes per
  part, both address sizes, all valid chip modes, all eight event and
  WAIT_ACK settings, truncated or extra fields, stale `2000`, busy, idle
  faults and the 65,535-poll bound.
- A synthetic LAN9252 SPI configuration area with zero sub-configuration
  failed at `0150` on a LAN9253 expecting event output. Independently
  recomputed checksum `E9` over `80` followed by thirteen zero bytes,
  cross-checking the two [reference vectors](../prompts/42_config-area.md).
  The test uses loaded fields with the checksum error bit clear. Images identical
  in every observed field require independent identification.
- A parallel independent vector review passed 2,765,440 cases under GCC
  UBSan, including each possible field value and maximum-length polling
  ending in success or exhaustion. Repeated the temporary executable with
  the same count. Neither review found a blocking issue.
- Verified 32 files per extraction. Managed PlatformIO Core 6.2.0 and
  isolated 6.1.19 ran the native 1.2.1 consumer. Both extracted CMake client
  modes passed. Optimized NDEBUG recipe tests with UBSan passed against
  both PlatformIO extractions and the ESP-IDF component. The documented
  snippet compiled and ran against the 6.1.19 extraction.
- The ESP32-S3 packaged consumer, offline app and declared compile-only
  app built against the extracted component with Xtensa GCC 15.2.0.
  Each compiled the recipe source. The SDK HEAD matched the workflow pin
  `051e4c4e`. Activation via `idf.cmd` could not locate esp-clangd.
  The same side-by-side 6.1.1 environment helper, process-local tool paths
  and SDK Python ran the build list. No installation or global change.
- Inventory self-test passed for 309 rows and 122 selectors with 11 rejected
  mutations. The prompt checker still selects 8.

The checks above cover the phase b diff. Wrapper checkpoint checks,
phase c independent review and clean phase d acceptance are outstanding.
Hosted GCC, Clang, sanitizer, package and ESP32-S3 jobs are deferred.
No local Clang or ASan run, hardware access, live startup, physical timing,
interoperability or conformance evidence.
