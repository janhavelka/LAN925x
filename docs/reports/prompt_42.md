# Prompt 42 — Encode and check the ESC configuration area for every PDI

Status: COMPLETE
Revision: 4b1a8f5074a23c8f24cc98ca417a637c6a37e0a0
Output: config-area
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the phase b base
`8e761952cb0906171887dbe14395271a21e783ea`.
Eligibility selected [42](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/42_config-area.md) after 41 completed.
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
  between p. 245 and section 12.4.3. [Bench 84](../prompts/94_case-84-digital-capture.md)
  must measure the edge and verify digital routing. For 53/54 use section
  8.4.3.1 for non-posted write timing pending [bench 81](../prompts/94_case-81-parallel-capture.md).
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

### Phase c review and corrections

The wrapper verified main equal to origin/main at the phase c base
`032b21683f8e12706690bd589ae9e08206eb2738`.
The phase b edit receipt on `8e76195` passed both inventory
checks, whitespace, native configure and build, 46/46 native suites,
eligibility, reports, repository integrity and 17 repository tests.

Two independent parallel read-only reviews covered sources and rights
and test vectors. Reviewed the full 19-file delivery against the prompt,
startup matrix, package inputs and the 12 inventory rows. Verified all
32 cached PDFs and compared the bit layouts, package pins and timing
notes with the primary pages in the [field audit](../config-area.md).
The vector review independently reproduced CDh, C6h and all 44 image
checksums by reducing polynomial powers. No mask or pin changes needed.

- Reproduced a compile failure when Windows headers precede the enabled
  API. Renamed the variant member to `pdiConfig` to avoid the COM
  `interface` macro. Updated the example, [migration note](../../CHANGELOG.md)
  and registered Windows regression. No change to the image format.
- Corrected the description of bidirectional drive ownership and input
  exclusion around OUTVALID after inspecting 52 figure 12-4 p. 200 and
  53/54 figure 11-4 pp. 265/286. The zero direction mask follows 52
  p. 248. Retained the ASIC bit 7 and frame edge decisions above.
  Documented the delayed HBI read timing distinction between data setup
  and the additional 20 ns in the timing table notes. Section 11.6 on
  53/54 distinguishes direct HBI effects from raw stored settings.
- Applied 0150 bit 2 to the model's SPI event output per 53 p. 166 and
  54 p. 187, section 9.2.7. Nine simulated initial loads cover 80h on
  all parts and 82h on 53/54, both event settings where available,
  unchanged MI control bits and refusal of a digital image on SPI
  wiring. No exchanges or outstanding operations.

### Phase c checks on the corrections

- The seven focused suites above passed in strict Release with only
  the codec enabled and in trapping UBSan Debug with all options on
  and off. Standalone headers and the inventory self-test passed.
- A temporary Windows-first client used a separate CRC table generated
  by polynomial division. It reproduced CDh and C6h and swept every
  word 3 value across 44 part/PDI selections plus bidirectional mode
  on each part. Of 3,080,192 cases, 525,001 round-tripped exactly and
  2,555,191 returned the expected reserved mask without changing the
  destination alias. Both unloaded bits stayed visible.
- Fresh 64-file PlatformIO and ESP-IDF extractions passed both consumer
  modes, header isolation and standalone clients. The documented example
  compiled and ran with Windows headers first against each enabled
  codec and failed as expected with it omitted. Both disabled archives
  matched all 31 previous members byte for byte and retained the same
  global symbols. Those archives and the enabled Release library imported
  only abort and had no writable objects.
- The managed PlatformIO native consumer reported the 112-byte measurement
  with process-local SCons 4.11.1. The SDK wrapper again failed to find
  esp-clangd. Using process-local paths to the installed ESP-IDF 6.1.1
  revision above and Xtensa GCC 15.2.0, rebuilt the ESP32-S3 example
  from the fresh component with the codec enabled. Confirmed all five
  API symbols in the component archive. No firmware execution.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. The phase c edit receipt on `032b216` passed both inventory
checks, whitespace, the native build and 46 suites, eligibility, reports,
repository integrity and 17 repository tests. Clean acceptance on
`4b1a8f5` passed whitespace, strict C++17 Release with options and
maintenance off, 46/46 native suites, the offline budget example,
eligibility, reports, repository integrity and 17 repository tests.
The LAN9253 layouts used 592 and 640 bytes with four SyncManagers.

Two fresh parallel read-only reviews covered sources and rights and
independent vectors across the 19-file delivery. Neither found an
acceptance defect. Reverified all 32 cached PDFs, the EEPROM tables,
PDI-specific bit definitions, pulse settings and digital timing in
the [field audit](../config-area.md). All 12 owned inventory rows
link the registered suite.

- Derived the PDI lists and DIGIO pins from the register and package
  tables, including both LAN9252 packages. A separate calculation using
  reduced powers of the CRC polynomial reproduced CDh, C6h and all
  8/16/20 hand-image checksums. Rebuilt the word 3 sweep and reproduced
  the phase c results for all 3,080,192 cases.
- All seven focused suites and standalone headers passed again with
  just the codec in Release and with all options on and off under
  trapping UBSan. Both fresh extractions passed the target and direct
  source consumers, isolated clients and Windows-first sample checks.
  Both disabled archives retained all 31 previous members byte for byte
  and the same global symbols. Managed PlatformIO native ran the
  112-byte measurement consumer.
- All 64 files in each extraction matched the corresponding phase c
  inputs byte for byte. Rechecked the pinned SDK revision, enabled
  ESP32-S3 build settings, successful build log and five component
  archive symbols. Reused that firmware build without running it.

Only the ledger, report and index changed at closure. Hosted CI remains
deferred. No local Clang or ASan run, hardware access, programming,
electrical measurements, interoperability or conformance evidence.
The LAN9252 input edge and HBI timing still need bench verification.
