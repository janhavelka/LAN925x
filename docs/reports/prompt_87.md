# Prompt 87 — Implement the optional profiles and equipment procedures

Status: COMPLETE
Revision: 119a678441e387bc1794f0d3a1bf32944f15d37f
Output: campaign-options
Checks: PASS

## Evidence

Resumed checkpoint `2000a85ecf5529024a7692f407105f58c2fbf032` from
`2d377755fb592395975bb030145d168cbecf743c`. Reviewed the intervening
`684bb26` and `a6a92af` captures and transport corrections and the prompt
retirement in `119a678`. The starting checkout was clean. The existing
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
| [75](../prompts/75_phy-capture.md) | 3 `phy-*`, S3 compatibility with PHY maintenance | Both PHYs, forced speeds and duplex, internal and connector loopbacks, open and short TDR, matched link | Compare target and companion links, cable results, error counters, restoration and timing. Refuse live-link TDR and conflicting link detection. LAN9252 signal quality is unsupported. LAN9253/54 remain unknown without a vendor-confirmed PHY_TSTWRITE address. |
| [76](../prompts/76_eeprom-capture.md) | 3 `word-*`, S3 compatibility with EEPROM write | Exact sacrificial word, unowned, protected and busy controls, one write or reload, external programmer and cold validation | Compare complete before, backup, readback and restored images and the ordered commands. A lost reply, altered neighboring byte, extra write or failed restore stops issue. |
| [77](../prompts/77_wake-capture.md) | 11 `wake-*`, S3 compatibility with power, wake and PHY MMD | D0–D3 controls for both ports, declared PME route, packet/window controls, ambiguity, both PHY default reads and post-wake startup | Compare packet bytes, current and wake timing, CLK_25, flags and fresh state. Exercise masked and near-match cases and reject EEPROM output conflicts on the PME pad. |
| [78](../prompts/78_direct-capture.md) | 4 `direct-*`, S3 at 10 MHz and external SPI at 12 MHz | Wire, blocking and stepped startup, User RAM, PRAM, manager, IRQ, clock, fault and recovery | Direct BYTE_TEST and FASTREAD frames, actual optional dispatcher replay over ChipModel, byte-exact scratch and manager samples, early samples or short posted-write intervals and a late polling reply. |
| [79](../prompts/79_rates-capture.md) | 10 `rates-*`, S3 direct rates | SETCFG and reset, 128-byte transfer, higher continuous clock, timed pause or WAIT_ACK with stuck-line control | Separate dummy, length and clock-stop vectors, readback timing and GPIO drive, polarity and margin. Reject early data, missing hold, uncertain retirement or an unapproved WAIT declaration. |
| [80](../prompts/80_lanes-capture.md) | 25 `lanes-*`, S3 dual and quad on compatibility and direct maps, including SQI | Entry, lane read/write and scratch restore, exit, ambiguous change and reset fallback | Compare command, lane widths, pin order, dummy phase, turnaround, mode trace and restored bytes. No fallback traffic after ambiguous mode. |
| [81](../prompts/81_parallel-capture.md) | 90 `hbi-*`, 26 S3 dual-latch and 64 external adapter | Each supported PDI and width, fixed waits and the two WAIT drives where offered, first read and silent first-write control, byte enables, RAM, posted read and cut DWORD | Compare address and data phases, strobe and release timing, odd and even scratch readbacks, WAIT polarity and recovery. Compatible posted-write and unavailable byte-enable rows are explicitly excluded. |
| [82](../prompts/82_beckhoff-capture.md) | 32 `beckhoff-*`, 16 S3 normal-sample and 16 external late-sample | Image-bound mode and CS, startup, User RAM, process RAM, event bytes, isolated missing final FF, external no-wait-byte read and silent interface refusal | Compare event and termination bytes, one PDI error-count increment, data-ready and inter-access margins and exact interface evidence. |
| [83](../prompts/83_emulation-capture.md) | 12 `emulation-*`, selectors 0–5 on LAN9253/54 with S3 or external HBI | Both bootstrap fragments, peer read, write and reload, missing or error answer, interrupted load, fresh validation, external strap refusal and stopped provider | Compare command order, addresses, payload, independent peer image, transition timing and boot identity. Runtime controls serve fresh bootstrap before accepting a peer request. |
| [84](../prompts/84_digital-capture.md) | 3 `digital-*`, driver absent | The image enables Device Emulation for peer AL control. The peer writes `0F00` and reads the input image. The isolated fixture walks each configured pair and measures update, watchdog, link and safe-inactive behavior. | Compare EEPROM words, paired directions, bit patterns, configured events, OUTVALID and zero host activity. |
| [85](../prompts/85_board-options.md) | 9 `board-*`, driver absent | Two-port copper, three-port external MII, LAN9252 fiber or LAN9253/54 transformerless, one link removed at a time, reset, power loss and separately permitted scan | Compare link, forwarding, reference clock, reset hold, isolation, JTAG ID and subsequent normal boot. Denied scan and missing equipment remain distinct exclusions. |

### Review and limits

The [registered controls](../../tests/test_campaign_options.py) cover all
202 profiles and 2,041 admitted optional trial rows. The synthetic matrix
includes 120 excluded rows. Coverage includes exceeded limits, missing
channels, crossed builds, wrong direction, unconfirmed reset and retirement,
missing replies and changed restoration. The [target replay](../../tests/test_exerciser.cpp)
uses the actual dispatcher and terminal formatter with the independent
ChipModel. Per-operation framing and injected failures are also exercised
by the existing driver tests under the all-feature configuration.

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

### Local verification

Evidence is in `C:/esp/build/p87r` outside Git. The Release checks use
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
whitespace checks passed. The next eligible prompt is 88. Clang and
ASan jobs remain unverified alongside the deferred hosted jobs.

All rows in cases 75–85 remain open for the attended campaign. Synthetic
capture and firmware linking grant no measurements, interoperability or
conformance credit. Signal quality remains blocked for lack of the vendor
address. Additional board wiring, clock and sample settings require their
own frozen profile and independent evidence. Hosted CI is deferred and its
jobs remain unverified. The merge and release requirements still apply.
