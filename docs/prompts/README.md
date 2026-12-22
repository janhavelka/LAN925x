# LAN925x implementation plan

[Start or resume](START_HERE.md) · [Common rules](COMMON.md) · [Progress](PROGRESS.md) · [Reports](../reports/index.md)

The result is one portable chip library that firmware such as a sensor node
or field device can build on. It gives that firmware every chip operation it
needs and tests each one inside this repository. It contains no EtherCAT
stack, application state, scheduler, storage or product command.

- Stages 3 to 39 build and verify the four-wire SPI `0x80` library. The
  target is the [standalone check](39_standalone-checks.md). It needs no
  board, stack or optional feature.
- [Stage 40](40_idf-exerciser.md) runs the same cases on an ESP32-S3.
- Stages 41 to 54 are extensions. Each one can be omitted. Direct SPI
  `0x82` is stages 48 to 51.
- Stages 55 to 71 use a board. Their dependencies are short, so
  [fixture admission](55_fixture-admission.md) and the first
  [wire capture](56_wire-capture.md) can follow stage 7. Find electrical
  problems there before most of the driver exists.
- The [coverage map](COVERAGE.md) assigns each chip function to a stage.
  The independent [scope review](../scope-prompts/README.md) looks for
  misplaced policy.

[SEQUENCE.json](SEQUENCE.json) gives the order and required producer reports.
Stage numbers from 3 onward changed on 2026-12-22. Older commits use the
previous numbers.

## Evidence

| Stage | Objective | Depends on |
| --- | --- | --- |
| [1](1_profile-audit.md) | Verify silicon profiles and host interfaces | None |

## SPI

| Stage | Objective | Depends on |
| --- | --- | --- |
| [2](2_spi-discovery.md) | Add bounded SPI transport and read-only discovery | 1 |

## Foundation

| Stage | Objective | Depends on |
| --- | --- | --- |
| [3](3_chip-inventory.md) | Record every chip register and function in one inventory | 1 |
| [4](4_operation-result.md) | Preserve independent operation and transfer outcomes | 2, 3 |
| [5](5_chip-model.md) | Build a scripted chip model for all host tests | 4 |
| [6](6_host-framing.md) | Share system register framing and timing checks | 4, 5 |
| [7](7_idf-port.md) | Provide an ESP32-S3 SPI port and minimal bring-up app | 6 |

## Access

| Stage | Objective | Depends on |
| --- | --- | --- |
| [8](8_startup-recipe.md) | Define the closed startup validation recipe | 1, 4 |
| [9](9_access-state.md) | Introduce the controller object and its access states | 5, 8 |
| [10](10_csr-read.md) | Read one core field through a shared access seam | 6, 9 |
| [11](11_verify-compatibility.md) | Validate the loaded configuration before opening SPI 0x80 | 8, 9, 10 |
| [12](12_field-access.md) | Enforce register ownership and read side effects | 3, 11 |
| [13](13_csr-write.md) | Execute checked system and indirect register writes | 10, 12 |
| [14](14_reset-recovery.md) | Provide chip resets and one recovery table | 11, 13 |

## ESC registers

| Stage | Objective | Depends on |
| --- | --- | --- |
| [15](15_al-dl.md) | Expose link and application register handshakes | 13 |
| [16](16_mappings.md) | Observe SyncManagers and FMMUs and perform owned manager actions | 13 |

## Process RAM

| Stage | Objective | Depends on |
| --- | --- | --- |
| [17](17_image-window.md) | Define the process RAM window and its partial spans | 11, 16 |
| [18](18_pram-engine.md) | Control FIFO launch, credits, completion and abort | 13, 14, 17 |
| [19](19_fifo-read.md) | Read process RAM through the compatibility FIFO | 18 |
| [20](20_fifo-write.md) | Write process RAM with explicit commitment uncertainty | 18 |
| [21](21_buffer-handoff.md) | Transfer mailbox and process buffers and prove the handoff | 19, 20 |

## Events and clocks

| Stage | Objective | Depends on |
| --- | --- | --- |
| [22](22_host-irq.md) | Configure host IRQ and acknowledge selected causes | 13 |
| [23](23_al-events.md) | Service one bounded pass of pending AL events | 15, 16, 21, 22 |
| [24](24_watchdogs.md) | Distinguish PDI and process data watchdogs | 13 |
| [25](25_clock-observations.md) | Read coherent distributed and buffer event times | 12 |
| [26](26_sync-pulses.md) | Observe, acknowledge and configure SYNC0 and SYNC1 | 22, 25 |
| [27](27_edge-capture.md) | Configure and consume hardware LATCH captures | 13, 25 |

## Chip services

| Stage | Objective | Depends on |
| --- | --- | --- |
| [28](28_eeprom-read.md) | Claim and read an external EEPROM window | 13 |
| [29](29_mii-management.md) | Serialize management access to the PHYs | 13 |
| [30](30_phy-status.md) | Observe PHY identity, link and error evidence | 29 |
| [31](31_host-timers.md) | Operate the host timer and observe the free-running counter | 22 |
| [32](32_pin-functions.md) | Operate GPIO and LED functions per package | 13 |
| [33](33_diagnostics.md) | Provide a bounded passive chip snapshot | 15, 16, 22, 24, 25, 30 |

## Consumer proof

| Stage | Objective | Depends on |
| --- | --- | --- |
| [34](34_stack-access.md) | Prove that a slave stack can sit on the public API | 15, 21, 23, 24, 26, 27 |
| [35](35_portable-consumer.md) | Exercise the public chip API from a standalone client | 14, 28, 31, 32, 33, 34 |

## Test tools

| Stage | Objective | Depends on |
| --- | --- | --- |
| [36](36_fixture-cases.md) | Build named chip test cases with explicit effects | 35 |
| [37](37_console.md) | Add one bounded test console shared by all examples | 36 |
| [38](38_fixture-runner.md) | Automate chip tests from one host script | 37 |

## Acceptance

| Stage | Objective | Depends on |
| --- | --- | --- |
| [39](39_standalone-checks.md) | Verify the complete standalone driver | 35, 38 |
| [40](40_idf-exerciser.md) | Run the console and cases on ESP32-S3 | 7, 38 |

## Extensions

| Stage | Objective | Depends on |
| --- | --- | --- |
| [41](41_arduino-console.md) | Run the console on Arduino-hosted ESP32-S3 | 37 |
| [42](42_eeprom-maintenance.md) | Write one EEPROM word and request a reload | 14, 28 |
| [43](43_clock-controls.md) | Expose the remaining PDI-owned clock settings | 26, 27 |
| [44](44_phy-mmd.md) | Access reviewed extended PHY registers | 30 |
| [45](45_phy-maintenance.md) | Run loopback, cable tests and PHY mode changes | 14, 30 |
| [46](46_power-states.md) | Enter and leave low-power states | 14, 22, 30 |
| [47](47_wake-sources.md) | Configure PHY wake sources and PME | 44, 46 |
| [48](48_direct-timing.md) | Plan direct SPI commands and their internal waits | 6, 8 |
| [49](49_direct-reads.md) | Validate and read direct-mapped registers | 11, 12, 48 |
| [50](50_direct-writes.md) | Write direct registers and transfer process images | 21, 49 |
| [51](51_direct-parity.md) | Run the existing suites on both SPI modes | 40, 50 |
| [52](52_eeprom-emulation.md) | Serve emulated EEPROM requests through the PDI | 14, 23 |
| [53](53_lane-transport.md) | Add an optional multi-lane SPI transport | 21 |
| [54](54_lane-port.md) | Drive four data lines from ESP32-S3 | 7, 53 |

## Bench

| Stage | Objective | Depends on |
| --- | --- | --- |
| [55](55_fixture-admission.md) | Admit one isolated board and its measurement limits | 7 |
| [56](56_wire-capture.md) | Capture the read-only probe on the wire | 55 |
| [57](57_startup-capture.md) | Validate a loaded board through the startup recipe | 11, 56 |
| [58](58_ram-capture.md) | Verify process RAM transfers in both directions | 21, 40, 57 |
| [59](59_manager-capture.md) | Observe SyncManager and mailbox handover with a peer | 23, 58 |
| [60](60_interrupt-capture.md) | Measure interrupt service and both watchdogs | 23, 24, 40, 57 |
| [61](61_clock-capture.md) | Measure clock reads, SYNC and LATCH | 40, 43, 57 |
| [62](62_services-capture.md) | Check timers, pins, PHY status and EEPROM read | 28, 30, 31, 32, 40, 57 |
| [63](63_load-recovery.md) | Measure throughput, faults and recovery under load | 14, 58 |
| [64](64_profile-evidence.md) | Publish the evidence for one compatibility profile | 39, 56, 57, 58, 59, 60, 63 |
| [65](65_phy-capture.md) | Measure loopback, cable tests and mode changes | 45, 62 |
| [66](66_eeprom-capture.md) | Test one EEPROM word write and one reload | 42, 62 |
| [67](67_wake-capture.md) | Measure power transitions and wake causes | 40, 47, 57 |
| [68](68_direct-capture.md) | Qualify direct SPI on LAN9253 or LAN9254 | 40, 51, 55 |
| [69](69_lanes-capture.md) | Measure dual, quad and SQI transfers | 40, 54, 57 |
| [70](70_emulation-capture.md) | Observe an emulated EEPROM boot and reload | 40, 52, 55 |
| [71](71_board-options.md) | Check port routing, media and test pins | 55 |
