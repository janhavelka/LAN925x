# LAN925x implementation progress

Use the [report format](../reports/index.md) for started work. Verify the tested scope before reuse.
Record feature evidence in prompt 3's [chip-inventory](../reference/chip-inventory.json).

| Prompt | Objective | Current state and evidence |
| --- | --- | --- |
| [1](1_profile-audit.md) | Verify silicon profiles and host interfaces | COMPLETE [report](../reports/prompt_1.md) |
| [2](2_spi-discovery.md) | Add bounded SPI transport and read-only discovery | COMPLETE [report](../reports/prompt_2.md) |
| [3](3_chip-inventory.md) | Record every chip register and function in one inventory | COMPLETE [report](../reports/prompt_3.md) |
| [4](4_operation-result.md) | Preserve independent operation and transfer outcomes | COMPLETE [report](../reports/prompt_4.md) |
| [5](5_chip-model.md) | Build a scripted chip model for all host tests | COMPLETE [report](../reports/prompt_5.md) |
| [6](6_host-framing.md) | Share system register framing and timing checks | COMPLETE [report](../reports/prompt_6.md) |
| [7](7_idf-port.md) | Provide an ESP32-S3 SPI port and minimal bring-up app | COMPLETE [report](../reports/prompt_7.md) |
| [8](8_startup-recipe.md) | Define the closed startup validation recipe | COMPLETE [report](../reports/prompt_8.md) |
| [9](9_access-state.md) | Introduce the controller object and its access states | COMPLETE [report](../reports/prompt_9.md) |
| [10](10_csr-read.md) | Read one core field through a shared access seam | COMPLETE [report](../reports/prompt_10.md) |
| [11](11_verify-compatibility.md) | Validate the loaded configuration before opening SPI 0x80 | COMPLETE [report](../reports/prompt_11.md) |
| [12](12_field-access.md) | Enforce register ownership and read side effects | COMPLETE [report](../reports/prompt_12.md) |
| [13](13_csr-write.md) | Execute checked system and indirect register writes | COMPLETE [report](../reports/prompt_13.md) |
| [14](14_reset-recovery.md) | Provide chip resets and one recovery table | COMPLETE [report](../reports/prompt_14.md) |
| [15](15_al-dl.md) | Expose link and application register handshakes | COMPLETE [report](../reports/prompt_15.md) |
| [16](16_mappings.md) | Observe SyncManagers and FMMUs and perform owned manager actions | COMPLETE [report](../reports/prompt_16.md) |
| [17](17_image-window.md) | Define the process RAM window and its partial spans | COMPLETE [report](../reports/prompt_17.md) |
| [18](18_pram-engine.md) | Control FIFO launch, credits, completion and abort | COMPLETE [report](../reports/prompt_18.md) |
| [19](19_fifo-read.md) | Read process RAM through the compatibility FIFO | COMPLETE [report](../reports/prompt_19.md) |
| [20](20_fifo-write.md) | Write process RAM with explicit commitment uncertainty | COMPLETE [report](../reports/prompt_20.md) |
| [21](21_buffer-handoff.md) | Transfer mailbox and process buffers and prove the handoff | COMPLETE [report](../reports/prompt_21.md) |
| [22](22_host-irq.md) | Configure host IRQ and acknowledge selected causes | COMPLETE [report](../reports/prompt_22.md) |
| [23](23_al-events.md) | Service one bounded pass of pending AL events | COMPLETE [report](../reports/prompt_23.md) |
| [24](24_watchdogs.md) | Distinguish PDI and process data watchdogs | COMPLETE [report](../reports/prompt_24.md) |
| [25](25_clock-observations.md) | Read coherent distributed and buffer event times | COMPLETE [report](../reports/prompt_25.md) |
| [26](26_sync-pulses.md) | Observe, acknowledge and configure SYNC0 and SYNC1 | COMPLETE [report](../reports/prompt_26.md) |
| [27](27_edge-capture.md) | Configure and consume hardware LATCH captures | COMPLETE [report](../reports/prompt_27.md) |
| [28](28_eeprom-read.md) | Claim and read an external EEPROM window | COMPLETE [report](../reports/prompt_28.md) |
| [29](29_mii-management.md) | Serialize management access to the PHYs | COMPLETE [report](../reports/prompt_29.md) |
| [30](30_phy-status.md) | Observe PHY identity, link and error evidence | COMPLETE [report](../reports/prompt_30.md) |
| [31](31_host-timers.md) | Operate the host timer and observe the free-running counter | COMPLETE [report](../reports/prompt_31.md) |
| [32](32_pin-functions.md) | Operate GPIO and LED functions per package | COMPLETE [report](../reports/prompt_32.md) |
| [33](33_diagnostics.md) | Provide a bounded passive chip snapshot | COMPLETE [report](../reports/prompt_33.md) |
| [34](34_stack-access.md) | Prove that a slave stack can sit on the public API | COMPLETE [report](../reports/prompt_34.md) |
| [35](35_portable-consumer.md) | Exercise the public chip API from a standalone client | COMPLETE [report](../reports/prompt_35.md) |
| [36](36_fixture-cases.md) | Build named chip test cases with explicit effects | COMPLETE [report](../reports/prompt_36.md) |
| [37](37_console.md) | Add one bounded test console shared by all examples | COMPLETE [report](../reports/prompt_37.md) |
| [38](38_fixture-runner.md) | Automate chip tests from one host script | COMPLETE [report](../reports/prompt_38.md) |
| [39](39_standalone-checks.md) | Verify the complete standalone driver | COMPLETE [report](../reports/prompt_39.md) |
| [40](40_idf-exerciser.md) | Run the console and cases on ESP32-S3 | COMPLETE [report](../reports/prompt_40.md) |
| [41](41_arduino-console.md) | Run the console on Arduino-hosted ESP32-S3 | COMPLETE [report](../reports/prompt_41.md) |
| [42](42_config-area.md) | Encode and check the ESC configuration area for every PDI | COMPLETE [report](../reports/prompt_42.md) |
| [43](43_eeprom-maintenance.md) | Write one EEPROM word and request a reload | COMPLETE [report](../reports/prompt_43.md) |
| [44](44_clock-controls.md) | Expose the remaining PDI-owned clock settings | COMPLETE [report](../reports/prompt_44.md) |
| [45](45_phy-mmd.md) | Access reviewed extended PHY registers | COMPLETE [report](../reports/prompt_45.md) |
| [46](46_phy-maintenance.md) | Run loopback, cable tests and PHY mode changes | COMPLETE [report](../reports/prompt_46.md) |
| [47](47_signal-quality.md) | Measure the PHY signal quality on LAN9253 and LAN9254 | COMPLETE [report](../reports/prompt_47.md) |
| [48](48_power-states.md) | Enter and leave low-power states | COMPLETE [report](../reports/prompt_48.md) |
| [49](49_wake-sources.md) | Configure PHY wake sources and PME | COMPLETE [report](../reports/prompt_49.md) |
| [50](50_direct-timing.md) | Plan direct SPI commands and their internal waits | COMPLETE [report](../reports/prompt_50.md) |
| [51](51_direct-reads.md) | Validate and read direct-mapped registers | COMPLETE [report](../reports/prompt_51.md) |
| [52](52_direct-writes.md) | Write direct registers and transfer process images | COMPLETE [report](../reports/prompt_52.md) |
| [53](53_direct-parity.md) | Run the existing suites on both SPI modes | COMPLETE [report](../reports/prompt_53.md) |
| [54](54_direct-rates.md) | Raise the direct SPI rate with SETCFG, WAIT_ACK and longer frames | COMPLETE [report](../reports/prompt_54.md) |
| [55](55_lane-transport.md) | Add an optional multi-lane SPI transport | COMPLETE [report](../reports/prompt_55.md) |
| [56](56_lane-port.md) | Drive four data lines from ESP32-S3 | COMPLETE [report](../reports/prompt_56.md) |
| [57](57_parallel-cycles.md) | Define the parallel bus port and plan its cycles | COMPLETE [report](../reports/prompt_57.md) |
| [58](58_parallel-legacy.md) | Run the driver over the LAN9252-compatible parallel bus | COMPLETE [report](../reports/prompt_58.md) |
| [59](59_parallel-direct.md) | Use direct mapped access on the parallel bus | COMPLETE [report](../reports/prompt_59.md) |
| [60](60_parallel-port.md) | Drive the parallel bus from ESP32-S3 | COMPLETE [report](../reports/prompt_60.md) |
| [61](61_beckhoff-transport.md) | Add the Beckhoff SPI transport for PDI 0x05 | COMPLETE [report](../reports/prompt_61.md) |
| [62](62_eeprom-emulation.md) | Serve emulated EEPROM requests through the PDI | COMPLETE [report](../reports/prompt_62.md) |
| [63](63_emulation-modes.md) | Boot an emulated EEPROM over the other host interfaces | COMPLETE [report](../reports/prompt_63.md) |
| [64](64_complete-checks.md) | Verify the complete library with every optional function | COMPLETE [report](../reports/prompt_64.md) |
| [86](86_campaign-baseline.md) | Implement the campaign runner and compatibility measurements | COMPLETE [report](../reports/prompt_86.md) |
| [87](87_campaign-options.md) | Implement the optional profiles and equipment procedures | NOT_STARTED |
| [88](88_campaign-rehearsal.md) | Rehearse all cases offline and freeze the HIL bundle | NOT_STARTED |
| [89](89_hil-campaign.md) | Qualify the frozen build in one attended HIL campaign | NOT_STARTED |

## HIL cases under 89

The campaign records outcomes here. These are measurements, outside the
software queue. Keep each result tied to its exact profile and proof.

| Case | Objective | Current state and evidence |
| --- | --- | --- |
| [65](65_fixture-admission.md) | Admit one isolated board and its measurement limits | NOT_STARTED |
| [66](66_wire-capture.md) | Capture the read-only probe on the wire | NOT_STARTED |
| [67](67_startup-capture.md) | Validate a loaded board through the startup recipe | NOT_STARTED |
| [68](68_ram-capture.md) | Verify process RAM transfers in both directions | NOT_STARTED |
| [69](69_manager-capture.md) | Observe SyncManager and mailbox handover with a peer | NOT_STARTED |
| [70](70_interrupt-capture.md) | Measure interrupt service and both watchdogs | NOT_STARTED |
| [71](71_clock-capture.md) | Measure clock reads, SYNC and LATCH | NOT_STARTED |
| [72](72_services-capture.md) | Check timers, pins, PHY status and EEPROM read | NOT_STARTED |
| [73](73_load-recovery.md) | Measure throughput, faults and recovery under load | NOT_STARTED |
| [74](74_profile-evidence.md) | Publish the evidence for one compatibility profile | NOT_STARTED |
| [75](75_phy-capture.md) | Measure loopback, cable tests, mode changes and signal quality | NOT_STARTED |
| [76](76_eeprom-capture.md) | Test one EEPROM word write and one reload | NOT_STARTED |
| [77](77_wake-capture.md) | Measure power transitions and wake causes | NOT_STARTED |
| [78](78_direct-capture.md) | Qualify direct SPI on LAN9253 or LAN9254 | NOT_STARTED |
| [79](79_rates-capture.md) | Measure the faster direct SPI options | NOT_STARTED |
| [80](80_lanes-capture.md) | Measure dual, quad and SQI transfers | NOT_STARTED |
| [81](81_parallel-capture.md) | Qualify one parallel bus configuration | NOT_STARTED |
| [82](82_beckhoff-capture.md) | Qualify Beckhoff SPI on LAN9253 or LAN9254 | NOT_STARTED |
| [83](83_emulation-capture.md) | Observe an emulated EEPROM boot and reload | NOT_STARTED |
| [84](84_digital-capture.md) | Check the digital I/O mode with a network peer | NOT_STARTED |
| [85](85_board-options.md) | Check port routing, media and test pins | NOT_STARTED |

Prompt 57's [`bus-cycles`](../reports/prompt_57.md) covers offline plans for
compatible and direct HBI modes. Prompt 58's [`parallel-legacy`](../reports/prompt_58.md)
verifies compatible HBI with a simulated port. Prompt 59's
[`parallel-direct`](../reports/prompt_59.md) verifies native cycles, full
8 KiB windows, open byte-enable refusals and reset recovery on the simulated
port. Register, clock, MI and buffer effects match SPI `0x82` on LAN9253
and LAN9254 in the tested scenarios. Prompt 60's
[`parallel-port`](../reports/prompt_60.md) covers the ESP32-S3 dual-ALE
adapter with host edge tests for drive direction, interrupted address
phases and WAIT faults, plus target compilation. Physical timing
belongs to case 81 in campaign 89.

Prompt 61's [`beckhoff-spi`](../reports/prompt_61.md) covers the optional
`0x05` transport, one-read startup steps, direct-map parity and the
ESP32-S3 probe. The independent review checked clock and pin refusals,
cyclic transfers, interrupted reads and writes, services and reset recovery.
The original ET1100 framing comparison and physical case 82 remain open.

Prompt 62's [`eeprom-emulation`](../reports/prompt_62.md) covers selector
`000`, boot and runtime responses, and startup after a fresh idle sample.
The independent review verified busy checks between data writes, expiry
without an answer, and invalidation of FIFO recovery after reset.

Prompt 63's [`emulation-modes`](../reports/prompt_63.md) covers all six
selectors, configuration validation and port handoff. The independent
review verified the final CSR tail budget and the external reset gate
across both HBI endpoints. Case 83 owns pre-READY write, upper data byte
and timing measurements.

Prompt 64's [`complete-evidence`](../reports/prompt_64.md) covers the host
option matrix, package consumers and source-omission checks. The inventory
maps each applicable variant to the bench case that owns its remaining
measurement.

Prompt 86's [`campaign-baseline`](../reports/prompt_86.md) prepares
65–74 offline with a frozen compatibility profile, per-trial admission
and restoration, synthetic captures, dispatcher replays and compile-only
firmware. The audit checks pre-transfer mailbox state, independent
watchdog timing, FIFO session counts and recovery on a fresh boot.
Physical rows stay open under 89.
