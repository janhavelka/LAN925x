# Prompt 89 — Prepare private fixture declarations and verify the firmware build

Status: COMPLETE
Revision: 03a4162a394cb19b7577306a17dde6b481107207
Output: fixture-build
Checks: PASS

## Evidence

Reviewed `883947f` and the identical tree at `03a4162` against
`f7d9b75`. The independent checks below cover the repairs in this
worktree. The original build evidence remains under `C:/esp/build/p89`.

The [private preparation tool](../../tools/campaign_fixture.py) generates a
blank declaration for a known profile outside the checkout. It collects
the ESC pads, connector contacts and host GPIOs or adapter channels
separately. Admission checks validate the part and revision, pin use, clock, straps,
EEPROM layout and limits. Preparation produces the header, switches, blank
worksheet and unsigned authorization template from the checked declaration.
Planned actions choose build features. Separate operator authorization
and admission evidence are required for an attended run.

The [compile-only workflow](../../examples/esp_idf_bringup/README.md#private-fixture-preparation)
checks SDK and component inputs, compiled switches, the linked selector,
profile seal and application/ELF pairing. The catalogue rechecks the
private declaration and build receipt. Changes to the declaration,
including wiring and EEPROM provenance, invalidate its previous binding.

## Audit findings and corrections

The original checks accepted pad 6 for LAN9254 SYNC0, sequential pad
numbers for direct SPI and digital I/O, and a 256-tick pulse for an
acknowledgement profile. See `before.log`. The declaration now checks
fixed package functions including the SPI, HBI and digital I/O muxes,
uses both bytes of EEPROM word 2 and identifies direction and endpoint
conflicts by field. The independent review checked the pinned local
PDF hashes and the package diagrams and tables in DS00001909A pp. 11–16
(tables 3-1 and 3-2), DS00003421B and DS00003422B pp. 12–15 (table 3-1).
See the [clock and image references](../hardware.md#clock-and-capture).
The board owner must still check continuity, strap sharing, clock
routing and the full MII pin map.

The old catalogue could skip the receipt checks by taking a legacy
serial worksheet. A new [freeze](../campaign-rehearsal.md#rehearse-and-freeze)
requires a declaration for each fixture. The build checks the tools
selected by CMake and the compiler commands, including overrides and
the C++ response file. Freeze checks the catalogue's SDK configuration
and versions against the receipt. The [fixture tests](../../tests/test_campaign_fixture.py)
and [catalogue regression](../../tests/test_campaign_bundle.py) exercise
these boundaries. Existing rehearsal and replay inputs remain available.

## Local verification

The following paths are relative to `C:/esp/build/p89r`.

| Scope | Results and evidence |
| --- | --- |
| Declarations | `matrix.log` covers all 243 profiles, the prior manifest and case-file renames, the 28 SDK submodule revisions and 397 unchanged exclusions. The blank templates contain no simulated board values. Planned actions select trials while permission remains false. |
| Pinned ESP32-S3 builds | `inputs.log` checked the previous SDK inputs. ESP-IDF 6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`, Xtensa GCC 15.2.0 and GNU ld 2.45 built fresh `compat-9254-40` and `direct-9254-10` fixtures plus default, driver-absent and diagnostic controls. `digital-9254` reused the exact driver-absent image and ELF. `audit.log` covers the five new receipts, compiled feature selections, link maps and SDK comparison. |
| Negative controls | CTest rejected blank declarations, unknown silicon, conflicting pads, contacts, directions or GPIOs, mismatched EEPROM, changed switches and copied authorization. Changing connector wiring invalidated the previous seal and approval. `negative.log` records refusals on actual build files for substituted applications, ELFs and pairs, stale selectors, changed SDK settings, headers and flags, altered provenance and the wrong equipment control. |
| Catalogue and redaction | `rehearsal/campaign-bundle.json` binds 246 rehearsal/control entries and three synthetic fixtures. All 243 recipes and 24 reports matched [88](prompt_88.md), with zero physical credit. The manifest and reports passed the private label, filename and path checks in `audit.log`. The original rehearsal-only manifest remains in `C:/esp/build/p88v`. |
| Host | Rechecked the strict GCC 15.1 C++17 build settings under `p89`, rebuilt incrementally and reran all registered tests. See `host-default.xml` (70 Release), `host-all.xml` (71 Release) and `host-ubsan.xml` (71 Debug with trapping UBSan). `hosts.log` covers 867 inventory variants, both Release archive checks and the 592 B and 640 B budgets. |
| Packages | Both packers verified 93 files per fresh export. Eight extracted consumer checks passed across the two formats, both feature settings and both linked-target and direct-source modes. See `package-default.log` and `package-all.log`. The retained Arduino inputs and all 12 output hashes matched. |
| Repository | Repository integrity, all 23 repository regressions (`repository-regressions.log`), prompt metadata and whitespace checks passed. Prompt 90 is next. |

The synthetic review freeze has seal
`c1d8123754b7336c3c3f26108c3d1c8de00d36d430a37ef2f7d75a0b16d39a3f`.
Its toolchain record identifies the retained rehearsal builds. The new
receipts identify the current component and SDK inputs. Prompt 93 still
owns the integrated freeze.

Real board identity and routing, EEPROM origin, equipment and interlock
evidence, and operator authorization remain open for the attended phase.
All evidence here is from synthetic files, host checks or compile-only
builds. Hosted CI remains deferred and unverified for the host, package,
Arduino and ESP-IDF jobs, including Clang and ASan. Required merge and
release checks remain in force.
