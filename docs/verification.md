# Verification and qualification

| Evidence | Status in this baseline |
| --- | --- |
| Part resource profiles and four-block memory calculations | Implemented and covered by [host tests](../tests/test_foundation.cpp). |
| Native host example | [Source](../examples/host/budget.cpp) with expected 592 B and 640 B results. |
| Named fixture cases | [Runner](../examples/common/README.md) and [model tests](../tests/test_fixture_cases.cpp) cover all three compatibility profiles, explicit effects, cancellation and uncertain cleanup. No measurements. |
| Console automation | [One case per run](../examples/01_bringup_cli/README.md#run-a-named-case) with recorded identity and limits. [Host tests](../tests/test_hil.py) replay reordered, interrupted and lost replies. No serial hardware exercised. |
| Measurement handoff | [Host simulation](../tests/test_handoff.cpp) covers bounded copies, stale and mixed generations, and incomplete reads. |
| ESP-IDF and PlatformIO packages | [Isolated clients](../examples/README.md) exercise portable code. No peripheral access. |
| Register selectors | [Catalog tests](../tests/test_registers.cpp) exercise 19 host, 103 ESC and 10 integrated PHY selectors, including per-direction ownership and rejected combinations. |
| Multi-lane SPI | [Pin samples](../tests/test_lane_transport.cpp), register and buffer tests cover `0x80` on all three models and `0x82` on LAN9253/54. Includes SETCFG, long commands and held-CS waits. No live port or measured waveforms. |
| Optional SPI `0x82` rate extensions | [Rate tests](../tests/test_direct_rates.cpp) cover SETCFG startup, lost confirmation, reset domains, configured system and RAM transfers, reset-count clock limits, 14-bit lengths and mailbox faults on both larger parts. Physical evidence awaits [79](prompts/79_rates-capture.md). |
| Direct rate parity | With both direct options enabled, the [runtime profiles](../tests/support/SpiVectors.h) replay public calls on both direct maps. The [stack suite](../tests/test_stack_access.cpp) also checks the configured 80 MHz cyclic exchange with continuous clocks, pauses and WAIT_ACK. See [host evidence](reports/prompt_54.md#runtime-parity). |
| Held-CS transfers | [Segment tests](../tests/test_direct_segments.cpp) cover both larger parts, bootstrap pauses, WAIT_ACK, stuck levels, late segments and interrupted prefixes. [Port tests](../tests/test_idf_port.cpp) check manual CS and retirement across multiple SDK transactions. No measured timing. |
| Optional SPI `0x82` writes and process RAM | [Direct transfer tests](../tests/test_direct_write.cpp) check both larger parts, alignment, all 8 KiB, write holds, error recovery and manager publication in the host model. Check timing and actual CS edges on a fixture in [78](prompts/78_direct-capture.md). |
| Optional SPI `0x82` reads | [Direct startup tests](../tests/test_direct_read.cpp) check LAN9253/54 startup, early status, exact frames and failed exchanges. [Field tests](../tests/test_field_access.cpp) repeat passive reads on both maps. Internal timing remains preliminary pending [bench 78](prompts/78_direct-capture.md). |
| Direct parallel HBI | [Parallel direct tests](../tests/test_parallel_direct.cpp) exercise all supported PDI codes, both orders, fixed waits and WAIT_ACK, posted and non-posted writes, RAM handoff and PDI errors. [Case 81](prompts/81_parallel-capture.md) covers physical timing. |
| ESP32-S3 parallel port | [Host pin tests](../tests/test_parallel_port.cpp) check 8- and 16-bit dual-ALE scans, GPIO admission, drive direction, WAIT faults and cleanup. The [example](../examples/esp_idf_bringup/README.md#optional-parallel-probe) requires explicit pins and a probe request. [Case 81](prompts/81_parallel-capture.md) covers timing and electrical turnaround. |
| Beckhoff SPI | [Host tests](../tests/test_beckhoff.cpp) cover address extension, wait and termination bytes, all SPI modes, PDI faults and direct-map parity. [Case 82](prompts/82_beckhoff-capture.md) covers physical framing and timing. |
| Passive SPI `0x80` reads | [Field tests](../tests/test_field_access.cpp) exercise 43 selectors after startup, exact frames, reserved requests, adjacent effects and interrupted transfers on all three models. |
| SPI host probe | [Scripted tests](../tests/test_host_probe.cpp) for all five part/PDI combinations, cold start, READ and FASTREAD, timing, reset generation and transfer faults. |
| Offline SPI `0x80` startup | [Transcript tests](../tests/test_startup_recipe.cpp) cover the three parts, independent revisions, PDI names, EEPROM waits, resource and strap mismatches. |
| Controller access state | [Host tests](../tests/test_controller.cpp) cover ownership, generation, publication time and shared CS faults. A private test supplies model fields to the recipe. |
| Compatibility startup | [Model tests](../tests/test_compatibility.cpp) exercise stepped and blocking SPI, ordered wire traces, configuration mismatches, bounded polls and invalidation through the final readiness check. |
| Private compatibility CSR reads | [Host tests](../tests/test_csr_read.cpp) exercise exact frames, recipe ordering, busy limits, interrupted reads, acknowledgement and fault reporting on all three models. |
| Compatibility mappings | [Model tests](../tests/test_mappings.cpp) cover SyncManager snapshots, simultaneous activation changes, PDI control, token revocation and FMMU bit ranges on all three parts. |
| Private compatibility FIFO control | [Model tests](../tests/test_pram_engine.cpp) cover both directions, core prefetch, frozen-clock bounds, lost replies, completion and explicit abort on all three parts. |
| Compatibility FIFO reads | [Public read tests](../tests/test_fifo_read.cpp) compare wire bytes, guarded spans, manager boundaries and failed pops on all three simulated parts. |
| Compatibility FIFO writes | [Public write tests](../tests/test_fifo_write.cpp) check exact lanes, changing grants, completion and ambiguous last-byte delivery on all three simulated parts. |
| SyncManager handoff | [Buffer tests](../tests/test_buffer_handoff.cpp) compare mailbox and triple-buffer traffic with a simulated network producer and reader on all three parts. Physical release at launch remains open for [prompt 69](prompts/69_manager-capture.md). |
| Stack access by address | [Public API replay](../tests/test_stack_access.cpp) checks classified spans, event consumption, failed progress, cyclic and mailbox exchanges on all three models. No third-party stack is linked. |
| Compatibility FIFO sizing | [Guarded image tests](../tests/test_fifo_plan.cpp) exercise both directions and unaligned edges. All calculations run in memory. |
| Compatibility User RAM | [Model tests](../tests/test_csr_write.cpp) cover exact indirect frames, masked updates, bounds, faults and ambiguous write completion on all three parts. |
| Compatibility resets | [Host simulation](../tests/test_reset.cpp) covers reset scopes, command interruption, host reboot and bounded recovery on all three parts. |
| Host IRQ on compatibility SPI | [Model tests](../tests/test_host_irq.cpp) cover pin settings, simultaneous and masked events, selective acknowledgement, early SPI samples, reset retention and optional clock output. |
| Host timers | [Timer tests](../tests/test_host_timers.cpp) exercise rollover, reload while running, successive expiries and selective acknowledgement on all three parts. Measure tick phase and interrupt timing on [bench 72](prompts/72_services-capture.md). |
| GPIO and LEDs | [Pin tests](../tests/test_pins.cpp) cover pair direction, sparse updates, network races, mux conflicts, override cancellation and shared system fields. [Bench 72](prompts/72_services-capture.md) must verify continuity, polarity, levels and restoration. |
| AL event service | [Event tests](../tests/test_al_events.cpp) exercise mask readback, missed edges, consuming reads, lost replies and one bounded recheck on all three parts. Physical IRQ timing remains open for [prompt 70](prompts/70_interrupt-capture.md). |
| Watchdog diagnostics | [Model tests](../tests/test_watchdogs.cpp) cover independent expiry, saturated counters, peer clears and lost acknowledgements on all three parts. Zero-count behavior and reload timing await [prompt 70](prompts/70_interrupt-capture.md). |
| Passive diagnostics | [Snapshot tests](../tests/test_diagnostics.cpp) check exact access order, pending events, link changes, saturation, mode-dependent decoding and interrupted passes. Verify physical counters and recovery under [bench 72](prompts/72_services-capture.md) and [bench 73](prompts/73_load-recovery.md). |
| Clock observations | [Model tests](../tests/test_dc.cpp) cover system rollover, local captures, both difference polarities and interrupted reads on all parts. Physical timing and synchronization await [prompt 71](prompts/71_clock-capture.md). |
| Optional clock controls | [Model tests](../tests/test_clock_controls.cpp) check LAN9252 refusals, six LAN9253/54 writes, invalidated differences and inactive 64-bit SYNC start on all parts. Confirm start ownership, extension and pulse behavior in [prompt 71](prompts/71_clock-capture.md). |
| SYNC pulses | [Model tests](../tests/test_sync.cpp) check both channel routes, pulse mode, next times, selective release, ownership and interrupted control writes on all parts. [Prompt 71](prompts/71_clock-capture.md) measures real edges. |
| LATCH capture | [Model tests](../tests/test_latch.cpp) cover both channels, both polarities, selective consumption, overwrite, reassignment and interrupted timestamp reads on all parts. |
| External EEPROM read | [Model tests](../tests/test_eeprom.cpp) cover assignment, word limits, READ completion and failed cleanup. Confirm PDI rights and compare with an external reader under [bench 72](prompts/72_services-capture.md). |
| Optional external EEPROM maintenance | [Simulation](../tests/test_eeprom_maintenance.cpp) covers one word, refusal, lost replies, delayed writes, verification and restart after reload. [Bench 76](prompts/76_eeprom-capture.md) requires separate authorization and a recoverable sacrificial image. |
| Optional power states | [Model and driver tests](../tests/test_power.cpp) cover core clock gating, general PHY power-down, sleep and bounded wake. Resolve the SPI wake conflict and measure current, timing and clock outputs on [bench 77](prompts/77_wake-capture.md). |
| PHY observations | [Port and PHY tests](../tests/test_phy.cpp) cover passive counter reads, gated scan bytes, bank-wide effects, interrupt loss and rollover on all three parts. Confirm concurrent polling, physical link changes, alternate interrupt rechecks and the scope of clears on [bench 72](prompts/72_services-capture.md). |
| MII management | [Model tests](../tests/test_mii.cpp) cover strap routing, ownership conflicts, delayed data, consuming reads, uncertain writes and failed restoration. Check write enable, BUSY visibility and each fitted PHY under [bench 72](prompts/72_services-capture.md). |
| Physical reset, live FIFO, direct core access, IRQ timing, SYNC and LATCH measurements | Planned in the [ordered prompts](prompts/README.md). |
| Physical LAN9252, LAN9253 or LAN9254 | No board qualified. No measured cycle rate or timing guarantee. |
| Independent master, stack, device profile and conformance | Open. No product identity allocated here. |

## Prompt review on 2026-12-22

The [driver plan](prompts/README.md) was reviewed against the data sheets,
the code, the firmware repositories that will use the library and the
existing slave stacks. Two independent model audits covered the previous
plan. Two further reviews checked the new one, for data sheet facts and for
sequence and scope. Prompts 1 and 2 are unchanged. Prompts 3 onward were
rewritten and renumbered.
The previous plan is at [4caff81](https://github.com/janhavelka/LAN925x/commit/4caff81).

| Finding | Change |
| --- | --- |
| No prompt built the shared chip model or a complete list of chip functions. | Prompts 3 and 5 |
| A stack could not use the planned interface. It needs access by address and partial mailbox transfers. | Prompts 17, 21 and 34, [D18](decisions.md) |
| Calls ran to completion. A chip reset or EEPROM command exceeds one bus slot of the first consumer. | Start and check calls, [D15](decisions.md) |
| Uncertain results had no defined way back to normal operation. | Flags in prompt 4 and one recovery table in prompt 14 |
| Direct SPI waited for a data sheet clarification that is not needed. | [Slow-clock FASTREAD](spi.md#direct-timing) comes first |
| Several prompts tested models of the parallel bus, Beckhoff SPI and digital I/O but no library code. | Replaced by optional library modules, prompts 42, 57 to 61 and 63, [D19](decisions.md) |
| Signal quality, Energy Efficient Ethernet, the clock test output, faster direct SPI and further emulation modes were refused. | Implemented as options, prompts 22, 45, 47, 54 and 63 |
| A second promptset reviewed scope and repeated checks of this plan. | Removed, [D17](decisions.md) |
| The rules for hosted CI and commits did not fit unattended runs. | [Commits, CI and unattended runs](prompts/COMMON.md#commits-ci-and-unattended-runs) |
| Bench cases needed accesses that the library refuses. | A bench-only frame option in prompt 40, absent from normal builds |
| Bench work started after the complete toolchain. | The first capture needs only prompts up to 7 |
| Reset scopes, register waits, wake flags, event mask defaults and clock fields were incomplete or wrong in the guides. | Corrected in the [SPI guide](spi.md), [register reference](reference/registers.md) and [event reference](reference/events-and-clocks.md) |

This review adds no driver code, measurement or support claim.

## Prompt review on 2026-12-21

That revision of the plan preserved the two existing checkpoints
and replaced the remaining work from [027334b](https://github.com/janhavelka/LAN925x/commit/027334b03e2bec4f09e2e1e1df7f1600e15f9ec5).
It also had a separate scope review, which was removed on 2026-12-22.
Three independent reviews checked the plans.

| Review | Changes made after review |
| --- | --- |
| Silicon and fixture tests | Added User RAM boundaries, AL mask access, model-specific EEPROM rights and emulation straps, and dual-PHY signal quality precautions. Clarified when event rechecks are safe. |
| Ownership and usability | Account for every implemented operation in host tests and named cases, including operations that predate the CLI. Keep maintenance off the standalone path. Protect tests and examples through a scope reduction. |
| Execution and evidence | Separate the ledgers and reports. Check prerequisite links and contradictory metadata. Allow selection of just one target and its prerequisites. |

This review covers instructions and their consistency. It adds no driver
implementation, firmware measurement, device qualification or support claim.

## Documentation audit on 2026-12-21

The [findings and recommended checks](README.md#findings-to-resolve)
apply to the cited editions. This review covered selected sections, tables,
schematics and source paths. It preceded the [host software checkpoints](reports/index.md).

| Evidence checked | Scope and limit |
| --- | --- |
| [Manufacturer index](reference/README.md) | Verified all 32 Microchip files by byte count, SHA-256 and parsed PDF page count. The 1,909 pages describe the collection size. The original files and extracted text stay local. |
| [GitHub comparisons](reference/implementations.md) | Resolved the pinned paths for 72 distinct files in 24 repositories across the documentation, including the [peer comparison](library-comparison.md) and [ESP-IDF](reference/esp-idf.md). This was source review. No external EtherCAT stack or board firmware was run. |
| [SPI and process data](spi.md#what-a-complete-exchange-costs) | Checked the worked layout, command encoding, transfer lengths and wire-time arithmetic. The example assumes sufficient credits and prompt completion. The [upper FIFO window](reference/registers.md#process-ram-limits) remains unresolved on 53/54. |
| Local regression checks | Repository checks, six Python tests, C++ Release and Debug host tests and the budget example passed. Both package tools exported 22 files each. The native CMake client ran from the PlatformIO extraction. |

This records a local documentation review. The previous firmware build
evidence below has its own scope. No hosted CI or physical measurements
are attributed to these changes.

## Foundation audit on 2026-12-21

Local checks covered the [foundation changes](library-comparison.md) relative
to `93017de`. This record covers the working tree, with no hosted CI result
attributed to it.

| Environment | Result |
| --- | --- |
| MinGW GCC 15.1.0, CMake 4.0.1, Ninja, C++17 Release | The four public headers compiled independently with extensions, exceptions and RTTI disabled. Both host tests passed. The budget example returned 592 and 640 bytes. |
| GCC Debug with `-fanalyzer` and Clang 10.0.0 with the MinGW headers and linker | Both suites passed under each compiler and with Clang undefined behavior traps enabled. Header checks stayed independent with CMake unity builds enabled. |
| PlatformIO Core 6.1.19 and 6.2.0, Native 1.2.1 | Each packed library contained 22 files. The extracted native client ran with both versions. The 6.2.0 extraction also passed both CMake integration paths. |
| IDF Component Manager 3.1.3, [ESP-IDF v6.1.1](https://github.com/espressif/esp-idf/tree/051e4c4eb20346e043cdd47bc388fde75ff8af63), Xtensa GCC 15.2.0 | The packed component contained 22 files. Both the checkout and a separate application using a renamed extraction built and linked for ESP32-S3. |

The target build used the SDK defaults with a minimal application. No board,
GPIO assignment, SPI host or stack was selected. Nothing was flashed. The
simulation uses local memory reads of 64 and 48 bytes for one acquisition.
The [driver example](prompts/40_idf-exerciser.md) still needs actual SPI operations.

## Earlier software evidence

The [first foundation run](https://github.com/janhavelka/LAN925x/actions/runs/50640229445)
tested [16aac43](https://github.com/janhavelka/LAN925x/commit/16aac431ef6c43dbc7b4e79f4827a3e63162f497)
with GNU and Clang C++17 in Release mode. The local package smoke test used
PlatformIO Core 6.1.19 and IDF Component Manager 2.5.3. Each archive contained
the 12 allowlisted files. Building the host example from each clean extraction
returned 592 and 640 bytes. This evidence covers host compilation and packaging.
Run the current checks after any change.

## Host and target checks

Use [contributor commands](../CONTRIBUTING.md). Check each model including
unknown IDs, multiplication and addition overflow, asymmetric mailboxes,
padding, exact fit, a one-byte overrun and the example change of device.
Extend the probe's fake clock and transaction recorder for subsequent transport work. Cover all address
alignments, illegal crossings, length 0, 1, 3, 4, 63, 64, 65, 127 and 128,
short transfers, zero credits, a stuck busy bit, duplicate IRQ, missed edges,
timeouts after partial writes, reset during a transfer and stale completions.
Test a bad mode before the first write. Verify CS boundaries and full MOSI
contents using [the read vectors](spi.md).

For an ESP-IDF build record SDK revision, target, toolchain, board definition
and enabled peripherals. Build a minimal consumer separately from the tests.
Host builds, SDK builds and measurements have separate evidence.

## Physical run

Preview [the campaign](prompts/89_hil-campaign.md) with
`python3 tools/lan925x_hil.py --campaign-plan`. The plan joins the ledger,
case registry and checked chip inventory. Use the [offline compatibility
procedure](campaign-baseline.md) for admission, trial preparation,
synthetic runs and capture replay. Also check outstanding
AgentCore reviews. The command certifies no hardware readiness.
[86–88](prompts/README.md#campaign-preparation-and-measurement) must
deliver the tested execution and evidence bundle before the bench session.

Use an isolated, authorized test fixture with benign I/O. Print the
[worksheet](reference/LAN925x-bring-up.pdf). Record order code, silicon and
board revisions, power, clock, reset, straps, firmware build, memory mode
and exact image. Define pass limits in advance. Apply the [physical work
rules](prompts/COMMON.md#physical-work) and [fixture admission](prompts/65_fixture-admission.md).
Select only the [cases](prompts/COVERAGE.md) appropriate to the equipment.
An independent reader, calibrated source or configured test peer can supply
the reference. No product application is needed for chip qualification.

1. For the compatibility baseline scope power, clock, CS and reset. Verify
   the host and loaded configuration. Capture actual pin timing at each rate.
2. Read and restore guarded test memory, compare opaque bytes, inject
   faults and check revalidation and latency under declared load. Use
   separate cases for manager handoff, interrupts, clocks and maintenance.
3. Keep the redacted evidence tied to the exact profile. Record uncertainty,
   failures, outstanding modes and any independent restoration. Publish
   only the measured claims in the [profile report](prompts/74_profile-evidence.md).

## Optional external interoperability

This is a handoff for a consumer with an existing application, pinned
stack and [independent master](reference/implementations.md#independent-masters).
It is outside this promptset. Require matching physical evidence for that
exact board, silicon revision, PDI, EEPROM image and stack-enabled firmware
build. A standalone example build cannot stand in for it. If inputs are
missing, record the external check as blocked. Do not build missing firmware
here. Identify master, stack, ESI, object dictionary, mappings and timing
limits. Derive expected working counters for each datagram independently.
Check the [worked mapping](reference/process-data.md) against the actual one.

1. Scope power, clock, CS and reset. Verify BYTE_TEST, READY and ID_REV in
   order, then inspect EEPROM status, part capabilities and configured PDI.
2. Exchange distinct patterns in both directions. Check known byte order,
   directions, working counters, actual lengths and object dictionary values.
   Exercise Init, Pre-Op, Safe-Op and Op. Test a mismatched ESI and rejected
   mapping. Compare an independent master's reading with the original samples.
3. Record IRQ-to-CS delay, transfer completion, SYNC-to-data-ready delay,
   sampling interval, worst sample age and clock error. Repeat at peak load
   with concurrent acquisition, logging and long mailbox traffic. Include
   cycle count, maximum and mean.
4. Trigger link interruption, upstream loss, clock loss, watchdog expiry and
   resets under controlled conditions. Check downstream continuity, stale
   command rejection, gap indication and correct reinitialization. Confirm
   that no old image is replayed. Capture recovery latency.
5. Stall acquisition while cycles continue. Check that repeated images
   cannot refresh a sample or repeat an action. Verify local expiry when
   no final command arrives. Test exit from Operational, reconnection
   and clock restoration separately. Keep loads inhibited and require
   valid state, timing and fresh authorized outputs after recovery.
   Check acquisition and gap reporting during network interruption.
6. Keep redacted trace references and fixture identity with the report. Record uncertainty,
   exceptions and untested modes. A successful exchange with one master is
   interoperability evidence for that setup only. Formal conformance is separate.
