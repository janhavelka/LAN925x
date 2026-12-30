# Prompt 87 — Implement the optional profiles and equipment procedures

Status: COMPLETE
Revision: 9eeae0e8860596d63457f9cfb07f9f7acc1c88ff
Output: campaign-options
Checks: PASS

## Evidence

Resumed checkpoint `2000a85ecf5529024a7692f407105f58c2fbf032` from
`2d377755fb592395975bb030145d168cbecf743c`. Reviewed the intervening
`684bb26` and `a6a92af` captures and transport corrections and the prompt
retirement in `119a678`. Audited the completed work in `b90f18d` and
resumed the clean checkout at `9eeae0e`. The existing
[baseline runner](prompt_86.md) and [inventory](../reference/chip-inventory.json)
remain the source for shared admission, byte vectors, workload and recovery.
The report and queue retain the completed producers under their original
numbers. No library register access rules or package exports changed here.

### Case coverage

Run `tools/lan925x_hil.py --campaign-plan` for the exact names. Use
`--campaign sample --variant NAME --workspace DIRECTORY`, followed by
`prepare` and `simulate` with the same workspace. [Optional build instructions](../../examples/esp_idf_bringup/README.md#optional-campaign-builds)
show how to use the generated `build-flags.txt` and `BoardConfig.h`. Each
workspace's `frozen.json` contains the exact selector or equipment step,
preflight, discrete capture vectors, channel sizes and limits. The blank
worksheet and [file evaluator](../../tools/campaign.py) carry the issued
request, identity, raw target lines, independent capture and restore records.
The [case declarations and comparators](../../tools/campaign_options.py)
and [serial importer](../../tools/campaign_capture.py) define those records
for every variant below.
External adapter rows use equipment and a driver-absent image. Any procedure
that interrupts a transfer ties the next admission to the preceding boot,
confirmed retirement and an independently recorded reset before issue.

| Case | Profiles and build | Command or equipment steps | Evaluator and negative coverage |
| --- | --- | --- | --- |
| [75](../prompts/94_case-75-phy-capture.md) | 3 `phy-*`, S3 compatibility with PHY maintenance | Both PHYs, forced speeds and duplex, internal and connector loopbacks, open and short TDR, matched link | Compare target and companion links, cable results, error counters, restoration and timing. Refuse live-link TDR and conflicting link detection. LAN9252 signal quality is unsupported. LAN9253/54 remain unknown without a vendor-confirmed PHY_TSTWRITE address. |
| [76](../prompts/94_case-76-eeprom-capture.md) | 3 `word-*`, S3 compatibility with EEPROM write | Exact sacrificial word, unowned, protected and busy controls, one write or reload, external programmer and cold validation | Compare complete before, backup, readback and restored images and the ordered commands. A lost reply, altered neighboring byte, extra write or failed restore stops issue. |
| [77](../prompts/94_case-77-wake-capture.md) | 11 `wake-*`, S3 compatibility with power, wake and PHY MMD | D0–D3 controls for both ports, declared PME route, packet/window controls, ambiguity, both PHY default reads and post-wake startup | Compare packet bytes, current and wake timing, CLK_25, flags and fresh state. Exercise masked and near-match cases and reject EEPROM output conflicts on the PME pad. |
| [78](../prompts/94_case-78-direct-capture.md) | 4 `direct-*`, S3 at 10 MHz and external SPI at 12 MHz | Wire, blocking and stepped startup, User RAM, PRAM, manager, IRQ, clock, fault and recovery | Direct BYTE_TEST and FASTREAD frames, actual optional dispatcher replay over ChipModel, byte-exact scratch and manager samples, early samples or short posted-write intervals and a late polling reply. |
| [79](../prompts/94_case-79-rates-capture.md) | 10 `rates-*`, S3 direct rates | SETCFG and reset, 128-byte transfer, higher continuous clock, timed pause or WAIT_ACK with stuck-line control | Separate dummy, length and clock-stop vectors, readback timing and GPIO drive, polarity and margin. Reject early data, missing hold, uncertain retirement or an unapproved WAIT declaration. |
| [80](../prompts/94_case-80-lanes-capture.md) | 25 `lanes-*`, S3 dual and quad on compatibility and direct maps, including SQI | Entry, lane read/write and scratch restore, exit, ambiguous change and reset fallback | Compare command, lane widths, pin order, dummy phase, turnaround, mode trace and restored bytes. No fallback traffic after ambiguous mode. |
| [81](../prompts/94_case-81-parallel-capture.md) | 90 `hbi-*`, 26 S3 dual-latch and 64 external adapter | Each supported PDI and width, fixed waits and the two WAIT drives where offered, first read and silent first-write control, byte enables, RAM, posted read and cut DWORD | Compare address and data phases, strobe and release timing, odd and even scratch readbacks, WAIT polarity and recovery. Compatible posted-write and unavailable byte-enable rows are explicitly excluded. |
| [82](../prompts/94_case-82-beckhoff-capture.md) | 64 `beckhoff-*`, 32 S3 normal-sample and 32 external late-sample | Start at 5 MHz and require confirmation before 10 MHz. Check image-bound mode and CS, startup, User RAM, process RAM, event bytes, isolated missing final FF, external no-wait-byte read and silent interface refusal. | Compare event and termination bytes, one PDI error-count increment, data-ready and inter-access margins and exact interface evidence. |
| [83](../prompts/94_case-83-emulation-capture.md) | 12 `emulation-*`, selectors 0–5 on LAN9253/54 with S3 or external HBI | Both bootstrap fragments, peer read, write and reload, missing or error answer, interrupted load, fresh validation, external strap refusal and stopped provider | Compare command order, addresses, payload, independent peer image, transition timing and boot identity. Runtime controls serve fresh bootstrap before accepting a peer request. |
| [84](../prompts/94_case-84-digital-capture.md) | 3 `digital-*`, driver absent | The image enables Device Emulation for peer AL control. The peer writes `0F00` and reads the input image. The isolated fixture walks each configured pair and measures update, watchdog, link and safe-inactive behavior. | Compare EEPROM words, paired directions, bit patterns, configured events, OUTVALID and zero host activity. |
| [85](../prompts/94_case-85-board-options.md) | 9 `board-*`, driver absent | Two-port copper, three-port external MII, LAN9252 fiber or LAN9253/54 transformerless, one link removed at a time, reset, power loss and separately permitted scan | Compare link, forwarding, reference clock, reset hold, isolation, JTAG ID and subsequent normal boot. Denied scan and missing equipment remain distinct exclusions. |

### Review and limits

The [registered controls](../../tests/test_campaign_options.py) cover all
234 profiles and 2,537 admitted optional trial rows, in addition to
one case 65 admission per profile. Of 120 excluded rows, 117 are HBI
combinations and three are signal quality controls. Coverage includes
exceeded limits, missing channels, crossed builds, wrong direction,
unconfirmed reset and retirement,
missing replies and changed restoration. The [target replay](../../tests/test_exerciser.cpp)
uses the actual dispatcher and terminal formatter with the independent
ChipModel. Per-operation framing and injected failures are also exercised
by the existing driver tests under the all-feature configuration.

The independent review found and corrected the following gaps on top
of the stated revision.

- `test_variant_matrix`, `test_substituted_profile` and
  `test_equipment_vectors` compare the independent capture identity, selector,
  current, pin activity and limits. A new outer identifier cannot validate
  another board's samples. `test_same_board_changed_wiring_or_image`
  checks the capture's own profile reference even when the board name
  stays the same. Inactive controls require zero host activity.
  `test_isolation_and_permission`, `test_preflight_interlocks` and
  `test_no_selector_before_setup` check that unsafe declarations, missing
  equipment and permissions withhold commands. Silicon exclusions survive
  other missing inputs.
- **75–77** Verify autonomous PHY writes, no PDI launch on refusal, and
  distances only on the applicable cable trials. Require power approval
  before changing the sacrificial image. `test_exact_word_bounds` checks
  the protected prefix and both ends of the permitted area.
  `test_word_dispatcher_replay` imports five model transcripts from the
  firmware dispatcher, including protected, busy and unowned refusals.
  `test_partial_lost_and_restoration` checks a lost
  reply, neighboring bytes and the restore record. The D1–D3 isolated
  read controls now cover BYTE_TEST, HW_CFG, PMT_CTRL and RESET_CTL
  (`01F8h`). See [48](prompt_48.md), §6.3.4.1 and the pre-READY limits
  on pp. 47–49 of DS00001909A and pp. 56–59 of DS00003421B and DS00003422B.
  `test_pme_output_conflicts` and `test_extended_phy_defaults` check
  routing and the independent cold reads.
- **78–81** Require the actual SM0 transfer and peer handoff, the posted
  write gap, every following DWORD interval, WAIT drive and pull evidence
  and per-line lane timing. `test_direct_wire`, `test_direct_transcripts`
  and `test_dispatcher_replay` include late reads and possible writes.
  `test_single_latch_address_pins` covers the upper outputs on an 8-bit bus.
  Check index words separately from external byte enables, fixed bootstrap
  strobes before WAIT, and release by both devices. See the [parallel
  cycle review](prompt_57.md) and [direct map review](prompt_59.md).
- **82–83** The [independent SPI decoder test](../../tests/test_beckhoff.cpp)
  accepts `83 26 28 00 00 00 FF` at BYTE_TEST and rejects the former
  reserved opcode encoded in byte three as `24`. The malformed wait-byte
  control still omits only the last FF. `test_missing_answer_keeps_outstanding_command`,
  `test_retirement_link_and_uncertain_mode` and `test_recovery_refused_before_issue`
  check the outstanding command, observed fault, fresh boot and reset time.
  A reload must follow both bootstrap answers and the peer handoff.
- **84–85** `test_peer_zero_activity` and `test_equipment_import` require
  no host traffic, repeated digital walks after reset and link loss,
  restored companion links, isolation and separate scan permission.
  A normal boot after scan requires the scan equipment disconnected.

The solo review compared the offered interfaces and refusals in reports
[40](prompt_40.md)–[64](prompt_64.md), the [source index](../reference/README.md)
and the retained audit hunks. The normalized capture checks use the
producer editions and limitations. In particular, Beckhoff no-wait and
termination timing retain [61's ET1100 fallback](prompt_61.md#source-review),
and emulation transition limits retain [63's measured-evidence requirements](prompt_63.md#handoff-and-recovery-review).
For the extended PHY defaults, checked the Devices Present 1/2 and Vendor
Status registers in DS00001909A pp. 177–178, 187–188 and 191–193,
DS00003421B pp. 238–241, 248–251 and 253–254, and DS00003422B
pp. 259–262, 269–272 and 274–275. Only LAN9253/54 include the single
cold-start read of the clear-on-read EEE error counter.
For fiber, use signal-detect mode on both ports and independently record
the three strap levels against DS00001909A pp. 141–142 tables 11-9 and 11-10.
No external code, recordings or restricted documents were added.

### Retained verification

Earlier evidence for the 202-profile run is in `C:/esp/build/p87r`
outside Git. The Release checks use
strict C++17 and GCC 15.1. The default and all-feature suites cover 68
and 69 registered tests respectively in `release-current.xml` and
`options-current.xml`. The inventory coverage and archive
checks verified applicable rows, imports and writable storage. Both host
budget examples reported 592 B and 640 B for the two LAN9253 layouts.
The unoptimized Debug UBSan run and its isolated PHY retry hit the
existing 15 s timeout in `phy_observations`. The fresh all-feature Debug
build with `-Og`, UBSan traps, library assertions and console maintenance
passed all 69 tests with the original timeouts. The PHY test took 3.62 s.
See `ubsan-current.log`, `ubsan-phy-isolated.log` and `ubsan-og.xml`.

The pinned ESP-IDF v6.1.1 checkout was
`051e4c4eb20346e043cdd47bc388fde75ff8af63`. The real PlatformIO and
ESP-IDF packers each produced a verified 93-file export. Both exports
passed the exported-target and direct-source consumer tests with default
and all-feature settings in `pkg-default.log` and `pkg-all.log`. The
standalone checks verified dependencies stayed within each extraction
and built the library-absent client.

Fresh SDK CMake builds cover the default, driver-absent and selected
emulated HBI images. The remaining matrix reuses the fresh default
SDK configuration and libraries with the pinned compiler and linker.
It compiles the product of each generated declaration and its feature
set against the verified component sources, then links and converts the
ELF to an ESP32-S3 binary. `matrix-final.log` covers the 202 profiles
and a driver-absent control. `matrix-wake.log` supersedes the 11 wake
entries after the MMD corrections. `image-manifest.json` records the
final profile flags, seals and image hashes. Default and absent images
omit the optional selector. The external-adapter profiles use driver-absent
images. The file-only `forms` and `forms-final` workspaces cover the
public sample, prepare and simulate modes for all eleven cases and a
replay of the synthetic emulation records.

Repository validation, 22 repository regressions, prompt metadata and
whitespace checks passed in that run.

### Local verification

The current offline audit uses `C:/esp/build/p87v`. Only three historical
profile seals still matched the starting checkout. The previous binary
hashes and optimized UBSan result were checked and retained. The extracted
ESP-IDF and PlatformIO packages in `C:/esp/build/p87audit/packages-{default,all}`
matched the 93 inputs, including the equivalent SDK-serialized manifest.
The eight extraction and consumer results passed. This audit changed
no exported file.

With GCC 15.1 and strict C++17, default Release passed 68 registered tests
and all-feature Release passed 69. The all-feature Debug build with
`-Og`, UBSan traps and library assertions passed 69, including
`phy_observations` in 4.10 s under the existing 15 s timeout. See
`release-bound.xml`, `all-bound.xml` and `ubsan-bound.xml`. These include
the 23 optional campaign regressions. The initial sandbox run could not
create test files. All three suites ran with a dedicated temporary
directory and the console Python interpreter. `coverage-bound.log` and
`*-bound-coverage.csv` reconcile the inventory, both Release archives
and consumer dependency isolation.

The pinned ESP-IDF 6.1.1 checkout above supplied the ESP32-S3 compiler,
linker and image converter. The full SDK builds in `off` and `selected`
cover the default and `beckhoff-9253-000-5` (`off.log` and
`selected-bound.log`). For the matrix, the same SDK configuration,
project link inputs and extracted sources produced 13 feature archives
and 235 linked images including a separate driver-absent control
(`matrix.log`). The 114 equipment profiles use the driver-absent build.
The host validator accepted all 120 generated S3 declarations
(`boards-bound.log`). The preprocessor rejected 60 missing-switch
combinations across all 13 feature sets (`guards.log`).

The final instrument profile reference changed every S3 seal. The
120 recompilations in `bound.log` supersede the S3 entries from the
first matrix and intermediate rebuilds. `verify-bound.log` and
`image-manifest.json` cover 234 profiles plus default, driver-absent
and selected SDK controls. All 234 profile seals are distinct. Each
selected board header matched its frozen inputs and each S3 binary
contained its seal. The link maps and images omit optional selectors
in the default and driver-absent builds. The largest application was
261,024 bytes.

The file-only runs in `bound-forms` cover sample, prepare, simulate and
replay for all eleven cases. Each pair of synthetic summaries matched
byte for byte. The extra EEPROM run exercised the final word of a 512 KiB
image, including complete backup and readback records. In-memory tests
also exercised the equipment-only serial import, request ledger, missing
request and unexpected host transcript. No target, port or peer was used.

The repository checker, 22 repository regressions, prompt metadata and
whitespace checks passed. The next eligible prompt is 88. Clang and
ASan jobs remain unverified alongside the deferred hosted jobs.

All rows in cases 75–85 remain open for the attended campaign. Synthetic
capture and firmware linking grant no measurements, interoperability or
conformance credit. Signal quality remains blocked for lack of the vendor
address. Additional board wiring, clock and sample settings require their
own frozen profile and independent evidence. Hosted CI is deferred and its
jobs remain unverified. The merge and release requirements still apply.
