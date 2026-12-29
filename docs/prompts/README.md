# LAN925x qualification plan

[Start or resume](START_HERE.md) · [Common rules](COMMON.md) · [Progress](PROGRESS.md) · [Feature map](COVERAGE.md)

The [standalone checks](../../CONTRIBUTING.md#standalone-acceptance),
[all-options results](../reports/prompt_64.md) and [baseline runner](../reports/prompt_86.md)
are available. The [report index](../reports/index.md) preserves the
completed software evidence and output names. Each result applies to
the scope and revision recorded in that report.

## Campaign preparation and measurement

Only the three entries in `prompts` in [SEQUENCE.json](SEQUENCE.json)
can be dispatched. Resolve the outstanding software work and rehearse
all 21 cases offline before scheduling equipment. Stop unattended work
after 88. Prompt 89 requires a separate attended session and explicit
permission for each setup.

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [87](87_campaign-options.md) | Implement the optional profiles and equipment procedures | None |
| [88](88_campaign-rehearsal.md) | Rehearse all cases offline and freeze the HIL bundle | 87 |
| [89](89_hil-campaign.md) | Qualify the frozen build in one attended HIL campaign | 88 |

## HIL cases

Case IDs 65–85 belong to campaign 89. Dependencies below 65 refer to
[completed software reports](../reports/index.md). Dependencies between
cases apply inside the campaign. Record evidence and exclusions for
each case separately.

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
