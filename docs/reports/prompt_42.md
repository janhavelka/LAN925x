# Prompt 42 — Encode and check the ESC configuration area for every PDI

Status: PARTIAL
Revision: 8e761952cb0906171887dbe14395271a21e783ea
Output: config-area
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [42](../prompts/42_config-area.md) after 41 completed.
Checked [startup](prompt_8.md) against the PDI names, validation recipe and
its tests, and [standalone evidence](prompt_39.md) against the inventory,
archive and package checks. Results cover the working changes on that base.

The off-by-default [API](../../include/LAN925x/ConfigArea.h) and
[implementation](../../src/ConfigArea.cpp) encode, decode and compare
exactly eight little-endian words for one device and PDI. The module
shares the startup PDI matrix. The existing `SyncDrive` enum moved to
Registers.h with unchanged values and remains available through Controller.h.
CMake, the source snapshot, umbrella header and both manifests export the
option or its inputs. No existing caller needs to change.

The [field audit and pin map](../config-area.md) cross-check the original
Microchip DS00001909A table 12-3 and DS00003421B / DS00003422B table 11-4
against 0140–0145, 0150–0153, 0982, 0012 and 0510, digital timing and the
package tables. All 32 cached PDFs passed verification. Key decisions follow.

- Preserve and report 0141 bits 3 and 2 as unloaded. Reject reserved bits,
  the digital output selector 01, set directions in bidirectional mode,
  52 SPI settings at 0150, 52 HBI settings at 0152 and indexed byte-enable
  polarity. Keep defined settings separate from their effect on actual pins.
  Require zero in the unused byte above the checksum as a conservative rule.
- LAN9252 p. 244 overlaps a reserved range with ASIC bit 7. Follow the
  named field and p. 202. Frame input code zero on 52 remains ambiguous
  between p. 245 and section 12.4.3. [Bench 84](../prompts/84_digital-capture.md)
  must measure the edge and verify digital routing. For 53/54 use section
  8.4.3.1 for non-posted write timing pending [bench 81](../prompts/81_parallel-capture.md).
- All 12 owned [inventory rows](../reference/chip-inventory.json) link
  `config_area`. No new fixture or console action. A 04h image removes
  the host interface. Verification needs independent readback and an
  isolated peer. The shared console has no safe external image source
  and changing the active PDI could cut off recovery. The codec has zero
  transfers, effects, retries or open operation flags. No provisioning,
  EEPROM access, board selection, identity, file format or stack policy.

### Focused checks on the working changes

- [Public tests](../../tests/test_config_area.cpp) compared hand-built
  images in both directions for 8, 16 and 20 PDI selections respectively.
  Checked all 256 PDI bytes per part, all 256 values of 0150 per supported
  selection, individual field bits with fresh checksums, every digital pin,
  swapped bytes, changed CRCs, unchanged destinations on refusal and exact
  comparison differences. The [model](../../tests/support/ChipModel.h)
  simulated the initial 80h SPI load on all three parts including the MI
  mirror and unloaded clock bits. No CS sessions.
- A separate Python calculation formed a 112-bit big-endian integer,
  XORed FFh into its top byte, appended eight zero bits and divided over
  GF(2) by 107h. The remainders for the prompt vectors were CDh and C6h.
  It also supplied the literal CRC bytes for the 44 images. The CDh
  example sets a reserved SPI bit and passes the CRC check alone.
- Strict GCC 15.1 C++17 Release with just the codec enabled and trapping
  UBSan with libstdc++ assertions and all library options off and on
  passed 7/7 each. Suites were config_area, register_catalog, startup_recipe,
  chip_model, pin_functions, sync_pulses and latch_capture. The disabled
  config_area test checks the existing PDI matrix. The enabled runs
  exercise the codec. Standalone headers and inventory self-tests passed.
- Both fresh 64-file extractions passed target and direct source consumers,
  isolated clients and header checks. With the feature off, all 31 previous
  archive members matched the corresponding prompt 41 acceptance build
  byte for byte in each format. Checked those source inputs against HEAD.
  The extra object contributed no global symbols. Both disabled archives
  and the enabled Release archive imported only abort with no writable
  objects. The documented example passed against each extracted source
  with the feature enabled and failed to compile as expected without it.
- Managed PlatformIO native ran the 112-byte measurement consumer with a
  process-local copy of installed SCons 4.11.1. The SDK wrapper could
  not activate esp-clangd. Process-local paths to installed ESP-IDF 6.1.1
  at `051e4c4eb20346e043cdd47bc388fde75ff8af63` and Xtensa GCC 15.2.0
  allowed an enabled ESP32-S3 build. The first build exposed a duplicate
  SyncDrive. Shared the enum, repacked both formats and rebuilt successfully.
  Verified the five new functions in the component archive. Firmware
  compilation only. No global setting changes.

### Remaining work

Phase c must review the full change independently against the sources
and separate vectors. Check the wrapper edit receipt and rerun affected
checks after corrections. Phase d needs clean acceptance. Hosted CI is
deferred. No local Clang or ASan run, hardware, programming, electrical,
interoperability or conformance evidence.
