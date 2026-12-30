# Verification and qualification

The [software verification report](reports/prompt_64.md) and
[offline compatibility report](reports/prompt_86.md) record checks at
specific revisions. Use the [contributor checks](../CONTRIBUTING.md) to
verify the current tree. No physical profile has been qualified.

| Evidence | Status in this baseline |
| --- | --- |
| Part resource profiles and four-block memory calculations | Implemented and covered by [host tests](../tests/test_foundation.cpp). |
| Native host example | [Source](../examples/host/budget.cpp) with expected 592 B and 640 B results. |
| Named fixture cases | [Runner](../examples/common/README.md) and [model tests](../tests/test_fixture_cases.cpp) cover the three compatibility and two optional direct SPI profiles, explicit effects, cancellation and uncertain cleanup. No measurements. |
| Console automation | [One case per run](../examples/01_bringup_cli/README.md#run-a-named-case) with recorded identity and limits. [Host tests](../tests/test_hil.py) replay reordered, interrupted and lost replies. No serial hardware exercised. |
| Measurement handoff | [Host simulation](../tests/test_handoff.cpp) covers bounded copies, stale and mixed generations, and incomplete reads. |
| ESP-IDF and PlatformIO packages | [Isolated clients](../examples/README.md) exercise portable code. No peripheral access. |
| Register selectors | [Catalog tests](../tests/test_registers.cpp) exercise 19 host, 103 ESC and 10 integrated PHY selectors, including per-direction ownership and rejected combinations. |
| Multi-lane SPI | [Pin samples](../tests/test_lane_transport.cpp), register and buffer tests cover `0x80` on all three models and `0x82` on LAN9253/54. Includes SETCFG, long commands and held-CS waits. The [ESP32-S3 port](../examples/esp_idf_bringup/README.md#optional-multi-lane-probe) has no measured waveforms. |
| Optional SPI `0x82` rate extensions | [Rate tests](../tests/test_direct_rates.cpp) cover SETCFG startup, lost confirmation, reset domains, configured system and RAM transfers, reset-count clock limits, 14-bit lengths and mailbox faults on both larger parts. Physical evidence awaits [79](prompts/94_case-79-rates-capture.md). |
| Direct rate parity | With both direct options enabled, the [runtime profiles](../tests/support/SpiVectors.h) replay public calls on both direct maps. The [stack suite](../tests/test_stack_access.cpp) also checks the configured 80 MHz cyclic exchange with continuous clocks, pauses and WAIT_ACK. See [host evidence](reports/prompt_54.md#runtime-parity). |
| Held-CS transfers | [Segment tests](../tests/test_direct_segments.cpp) cover both larger parts, bootstrap pauses, WAIT_ACK, stuck levels, late segments and interrupted prefixes. [Port tests](../tests/test_idf_port.cpp) check manual CS and retirement across multiple SDK transactions. No measured timing. |
| Optional SPI `0x82` writes and process RAM | [Direct transfer tests](../tests/test_direct_write.cpp) check both larger parts, alignment, all 8 KiB, write holds, error recovery and manager publication in the host model. Check timing and actual CS edges on a fixture in [78](prompts/94_case-78-direct-capture.md). |
| Optional SPI `0x82` reads | [Direct startup tests](../tests/test_direct_read.cpp) check LAN9253/54 startup, early status, exact frames and failed exchanges. [Field tests](../tests/test_field_access.cpp) repeat passive reads on both maps. Internal timing remains preliminary pending [bench 78](prompts/94_case-78-direct-capture.md). |
| Direct parallel HBI | [Parallel direct tests](../tests/test_parallel_direct.cpp) exercise all supported PDI codes, both orders, fixed waits and WAIT_ACK, posted and non-posted writes, RAM handoff and PDI errors. [Case 81](prompts/94_case-81-parallel-capture.md) covers physical timing. |
| ESP32-S3 parallel port | [Host pin tests](../tests/test_parallel_port.cpp) check 8- and 16-bit dual-ALE scans, GPIO admission, drive direction, WAIT faults and cleanup. The [example](../examples/esp_idf_bringup/README.md#optional-parallel-probe) requires explicit pins and a probe request. [Case 81](prompts/94_case-81-parallel-capture.md) covers timing and electrical turnaround. |
| Beckhoff SPI | [Host tests](../tests/test_beckhoff.cpp) cover address extension, wait and termination bytes, all SPI modes, PDI faults and direct-map parity. [Case 82](prompts/94_case-82-beckhoff-capture.md) covers physical framing and timing. |
| Passive SPI `0x80` reads | [Field tests](../tests/test_field_access.cpp) exercise the [passive selectors](reference/register-catalog.md#passive-reads) after startup, exact frames, reserved requests, adjacent effects and interrupted transfers on all three models. |
| Microchip SPI host probe | [Scripted tests](../tests/test_host_probe.cpp) for all five part/PDI combinations, cold start, READ and FASTREAD, timing, reset generation and transfer faults. |
| Offline SPI `0x80` startup | [Transcript tests](../tests/test_startup_recipe.cpp) cover the three parts, independent revisions, PDI names, EEPROM waits, resource and strap mismatches. |
| Controller access state | [Host tests](../tests/test_controller.cpp) cover ownership, generation, publication time and shared CS faults. A private test supplies model fields to the recipe. |
| Compatibility startup | [Model tests](../tests/test_compatibility.cpp) exercise stepped and blocking SPI, ordered wire traces, configuration mismatches, bounded polls and invalidation through the final readiness check. |
| Private compatibility CSR reads | [Host tests](../tests/test_csr_read.cpp) exercise exact frames, recipe ordering, busy limits, interrupted reads, acknowledgement and fault reporting on all three models. |
| Compatibility mappings | [Model tests](../tests/test_mappings.cpp) cover SyncManager snapshots, simultaneous activation changes, PDI control, token revocation and FMMU bit ranges on all three parts. |
| Private compatibility FIFO control | [Model tests](../tests/test_pram_engine.cpp) cover both directions, core prefetch, frozen-clock bounds, lost replies, completion and explicit abort on all three parts. |
| Compatibility FIFO reads | [Public read tests](../tests/test_fifo_read.cpp) compare wire bytes, guarded spans, manager boundaries and failed pops on all three simulated parts. |
| Compatibility FIFO writes | [Public write tests](../tests/test_fifo_write.cpp) check exact lanes, changing grants, completion and ambiguous last-byte delivery on all three simulated parts. |
| SyncManager handoff | [Buffer tests](../tests/test_buffer_handoff.cpp) compare mailbox and triple-buffer traffic with a simulated network producer and reader on all three parts. Physical release at launch remains open for [case 69](prompts/94_case-69-manager-capture.md). |
| Stack access by address | [Public API replay](../tests/test_stack_access.cpp) checks classified spans, event consumption, failed progress, cyclic and mailbox exchanges on all three models. No third-party stack is linked. |
| Compatibility FIFO sizing | [Guarded image tests](../tests/test_fifo_plan.cpp) exercise both directions and unaligned edges. All calculations run in memory. |
| Compatibility User RAM | [Model tests](../tests/test_csr_write.cpp) cover exact indirect frames, masked updates, bounds, faults and ambiguous write completion on all three parts. |
| Microchip SPI resets | [Host simulation](../tests/test_reset.cpp) covers all five profiles, reset scopes, command interruption and the hold after the final key. Compatibility tests also exercise host restart and recovery. |
| Host IRQ on compatibility SPI | [Model tests](../tests/test_host_irq.cpp) cover pin settings, simultaneous and masked events, selective acknowledgement, early SPI samples, reset retention and optional clock output. |
| Host timers | [Timer tests](../tests/test_host_timers.cpp) exercise rollover, reload while running, successive expiries and selective acknowledgement on all three parts. Measure tick phase and interrupt timing on [bench 72](prompts/94_case-72-services-capture.md). |
| GPIO and LEDs | [Pin tests](../tests/test_pins.cpp) cover pair direction, sparse updates, network races, mux conflicts, override cancellation and shared system fields. [Bench 72](prompts/94_case-72-services-capture.md) must verify continuity, polarity, levels and restoration. |
| AL event service | [Event tests](../tests/test_al_events.cpp) exercise mask readback, missed edges, consuming reads, lost replies and one bounded recheck on all three parts. Physical IRQ timing remains open for [case 70](prompts/94_case-70-interrupt-capture.md). |
| Watchdog diagnostics | [Model tests](../tests/test_watchdogs.cpp) cover independent expiry, saturated counters, peer clears and lost acknowledgements on all three parts. Physical verification of zero-count behavior and reload timing awaits [case 70](prompts/94_case-70-interrupt-capture.md). |
| Passive diagnostics | [Snapshot tests](../tests/test_diagnostics.cpp) check exact access order, pending events, link changes, saturation, mode-dependent decoding and interrupted passes. Verify physical counters and recovery under [bench 72](prompts/94_case-72-services-capture.md) and [bench 73](prompts/94_case-73-load-recovery.md). |
| Clock observations | [Model tests](../tests/test_dc.cpp) cover system rollover, local captures, both difference polarities and interrupted reads on all parts. Physical timing and synchronization await [case 71](prompts/94_case-71-clock-capture.md). |
| Optional clock controls | [Model tests](../tests/test_clock_controls.cpp) check LAN9252 refusals, six LAN9253/54 writes, invalidated differences and inactive 64-bit SYNC start on all parts. Confirm start ownership, extension and pulse behavior in [case 71](prompts/94_case-71-clock-capture.md). |
| SYNC pulses | [Model tests](../tests/test_sync.cpp) check both channel routes, pulse mode, next times, selective release, ownership and interrupted control writes on all parts. Edge measurements remain open for [case 71](prompts/94_case-71-clock-capture.md). |
| LATCH capture | [Model tests](../tests/test_latch.cpp) cover both channels, both polarities, selective consumption, overwrite, reassignment and interrupted timestamp reads on all parts. |
| External EEPROM read | [Model tests](../tests/test_eeprom.cpp) cover assignment, word limits, READ completion and failed cleanup. Confirm PDI rights and compare with an external reader under [bench 72](prompts/94_case-72-services-capture.md). |
| Optional external EEPROM maintenance | [Simulation](../tests/test_eeprom_maintenance.cpp) covers one word, refusal, lost replies, delayed writes, verification and restart after reload. [Bench 76](prompts/94_case-76-eeprom-capture.md) requires separate authorization and a recoverable sacrificial image. |
| Optional PHY wake sources | [Wake tests](../tests/test_wake.cpp) cover filter matches, PME routing conflicts, arming and fault recovery. Verify pad ownership and wake signaling on [bench 77](prompts/94_case-77-wake-capture.md). |
| Optional power states | [Model and driver tests](../tests/test_power.cpp) cover core clock gating, general PHY power-down, sleep and bounded wake. Resolve the SPI wake conflict and measure current, timing and clock outputs on [bench 77](prompts/94_case-77-wake-capture.md). |
| PHY observations | [Port and PHY tests](../tests/test_phy.cpp) cover passive counter reads, gated scan bytes, bank-wide effects, interrupt loss and rollover on all three parts. Confirm concurrent polling, physical link changes, alternate interrupt rechecks and the scope of clears on [bench 72](prompts/94_case-72-services-capture.md). |
| MII management | [Model tests](../tests/test_mii.cpp) cover strap routing, ownership conflicts, delayed data, consuming reads, uncertain writes and failed restoration. Check write enable, BUSY visibility and each fitted PHY under [bench 72](prompts/94_case-72-services-capture.md). |
| Campaign preparation | [Compatibility](../tests/test_campaign.py) and [optional case tests](../tests/test_campaign_options.py) check synthetic captures and rejection paths offline. |
| Physical LAN9252, LAN9253 or LAN9254 | Only the separately authorized [campaign 94](prompts/94_hil-campaign.md) can establish physical results. No measured cycle rate or timing guarantee. |
| Independent master, stack, device profile and conformance | Open. No product identity allocated here. |

## Host and target checks

Use [contributor commands](../CONTRIBUTING.md). Check each model including
unknown IDs, multiplication and addition overflow, asymmetric mailboxes,
padding, exact fit, a one-byte overrun and the example change of device.
Use a fake clock and transaction recorder. Cover all address
alignments, illegal crossings, length 0, 1, 3, 4, 63, 64, 65, 127 and 128,
short transfers, zero credits, a stuck busy bit, duplicate IRQ, missed edges,
timeouts after partial writes, reset during a transfer and stale completions.
Test a bad mode before the first write. Verify CS boundaries and full MOSI
contents using [the read vectors](spi.md).

For an ESP-IDF build record SDK revision, target, toolchain, board definition
and enabled peripherals. Build a minimal consumer separately from the tests.
Host builds, SDK builds and measurements have separate evidence.

## Physical run

Preview [the campaign](prompts/94_hil-campaign.md) with
`python3 tools/lan925x_hil.py --campaign-plan`. The plan joins the ledger,
case registry and checked chip inventory. Use the [offline compatibility
procedure](campaign-baseline.md) for admission, trial preparation,
synthetic runs and capture replay. Also check outstanding
AgentCore reviews. The command certifies no hardware readiness.
Complete [implementation and rehearsal](prompts/README.md#campaign-preparation-and-measurement)
through 93 and verify a new fixture-bound bundle before the bench session.

Use an isolated, authorized test fixture with benign I/O. Print the
[worksheet](reference/LAN925x-bring-up.pdf). Record order code, silicon and
board revisions, power, clock, reset, straps, firmware build, memory mode
and exact image. Define pass limits in advance. Apply the [physical work
rules](prompts/COMMON.md#physical-work) and [fixture admission](prompts/94_case-65-fixture-admission.md).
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
   only the measured claims in the [profile report](prompts/94_case-74-profile-evidence.md).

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
