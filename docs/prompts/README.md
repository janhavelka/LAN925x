# LAN925x implementation plan

[Start or resume](START_HERE.md) · [Common rules](COMMON.md) · [Progress](PROGRESS.md) · [Reports](../reports/index.md)

The result is one portable chip library that firmware such as a sensor node
or field device can build on. It implements every function that LAN9252,
LAN9253 and LAN9254 offer to a host and tests each one inside this
repository. It contains no EtherCAT stack, application state, scheduler,
storage or product command.

- Prompts 3 to 39 build and verify the four-wire SPI `0x80` library. The
  target is the [standalone check](39_standalone-checks.md). It needs no
  board, stack or optional feature.
- [Prompt 40](40_idf-exerciser.md) runs the same cases on an ESP32-S3.
- Prompts 41 to 64 are extensions. Every optional function is a build
  option that is off by default. They cover direct SPI `0x82` (50–54), dual, quad and SQI
  transfers (55, 56), the parallel bus (57–60), Beckhoff SPI (61)
  and EEPROM emulation (62, 63). [Prompt 64](64_complete-checks.md) verifies the
  complete library with all of them.
- [86–88](#campaign-preparation-and-measurement) implement the campaign
  runner and complete the firmware, controls, capture checks and reporting.
  Rehearse all 21 cases before scheduling a board.
- [89](89_hil-campaign.md) is the only attended HIL prompt. Follow the
  [case specifications](#hil-cases) using the prepared build. One campaign
  can include several fixtures with separate admissions and results.
- The [coverage map](COVERAGE.md) assigns each chip function to a prompt.

[SEQUENCE.json](SEQUENCE.json) gives the order and required producer reports.
Only `prompts` are dispatched. `hil_cases` retains the original 65–85
specifications, measurement dependencies and evidence keys.
Prompt numbers from 3 onward changed on 2026-12-22. Older commits use the
previous numbers.

Use the [standalone audit prompt](audit-corrections.md) to review and
correct all eight engineering findings in one offline session. It runs
outside the numbered queue. Physical measurements remain with campaign 89.

## Evidence

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [1](1_profile-audit.md) | Verify silicon profiles and host interfaces | None |

## SPI

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [2](2_spi-discovery.md) | Add bounded SPI transport and read-only discovery | 1 |

## Foundation

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [3](3_chip-inventory.md) | Record every chip register and function in one inventory | 1 |
| [4](4_operation-result.md) | Preserve independent operation and transfer outcomes | 2, 3 |
| [5](5_chip-model.md) | Build a scripted chip model for all host tests | 4 |
| [6](6_host-framing.md) | Share system register framing and timing checks | 4, 5 |
| [7](7_idf-port.md) | Provide an ESP32-S3 SPI port and minimal bring-up app | 6 |

## Access

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [8](8_startup-recipe.md) | Define the closed startup validation recipe | 1, 4 |
| [9](9_access-state.md) | Introduce the controller object and its access states | 5, 8 |
| [10](10_csr-read.md) | Read one core field through a shared access seam | 6, 9 |
| [11](11_verify-compatibility.md) | Validate the loaded configuration before opening SPI 0x80 | 8, 9, 10 |
| [12](12_field-access.md) | Enforce register ownership and read side effects | 3, 11 |
| [13](13_csr-write.md) | Execute checked system and indirect register writes | 10, 12 |
| [14](14_reset-recovery.md) | Provide chip resets and one recovery table | 11, 13 |

## ESC registers

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [15](15_al-dl.md) | Expose link and application register handshakes | 13 |
| [16](16_mappings.md) | Observe SyncManagers and FMMUs and perform owned manager actions | 13 |

## Process RAM

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [17](17_image-window.md) | Define the process RAM window and its partial spans | 11, 16 |
| [18](18_pram-engine.md) | Control FIFO launch, credits, completion and abort | 13, 14, 17 |
| [19](19_fifo-read.md) | Read process RAM through the compatibility FIFO | 18 |
| [20](20_fifo-write.md) | Write process RAM with explicit commitment uncertainty | 18 |
| [21](21_buffer-handoff.md) | Transfer mailbox and process buffers and prove the handoff | 19, 20 |

## Events and clocks

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [22](22_host-irq.md) | Configure host IRQ and acknowledge selected causes | 13 |
| [23](23_al-events.md) | Service one bounded pass of pending AL events | 15, 16, 21, 22 |
| [24](24_watchdogs.md) | Distinguish PDI and process data watchdogs | 13 |
| [25](25_clock-observations.md) | Read coherent distributed and buffer event times | 12 |
| [26](26_sync-pulses.md) | Observe, acknowledge and configure SYNC0 and SYNC1 | 22, 25 |
| [27](27_edge-capture.md) | Configure and consume hardware LATCH captures | 13, 25 |

## Chip services

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [28](28_eeprom-read.md) | Claim and read an external EEPROM window | 13 |
| [29](29_mii-management.md) | Serialize management access to the PHYs | 13 |
| [30](30_phy-status.md) | Observe PHY identity, link and error evidence | 29 |
| [31](31_host-timers.md) | Operate the host timer and observe the free-running counter | 22 |
| [32](32_pin-functions.md) | Operate GPIO and LED functions per package | 13 |
| [33](33_diagnostics.md) | Provide a bounded passive chip snapshot | 15, 16, 22, 24, 25, 30 |

## Consumer proof

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [34](34_stack-access.md) | Prove that a slave stack can sit on the public API | 15, 21, 23, 24, 26, 27, 32 |
| [35](35_portable-consumer.md) | Exercise the public chip API from a standalone client | 14, 28, 31, 32, 33, 34 |

## Test tools

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [36](36_fixture-cases.md) | Build named chip test cases with explicit effects | 35 |
| [37](37_console.md) | Add one bounded test console shared by all examples | 36 |
| [38](38_fixture-runner.md) | Automate chip tests from one host script | 37 |

## Acceptance

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [39](39_standalone-checks.md) | Verify the complete standalone driver | 35, 38 |
| [40](40_idf-exerciser.md) | Run the console and cases on ESP32-S3 | 7, 38 |

## Extensions

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [41](41_arduino-console.md) | Run the console on Arduino-hosted ESP32-S3 | 39 |
| [42](42_config-area.md) | Encode and check the ESC configuration area for every PDI | 8, 39 |
| [43](43_eeprom-maintenance.md) | Write one EEPROM word and request a reload | 14, 28, 39 |
| [44](44_clock-controls.md) | Expose the remaining PDI-owned clock settings | 26, 27, 39 |
| [45](45_phy-mmd.md) | Access reviewed extended PHY registers | 30, 39 |
| [46](46_phy-maintenance.md) | Run loopback, cable tests and PHY mode changes | 14, 30, 39 |
| [47](47_signal-quality.md) | Measure the PHY signal quality on LAN9253 and LAN9254 | 14, 45 |
| [48](48_power-states.md) | Enter and leave low-power states | 21, 22, 30, 39 |
| [49](49_wake-sources.md) | Configure PHY wake sources and PME | 45, 48 |
| [50](50_direct-timing.md) | Plan direct SPI commands and their internal waits | 6, 8, 39 |
| [51](51_direct-reads.md) | Validate and read direct-mapped registers | 11, 12, 50 |
| [52](52_direct-writes.md) | Write direct registers and transfer process images | 21, 51 |
| [53](53_direct-parity.md) | Run the existing suites on both SPI modes | 40, 52 |
| [54](54_direct-rates.md) | Raise the direct SPI rate with SETCFG, WAIT_ACK and longer frames | 53 |
| [55](55_lane-transport.md) | Add an optional multi-lane SPI transport | 21, 54 |
| [56](56_lane-port.md) | Drive four data lines from ESP32-S3 | 7, 55 |
| [57](57_parallel-cycles.md) | Define the parallel bus port and plan its cycles | 6, 8, 39 |
| [58](58_parallel-legacy.md) | Run the driver over the LAN9252-compatible parallel bus | 35, 57 |
| [59](59_parallel-direct.md) | Use direct mapped access on the parallel bus | 53, 58 |
| [60](60_parallel-port.md) | Drive the parallel bus from ESP32-S3 | 7, 59 |
| [61](61_beckhoff-transport.md) | Add the Beckhoff SPI transport for PDI 0x05 | 53 |
| [62](62_eeprom-emulation.md) | Serve emulated EEPROM requests through the PDI | 14, 23, 39 |
| [63](63_emulation-modes.md) | Boot an emulated EEPROM over the other host interfaces | 42, 59, 61, 62 |
| [64](64_complete-checks.md) | Verify the complete library with every optional function | 41, 42, 43, 44, 46, 47, 49, 56, 60, 62, 63 |

## Campaign preparation and measurement

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [86](86_campaign-baseline.md) | Implement the campaign runner and compatibility measurements | 64 |
| [87](87_campaign-options.md) | Implement the optional profiles and equipment procedures | 86 |
| [88](88_campaign-rehearsal.md) | Rehearse all cases offline and freeze the HIL bundle | 87 |
| [89](89_hil-campaign.md) | Qualify the frozen build in one attended HIL campaign | 88 |

## HIL cases

The original 65–85 identifiers are case specifications under 89. These
dependencies apply *within* the campaign after 88. Each case retains its
own evidence and exclusions. None is a separate runner prompt.

| Case | Objective | Depends on |
| --- | --- | --- |
| [65](65_fixture-admission.md) | Admit one isolated board and its measurement limits | 7 |
| [66](66_wire-capture.md) | Capture the read-only probe on the wire | 65 |
| [67](67_startup-capture.md) | Validate a loaded board through the startup recipe | 11, 66 |
| [68](68_ram-capture.md) | Verify process RAM transfers in both directions | 21, 40, 67 |
| [69](69_manager-capture.md) | Observe SyncManager and mailbox handover with a peer | 23, 68 |
| [70](70_interrupt-capture.md) | Measure interrupt service and both watchdogs | 23, 24, 40, 67 |
| [71](71_clock-capture.md) | Measure clock reads, SYNC and LATCH | 40, 44, 67 |
| [72](72_services-capture.md) | Check timers, pins, PHY status and EEPROM read | 28, 30, 31, 32, 40, 67 |
| [73](73_load-recovery.md) | Measure throughput, faults and recovery under load | 14, 68 |
| [74](74_profile-evidence.md) | Publish the evidence for one compatibility profile | 39, 66, 67, 68, 69, 70, 73 |
| [75](75_phy-capture.md) | Measure loopback, cable tests, mode changes and signal quality | 46, 47, 72 |
| [76](76_eeprom-capture.md) | Test one EEPROM word write and one reload | 43, 72 |
| [77](77_wake-capture.md) | Measure power transitions and wake causes | 40, 49, 67 |
| [78](78_direct-capture.md) | Qualify direct SPI on LAN9253 or LAN9254 | 40, 53, 65 |
| [79](79_rates-capture.md) | Measure the faster direct SPI options | 54, 78 |
| [80](80_lanes-capture.md) | Measure dual, quad and SQI transfers | 40, 56, 67 |
| [81](81_parallel-capture.md) | Qualify one parallel bus configuration | 40, 60, 65 |
| [82](82_beckhoff-capture.md) | Qualify Beckhoff SPI on LAN9253 or LAN9254 | 40, 61, 65 |
| [83](83_emulation-capture.md) | Observe an emulated EEPROM boot and reload | 40, 62, 65 |
| [84](84_digital-capture.md) | Check the digital I/O mode with a network peer | 42, 65 |
| [85](85_board-options.md) | Check port routing, media and test pins | 65 |
