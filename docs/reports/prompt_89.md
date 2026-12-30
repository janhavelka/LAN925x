# Prompt 89 — Prepare private fixture declarations and verify the firmware build

Status: COMPLETE
Revision: f7d9b753f0c74d7f87767b636260a462d6be5745
Output: fixture-build
Checks: PASS

## Evidence

The [private preparation tool](../../tools/campaign_fixture.py) generates a
blank declaration for a known profile outside the checkout. It collects
the ESC pads, connector contacts and host GPIOs or adapter channels
separately. The compatibility pad checks use the package tables cited in
the [hardware guide](../hardware.md#connections-to-reserve). The existing
admission checks validate the part and revision, pin use, clock, straps,
EEPROM layout and limits. Preparation produces the header, switches, blank
worksheet and unsigned authorization template from the checked declaration.
Planned actions choose build features. Separate operator authorization
and admission evidence are required for an attended run.

The [compile-only workflow](../../examples/esp_idf_bringup/README.md#private-fixture-preparation)
checks SDK and component inputs, compiled switches, the linked selector,
profile seal and application/ELF pairing. The catalogue rechecks the
private declaration and build receipt. Changes to the declaration,
including wiring and EEPROM provenance, invalidate its previous binding.

The following paths are relative to `C:/esp/build/p89`.

| Scope | Results and evidence |
| --- | --- |
| Pinned ESP32-S3 builds | ESP-IDF 6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`, Xtensa GCC 15.2.0 and GNU ld 2.45 built the synthetic `compat-9254-40` and `direct-9254-10` fixtures plus the default, driver-absent and diagnostic controls. The `digital-9254` equipment entry reused the exact driver-absent image and ELF. The five build directories retain the logs, compiled inputs and receipts. `sdk-input-match.log` records agreement with the retained SDK configuration and across the five receipts. |
| Negative controls | CTest `campaign_fixture` rejected blank declarations, unknown silicon, conflicting pads, contacts and GPIOs, mismatched EEPROM, changed switches and copied authorization. It checked the blank worksheet and confirmed that changing connector wiring invalidated the declaration and approval. `fixture-audit-final.log` records refusal of substituted applications, ELFs and pairs, stale selectors, changed compiled feature definitions and an equipment entry using the wrong control. |
| Catalogue and redaction | The file-only freeze in `rehearsal/` verified 246 rehearsal/control entries and three synthetic fixture entries. All 243 profile recipes and 24 reports matched [88](prompt_88.md), including the exclusions and zero physical credit. The current case plan differs by the case-file renames. The audit checked that private labels, image names and workspace paths were absent from the exported manifest. The previous freeze remains in `C:/esp/build/p88v`. |
| Host and packages | Strict GCC 15.1 C++17 passed 70 default Release, 71 all-feature Release and 71 all-feature Debug trapping UBSan checks. See `host-default/results.xml`, `host-all/results.xml` and `host-ubsan/results.xml`. Standalone inventory and Release archive checks passed. Both Release budget examples reported 592 B and 640 B. Both packers verified 93 files per export. Eight extracted consumer checks passed across the two formats, both feature settings, and both linked-target and direct-source modes. See `package-default.log` and `package-all.log`. The retained Arduino inputs and all 12 output hashes matched. |
| Repository | Repository integrity, repository regressions, prompt metadata and whitespace checks passed. Prompt 90 is next. |

Real board identity and routing, EEPROM origin, equipment and interlock
evidence, and operator authorization remain open for the attended phase.
All evidence here is from synthetic files, host checks or compile-only
builds. Hosted host, package, Arduino and ESP-IDF jobs remain deferred and
unverified, including their Clang and ASan coverage. Required merge and
release checks remain in force.
