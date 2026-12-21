# LAN925x implementation plan

[Start or resume](START_HERE.md) · [Common rules](COMMON.md) · [Progress](PROGRESS.md) · [Reports](../reports/index.md)

Use the [coverage map](COVERAGE.md) to choose a feature and its tests.
The portable capabilities and RAM helpers predate the plan. Stages 1 and 2
retain their original reports. Work through the dependency chain for the
requested feature. Each row is a separate handoff.

- The compatibility path can reach the [standalone check](52_standalone-checks.md)
  without direct mode, maintenance, a board or a stack. The host client
  needs no SDK. Package verification still uses the required build tools.
- Direct SPI, development boards and fixture models have separate evidence.
  Stages 53–57 exercise alternative interfaces in tests only.
- Hardware starts at [fixture admission](58_fixture-admission.md). Stage 78
  records a compatibility baseline. Each optional case keeps its own result.
- Use the independent [scope review](../scope-prompts/README.md) to look
  for misplaced policy or mandatory dependencies.

[SEQUENCE.json](SEQUENCE.json) gives the order and required producer reports.

## Evidence

| Stage | Objective | Depends on |
| --- | --- | --- |
| [1](1_profile-audit.md) | Verify silicon profiles and host interfaces | None |

## SPI

| Stage | Objective | Depends on |
| --- | --- | --- |
| [2](2_spi-discovery.md) | Add bounded SPI transport and read-only discovery | 1 |

## Transport

| Stage | Objective | Depends on |
| --- | --- | --- |
| [3](3_operation-result.md) | Preserve independent operation and transfer outcomes | 2 |
| [4](4_host-framing.md) | Share system register framing and timing checks | 3 |
| [5](5_startup-recipe.md) | Define the closed startup validation recipe | 1, 3 |
| [6](6_access-state.md) | Bind readiness to one device and reset generation | 3, 5 |

## Compatibility

| Stage | Objective | Depends on |
| --- | --- | --- |
| [7](7_csr-read.md) | Read one indirect core field under exclusive ownership | 4, 6 |
| [8](8_verify-compatibility.md) | Validate the loaded configuration before opening SPI 0x80 | 5, 6, 7 |
| [9](9_field-access.md) | Enforce register ownership and read side effects | 8 |
| [10](10_csr-write.md) | Execute checked system and indirect register writes | 7, 9 |
| [11](11_reset-recovery.md) | Separate hardware invalidation and chip reset operations | 8, 10 |

## ESC registers

| Stage | Objective | Depends on |
| --- | --- | --- |
| [12](12_al-dl.md) | Expose link and application register handshakes | 10 |
| [13](13_sync-managers.md) | Observe SyncManagers and perform owned acknowledgements | 10 |
| [14](14_fmmu.md) | Decode logical and physical mapping windows | 9 |

## Process RAM

| Stage | Objective | Depends on |
| --- | --- | --- |
| [15](15_image-window.md) | Check a caller-approved single-buffer window | 8, 13 |
| [16](16_pram-engine.md) | Control FIFO launch, credits, completion and abort | 10, 11, 15 |
| [17](17_fifo-read.md) | Read a complete image through the compatibility FIFO | 16 |
| [18](18_fifo-write.md) | Write an image with explicit commitment uncertainty | 16 |
| [19](19_mailbox-buffer.md) | Transfer one owner-authorized mailbox buffer | 13, 17, 18 |
| [20](20_handoff-faults.md) | Exercise image handoff against an independent memory model | 17, 18, 19 |

## Events and clocks

| Stage | Objective | Depends on |
| --- | --- | --- |
| [21](21_host-irq.md) | Configure host IRQ and acknowledge selected causes | 10 |
| [22](22_al-events.md) | Service one bounded pass of pending AL events | 12, 13, 20, 21 |
| [23](23_watchdogs.md) | Distinguish PDI and process data watchdogs | 22 |
| [24](24_clock-observations.md) | Read coherent distributed and buffer event times | 9 |
| [25](25_sync-pulses.md) | Inspect and acknowledge SYNC0 and SYNC1 | 21, 24 |
| [26](26_edge-capture.md) | Configure and consume hardware LATCH captures | 10, 24 |
| [27](27_clock-controls.md) | Gate PDI-owned clock and cyclic unit controls | 10, 25, 26 |

## EEPROM and PHY

| Stage | Objective | Depends on |
| --- | --- | --- |
| [28](28_eeprom-read.md) | Claim and read an external EEPROM window | 10 |
| [29](29_eeprom-maintenance.md) | Isolate EEPROM word changes and reload effects | 11, 28 |
| [30](30_mii-management.md) | Serialize management access to the two on-chip PHYs | 10 |
| [31](31_phy-status.md) | Observe PHY identity, link and error evidence | 30 |
| [32](32_phy-mmd.md) | Access reviewed MMD fields and report signal quality | 30, 31 |
| [33](33_phy-maintenance.md) | Bound loopback, cable tests and PHY controls | 11, 31, 32 |

## Chip services

| Stage | Objective | Depends on |
| --- | --- | --- |
| [34](34_host-timers.md) | Operate the host timer and observe the free-running counter | 10, 21 |
| [35](35_pin-functions.md) | Validate muxed GPIO and LED functions per package | 10, 13 |
| [36](36_power-states.md) | Control explicit power transitions and revalidate after wake | 11, 21, 31 |
| [37](37_wake-sources.md) | Configure supported PHY wake sources and inspect PME | 32, 36 |
| [38](38_diagnostics.md) | Provide bounded passive chip diagnostics | 12, 14, 21, 23, 24, 31 |

## Direct SPI

| Stage | Objective | Depends on |
| --- | --- | --- |
| [39](39_direct-timing.md) | Preflight direct SPI instructions and internal timing | 4, 5 |
| [40](40_direct-validation.md) | Bootstrap and validate direct register reads | 8, 9, 39 |
| [41](41_direct-writes.md) | Serialize direct writes and posted effects | 10, 40 |
| [42](42_direct-images.md) | Transfer authorized direct process images | 15, 20, 41 |
| [43](43_direct-parity.md) | Verify the enabled direct subset across consumers | 22, 23, 25, 26, 38, 42 |

## In-repository tools

| Stage | Objective | Depends on |
| --- | --- | --- |
| [44](44_portable-consumer.md) | Exercise the public chip API from a standalone client | 11, 14, 19, 20, 22, 23, 25, 26, 34, 38 |
| [45](45_fixture-cases.md) | Build a chip exerciser with explicit access limits | 44 |
| [46](46_console-parser.md) | Add a shared bounded diagnostic CLI for examples | 44 |
| [47](47_console-operations.md) | Expose chip operations and self-tests in the shared CLI | 45, 46 |
| [48](48_fixture-runner.md) | Automate repeatable chip tests and evidence capture | 47 |
| [49](49_idf-port.md) | Prove a finite synchronous ESP-IDF SPI adapter | 4, 11, 45 |
| [50](50_idf-exerciser.md) | Build a native ESP32-S3 chip exerciser and console | 48, 49 |
| [51](51_arduino-console.md) | Build the same diagnostics for an Arduino-hosted S3 | 47 |
| [52](52_standalone-checks.md) | Verify the standalone driver and optional tool boundary | 44, 48 |

## Optional fixture models

| Stage | Objective | Depends on |
| --- | --- | --- |
| [53](53_serial-variants.md) | Model dual, quad and SQI transfers on a test fixture | 4, 45 |
| [54](54_beckhoff-vectors.md) | Model the distinct Beckhoff SPI interface | 45 |
| [55](55_parallel-vectors.md) | Model the parallel host bus variants and strobes | 45 |
| [56](56_emulation-vectors.md) | Exercise EEPROM emulation handshakes in a fixture model | 9, 45 |
| [57](57_digital-vectors.md) | Model the standalone digital I/O PDI | 45 |

## Fixture and compatibility measurements

| Stage | Objective | Depends on |
| --- | --- | --- |
| [58](58_fixture-admission.md) | Admit one isolated board and its measurement limits | 48 |
| [59](59_wire-capture.md) | Compare compatibility startup and read instructions | 58 |
| [60](60_startup-capture.md) | Verify the fitted image and compatible core on a live board | 59 |
| [61](61_ram-capture.md) | Verify guarded process RAM transfers on the wire | 20, 60 |
| [62](62_manager-capture.md) | Observe SyncManager, FMMU and mailbox buffer handovers | 14, 19, 61 |
| [63](63_interrupt-capture.md) | Measure IRQ handling and the two watchdogs independently | 23, 60 |
| [64](64_clock-capture.md) | Measure distributed clock reads, SYNC and LATCH | 25, 26, 27, 60 |
| [65](65_load-recovery.md) | Measure throughput, faults and reinitialization under load | 11, 61 |

## Optional physical cases

| Stage | Objective | Depends on |
| --- | --- | --- |
| [66](66_pins-capture.md) | Observe host timers and permitted GPIO and LED routing | 34, 35, 60 |
| [67](67_phy-capture.md) | Measure integrated PHY controls and diagnostics | 33, 60 |
| [68](68_eeprom-capture.md) | Validate one explicitly authorized EEPROM maintenance operation | 29, 60 |
| [69](69_wake-capture.md) | Qualify power transitions and selected wake causes | 37, 60 |
| [70](70_direct-capture.md) | Qualify a bounded direct SPI profile on LAN9253 or LAN9254 | 43, 58 |
| [71](71_lanes-capture.md) | Measure selected dual, quad and SQI bus cycles | 53, 58 |
| [72](72_beckhoff-capture.md) | Measure a Beckhoff SPI fixture transaction | 54, 58 |
| [73](73_parallel-capture.md) | Measure one supported parallel wiring and bus mode | 55, 58 |
| [74](74_emulation-capture.md) | Observe emulated boot and reload on an isolated board | 56, 58 |
| [75](75_digital-capture.md) | Verify the standalone digital I/O pins with a test peer | 57, 58 |
| [76](76_port-routing.md) | Verify port routing, link modes and medium options | 58 |
| [77](77_test-pins.md) | Check manufacturing test access and pin isolation | 58 |

## Profile acceptance

| Stage | Objective | Depends on |
| --- | --- | --- |
| [78](78_profile-evidence.md) | Publish bounded evidence for one compatibility profile | 52, 60, 61, 65 |
