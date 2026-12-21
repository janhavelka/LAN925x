# LAN925x implementation progress

Use the [report format](../reports/index.md) for started work. Verify the tested scope before reuse.

| Stage | Objective | Current state and evidence |
| --- | --- | --- |
| [1](1_profile-audit.md) | Verify silicon profiles and host interfaces | COMPLETE [report](../reports/prompt_1.md) |
| [2](2_spi-discovery.md) | Add bounded SPI transport and read-only discovery | COMPLETE [report](../reports/prompt_2.md) |
| [3](3_operation-result.md) | Preserve independent operation and transfer outcomes | NOT_STARTED |
| [4](4_host-framing.md) | Share system register framing and timing checks | NOT_STARTED |
| [5](5_startup-recipe.md) | Define the closed startup validation recipe | NOT_STARTED |
| [6](6_access-state.md) | Bind readiness to one device and reset generation | NOT_STARTED |
| [7](7_csr-read.md) | Read one indirect core field under exclusive ownership | NOT_STARTED |
| [8](8_verify-compatibility.md) | Validate the loaded configuration before opening SPI 0x80 | NOT_STARTED |
| [9](9_field-access.md) | Enforce register ownership and read side effects | NOT_STARTED |
| [10](10_csr-write.md) | Execute checked system and indirect register writes | NOT_STARTED |
| [11](11_reset-recovery.md) | Separate hardware invalidation and chip reset operations | NOT_STARTED |
| [12](12_al-dl.md) | Expose link and application register handshakes | NOT_STARTED |
| [13](13_sync-managers.md) | Observe SyncManagers and perform owned acknowledgements | NOT_STARTED |
| [14](14_fmmu.md) | Decode logical and physical mapping windows | NOT_STARTED |
| [15](15_image-window.md) | Check a caller-approved single-buffer window | NOT_STARTED |
| [16](16_pram-engine.md) | Control FIFO launch, credits, completion and abort | NOT_STARTED |
| [17](17_fifo-read.md) | Read a complete image through the compatibility FIFO | NOT_STARTED |
| [18](18_fifo-write.md) | Write an image with explicit commitment uncertainty | NOT_STARTED |
| [19](19_mailbox-buffer.md) | Transfer one owner-authorized mailbox buffer | NOT_STARTED |
| [20](20_handoff-faults.md) | Exercise image handoff against an independent memory model | NOT_STARTED |
| [21](21_host-irq.md) | Configure host IRQ and acknowledge selected causes | NOT_STARTED |
| [22](22_al-events.md) | Service one bounded pass of pending AL events | NOT_STARTED |
| [23](23_watchdogs.md) | Distinguish PDI and process data watchdogs | NOT_STARTED |
| [24](24_clock-observations.md) | Read coherent distributed and buffer event times | NOT_STARTED |
| [25](25_sync-pulses.md) | Inspect and acknowledge SYNC0 and SYNC1 | NOT_STARTED |
| [26](26_edge-capture.md) | Configure and consume hardware LATCH captures | NOT_STARTED |
| [27](27_clock-controls.md) | Gate PDI-owned clock and cyclic unit controls | NOT_STARTED |
| [28](28_eeprom-read.md) | Claim and read an external EEPROM window | NOT_STARTED |
| [29](29_eeprom-maintenance.md) | Isolate EEPROM word changes and reload effects | NOT_STARTED |
| [30](30_mii-management.md) | Serialize management access to the two on-chip PHYs | NOT_STARTED |
| [31](31_phy-status.md) | Observe PHY identity, link and error evidence | NOT_STARTED |
| [32](32_phy-mmd.md) | Access reviewed MMD fields and report signal quality | NOT_STARTED |
| [33](33_phy-maintenance.md) | Bound loopback, cable tests and PHY controls | NOT_STARTED |
| [34](34_host-timers.md) | Operate the host timer and observe the free-running counter | NOT_STARTED |
| [35](35_pin-functions.md) | Validate muxed GPIO and LED functions per package | NOT_STARTED |
| [36](36_power-states.md) | Control explicit power transitions and revalidate after wake | NOT_STARTED |
| [37](37_wake-sources.md) | Configure supported PHY wake sources and inspect PME | NOT_STARTED |
| [38](38_diagnostics.md) | Provide bounded passive chip diagnostics | NOT_STARTED |
| [39](39_direct-timing.md) | Preflight direct SPI instructions and internal timing | NOT_STARTED |
| [40](40_direct-validation.md) | Bootstrap and validate direct register reads | NOT_STARTED |
| [41](41_direct-writes.md) | Serialize direct writes and posted effects | NOT_STARTED |
| [42](42_direct-images.md) | Transfer authorized direct process images | NOT_STARTED |
| [43](43_direct-parity.md) | Verify the enabled direct subset across consumers | NOT_STARTED |
| [44](44_portable-consumer.md) | Exercise the public chip API from a standalone client | NOT_STARTED |
| [45](45_fixture-cases.md) | Build a chip exerciser with explicit access limits | NOT_STARTED |
| [46](46_console-parser.md) | Add a shared bounded diagnostic CLI for examples | NOT_STARTED |
| [47](47_console-operations.md) | Expose chip operations and self-tests in the shared CLI | NOT_STARTED |
| [48](48_fixture-runner.md) | Automate repeatable chip tests and evidence capture | NOT_STARTED |
| [49](49_idf-port.md) | Prove a finite synchronous ESP-IDF SPI adapter | NOT_STARTED |
| [50](50_idf-exerciser.md) | Build a native ESP32-S3 chip exerciser and console | NOT_STARTED |
| [51](51_arduino-console.md) | Build the same diagnostics for an Arduino-hosted S3 | NOT_STARTED |
| [52](52_standalone-checks.md) | Verify the standalone driver and optional tool boundary | NOT_STARTED |
| [53](53_serial-variants.md) | Model dual, quad and SQI transfers on a test fixture | NOT_STARTED |
| [54](54_beckhoff-vectors.md) | Model the distinct Beckhoff SPI interface | NOT_STARTED |
| [55](55_parallel-vectors.md) | Model the parallel host bus variants and strobes | NOT_STARTED |
| [56](56_emulation-vectors.md) | Exercise EEPROM emulation handshakes in a fixture model | NOT_STARTED |
| [57](57_digital-vectors.md) | Model the standalone digital I/O PDI | NOT_STARTED |
| [58](58_fixture-admission.md) | Admit one isolated board and its measurement limits | NOT_STARTED |
| [59](59_wire-capture.md) | Compare compatibility startup and read instructions | NOT_STARTED |
| [60](60_startup-capture.md) | Verify the fitted image and compatible core on a live board | NOT_STARTED |
| [61](61_ram-capture.md) | Verify guarded process RAM transfers on the wire | NOT_STARTED |
| [62](62_manager-capture.md) | Observe SyncManager, FMMU and mailbox buffer handovers | NOT_STARTED |
| [63](63_interrupt-capture.md) | Measure IRQ handling and the two watchdogs independently | NOT_STARTED |
| [64](64_clock-capture.md) | Measure distributed clock reads, SYNC and LATCH | NOT_STARTED |
| [65](65_load-recovery.md) | Measure throughput, faults and reinitialization under load | NOT_STARTED |
| [66](66_pins-capture.md) | Observe host timers and permitted GPIO and LED routing | NOT_STARTED |
| [67](67_phy-capture.md) | Measure integrated PHY controls and diagnostics | NOT_STARTED |
| [68](68_eeprom-capture.md) | Validate one explicitly authorized EEPROM maintenance operation | NOT_STARTED |
| [69](69_wake-capture.md) | Qualify power transitions and selected wake causes | NOT_STARTED |
| [70](70_direct-capture.md) | Qualify a bounded direct SPI profile on LAN9253 or LAN9254 | NOT_STARTED |
| [71](71_lanes-capture.md) | Measure selected dual, quad and SQI bus cycles | NOT_STARTED |
| [72](72_beckhoff-capture.md) | Measure a Beckhoff SPI fixture transaction | NOT_STARTED |
| [73](73_parallel-capture.md) | Measure one supported parallel wiring and bus mode | NOT_STARTED |
| [74](74_emulation-capture.md) | Observe emulated boot and reload on an isolated board | NOT_STARTED |
| [75](75_digital-capture.md) | Verify the standalone digital I/O pins with a test peer | NOT_STARTED |
| [76](76_port-routing.md) | Verify port routing, link modes and medium options | NOT_STARTED |
| [77](77_test-pins.md) | Check manufacturing test access and pin isolation | NOT_STARTED |
| [78](78_profile-evidence.md) | Publish bounded evidence for one compatibility profile | NOT_STARTED |
