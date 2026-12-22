# Prompt 3 — Record every chip register and function in one inventory

Status: COMPLETE
Revision: 394ccb9363d28eecef93183ee746f30b919507ef
Output: chip-inventory
Checks: PASS

## Evidence

Inspected the clean AgentCore base on main, matching the local origin/main
tracking reference. The prerequisite [profile audit](prompt_1.md) and
[discovery](prompt_2.md) reports still apply to the unmodified public headers,
driver, package inputs and tests. The tested working diff adds
[chip-inventory.json](../reference/chip-inventory.json) and
[check_inventory.py](../../scripts/check_inventory.py), links the inventory from
the source index and coverage map, and calls the checker from
[check_repository.py](../../scripts/check_repository.py). There are no driver,
package or toolchain changes.

Transcribed the detailed register bit tables from the local pinned primary PDFs
before reconciling the [header](../../include/LAN925x/Registers.h). Used
DS00001909A (LAN9252), DS00003421B (LAN9253) and DS00003422B (LAN9254), including
the table maps and detailed register pages, PHY/MMD tables, indexed host bus
registers, configuration, pin and interface chapters. The offline reference
verification passed for all 32 cached PDFs. No PDF, extracted text or image is
included in the change.

The inventory contains 304 distinct rows (19 system, 130 core, 2 RAM,
22 PHY, 45 MMD, 86 pin/interface/function), with model variants inside each row.
The core map and RAM rows use byte addresses, PHY and MMD use register indices,
and indexed HBI and functions have qualified symbolic addresses. A bank uses
width, count and stride, with individual port rows when port applicability
differs. The core/DIGIO input and process RAM overlap is mode-dependent.
All 122 selectors from the current header are linked to their source rows and
the existing metadata test `register_catalog`. A populated selector test is
evidence of address and metadata behavior only. The other test-name lists are
open assignments for the owning prompts.

### Independent table counts

Two independent reviewers counted the address-bearing table lines and checked
the detailed bit tables. Counts use one row per printed register or bank,
including reserved ranges and structural map headers. The checker validates
normalized per-part row counts against these independently obtained numbers.

| Table | LAN9252 | LAN9253 | LAN9254 |
| --- | ---: | ---: | ---: |
| System 5-1, pp. 34/42/42 | 19 | 19 | 19 |
| Compatibility CSR/PRAM, pp. 214/284/305 (subset of system) | 8 | 8 | 8 |
| Core map, pp. 223–226/293–296/314–317 | 121 | 121 | 121 |
| Normalized core map including RAM | 130 | 130 | 130 |
| PHY map, pp. 142–143/204–205/225–226 | 22 | 22 | 22 |
| MMD map, pp. 175–176/235–236/256–257 | 25 | 39 | 39 |
| Expanded MMD addresses | 25 | 45 | 45 |
| Indexed HBI map, pp. 82/71/71–72 | 8 | 8 | 8 |
| PDI SELECT table, pp. 296/368/390 | 8 | 16 | 20 |

Core normalization subtracts the three FMMU, SyncManager and DC containers and
adds twelve explicit port members from four banks. Core detail sections cover
the FMMU/SyncManager subregisters with 3/4 instances on LAN9252 and 8/8 on
LAN9253/54. The latter maps have stale FMMU[2:0] and SyncManager[3:0] labels;
the listed ranges, sizes and detailed base address tables establish 8/8.
Compatibility CSR/PRAM entries are the same eight system rows and have no
direct-map alias on 53/54. The 53/54 SQI threshold line expands to seven
registers, hence six additional MMD entries. HBI FIFO bypass is one
bidirectional register window. The independent counts reconcile with all
three variant populations.

### Random PDF review

The core reviewer used seed 925, selecting ten table addresses per part and
resolving container selections to the first register. Verified PDI rights,
reset values and detailed source pages against the original PDFs, including
footnotes. All 30 reviewed rows matched the inventory after adjustments
recorded below.

| Part | Core address and detail page |
| --- | --- |
| LAN9252 | 0021 p233, 0006 p228, 09B0 p289, 0308 p255, 09F0 p291, 0502 pp261–262, 0008 p230, 0F00 p292, 0310 p257, 0120 p239 |
| LAN9253 | 0930 p351, 0031 p303, 0021 p302, 0928 p350, 0510 pp335–336, 0008 p300, 0514 p337, 0600 p339, 0935 p352, 098E p356 |
| LAN9254 | 09F8 p384, 0800 p365, 0200 p343, 0932 p373, 0000 p318, 0204 p343, 09C0 p383, 0030 p323, 09A4 p379, 0420 p351 |

The system/PHY/MMD reviewer used seed 9253 for a separate ten rows per part
and compared findings with the inventory. All sampled rights, resets and pages
matched. Examples include conditional PHY autonegotiation reset, write FIFO
available-space default, wake mask NASR retention, latched PHY interrupts and
SQI threshold defaults.

| Part | System/PHY/MMD sample and detail page |
| --- | --- |
| LAN9252 | PHY17 p161, MMD3:32866 p185, PHY5 pp152–153, PHY28 p169, MMD3:32804 p182, MMD3:32807 p183, MMD30:14 p194, MMD3:32867 p186, system RD_CMD p220, INT_STS pp59–60 |
| LAN9253 | MMD3:32802 p245, PMT_CTRL pp56–58, PHY13 p219, MMD3:32786 p244, WR_ADDR p291, PHY5 pp214–215, MMD3:32785 p243, MMD3:32808 p246, PHY0 pp206–207, PHY17 p223 |
| LAN9254 | GPT_CFG p395, MMD3:6 p260, MMD30:24 p281, PMT_CTRL pp56–58, HW_CFG pp399–400, MMD30:21 p279, MMD30:14 p276, MMD3:32803 p266, WR_CMD p313, FREE_RUN p396 |

Reviewed the complete core map images and the field tables. Adjusted the
inventory after review: recorded protection ranges per model, MII write-enable
retirement and EEPROM busy acknowledgement, SYNC acknowledgement-mode
conditions, latch timestamp default width, lost-link counter conditions, PHY
reserved write patterns and NASR footnote pages. SQI normal READ is refused
because it is absent from the SQI instruction tables. EEE wake-error count
clears on read and saturates.

### Header reconciliation and documented gaps

All current system selectors resolve to the 19 documented host register rows;
the direct aliases apply only to the eleven shared system registers. Core and
PHY selectors' addresses and widths match the detailed tables. The current
header is a limited typed catalog. The inventory assigns missing selectors and
functional operations to their future prompts. Specifically:

- Core 0x0020/21, 0x0030/31, 0x0040, 0x0108, 0x0144/45, 0x0F00,
  0x0F10, 0x0F18 and RAM/digital input are absent from the typed catalog.
  Network-owned operations are observations/refusals and reserved addresses
  remain excluded. Prompt 12 owns general field classification; prompts
  13, 14, 17, 32 and 42 own corresponding operations.
- 0x0150 exists on LAN9252 for digital I/O; absence in the SPI selector
  is deliberate. 0x030E and 0x0139 on LAN9252 are reserved; the header's
  LAN9252 refusals agree. The 53/54 PDI error code is mode-dependent and
  clears on a network write to the PDI error counter. Port 3 is unused.
- 0x0910 is a logical 64-bit time read. Only 53/54 permit a PDI write,
  to the low 32 bits for LATCH0 comparison (pp. 349/371). The header gives
  the logical width and hazard, not a permitted write span. Prompt 44 must
  enforce that restriction. EEPROM data likewise has only 16 writable low
  bits despite the 4/8-byte logical read width (prompt 43).
- PHY31 has `WriteEffect::Fields` in the header although its functional
  fields are RO. The fixed reserved write pattern is 0x0040; PHY28 also
  has a mandatory 0x0800 reserved pattern. Prompt 30 must expose observations
  and preserve these restrictions. PHY ID fields are explicitly writable
  in the data sheets, matching the header. PHY26 wraps and is cleared by
  reset, consistent with the header. PHY6 prose says R/W, while the actual
  field types are RO or RO/LH; preserve the field rights and latch effect.
- LAN9252 ASIC configuration p244 lists overlapping reserved bits 14:6
  and named bit 7. Preserve the disputed bits. The 53/54 PHY address
  register 0x0512 lists reserved 6:5 with a three-bit default and omits
  bit 7. The inventory treats bit 7 as undocumented. The 0x0420 watchdog
  footnote references the PDI watchdog time while describing PD watchdog
  disable. Relevant operation owners must use the named register and check
  the discrepancy. These are source-table ambiguities.
- The 53/54 process RAM table describes 8 KiB but has contradictory 4 KiB
  wording and compatible FIFO bounds. Keep the conservative D12 limit
  and record upper compatibility access as option/evidence gap (17/68).
  LAN9254 widens digital output/input to 32 bits; LAN9252/53 use 16.
- SQI preparation references PHY_TSTCNTL outside the PHY map and gives no
  PHY_TSTWRITE address. The functional text names PHY_DCQ_CFG for capture,
  but the register table names PHY_DCQ_CTL. Prompts 47/75 own these source
  and bench gaps. MMD 7:60 is conditional R/W by note 25; EEE is disabled
  by default and not used by EtherCAT. The source prose and table
  documentation of vendor MMD 30 is retained by its explicit device address.
- PHY address rewrite has a silicon R/W type but is refused because it can
  sever ESC management access (29). External PHY management requires a
  declared 3-port board and mapped external PHY address. All PDI values
  are explicitly enumerated per part with HBI indexing and direct-map
  applicability. Digital I/O configuration and pin sharing remain board and
  network functions. SETCFG, EQIO, RSTQIO, IRQ clock output, energy-detect
  and general PHY power-down, EEE and DCQ all have explicit owners.

### Local verification

- PASS `python scripts/fetch_references.py --verify` (32 cached PDFs).
- PASS `python scripts/check_inventory.py --self-test` (304 rows, 122
  selectors; missing row, unknown prompt, duplicate address, omitted source
  page and omitted existing selector all rejected).
- PASS GCC 15.1.0 C++17 Release configure and build with
  `LAN925X_BUILD_TESTS=ON` and `LAN925X_BUILD_EXAMPLES=ON`;
  all public headers compiled in isolation.
- PASS `ctest --test-dir build-inventory/host --output-on-failure --no-tests=error`
  (5/5, including register_catalog) and native budget example (592 and 640
  bytes used).
- PASS `python scripts/check_repository.py`,
  `python tests/test_repository.py` (11 tests),
  `python scripts/check_promptset.py`, and `git diff --check`.

No physical access, programming, flashing or measurement was performed.
All physical effect claims and the noted source conflicts remain
bench-unverified, with owning software and bench prompts. No package inputs
or driver code changed; the prior package/build evidence applies to unchanged
scopes. Hosted CI deferred (unverified for the working diff): hosted GCC/Clang,
sanitizer, PlatformIO/CMake package consumers and ESP32-S3 component build.
Required merge/release checks remain in place. AgentCore owns Git mutations;
the changes remain in the worktree.
