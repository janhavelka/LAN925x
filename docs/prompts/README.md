# LAN925x qualification plan

[Start or resume](START_HERE.md) · [Common rules](COMMON.md) · [Progress](PROGRESS.md) · [Feature map](COVERAGE.md)

The [standalone checks](../../CONTRIBUTING.md#standalone-acceptance),
[all-options results](../reports/prompt_64.md) and [baseline runner](../reports/prompt_86.md)
are available. The [report index](../reports/index.md) preserves the
completed software evidence and output names. Each result applies to
the scope and revision recorded in that report.

## Campaign preparation and measurement

Only entries in `prompts` in [SEQUENCE.json](SEQUENCE.json) can be
dispatched. The [first rehearsal](../reports/prompt_88.md) covered the
file-based workflow. Implement the remaining tools in 89–92 and rehearse
the integrated workflow offline in 93. Review each step before the next.
Stop unattended work after 93. Prompt 94 requires a separate attended
session and explicit permission for each setup.

| Prompt | Objective | Depends on |
| --- | --- | --- |
| [87](87_campaign-options.md) | Implement the optional profiles and equipment procedures | None |
| [88](88_campaign-rehearsal.md) | Rehearse all cases offline and freeze the HIL bundle | 87 |
| [89](89_fixture-configuration.md) | Prepare private fixture declarations and verify the firmware build | 88 |
| [90](90_campaign-transport.md) | Connect the campaign runner to a bounded serial transport | 89 |
| [91](91_equipment-adapters.md) | Collect independent equipment and peer observations | 90 |
| [92](92_operator-workflow.md) | Guide the operator through approvals, execution and recovery | 91 |
| [93](93_integrated-rehearsal.md) | Rehearse the complete operator workflow and freeze the tested bundle | 92 |
| [94](94_hil-campaign.md) | Qualify the frozen build in one attended HIL campaign | 93 |

## HIL cases

The `94_case-*` files are procedures within campaign 94. The numbers
65–85 are stable case IDs used in the inventory, test vectors and reports.
They do not determine the dispatch order. Dependencies below 65 refer to
[completed software reports](../reports/index.md). Dependencies between
cases apply inside the campaign. Record evidence and exclusions for
each case separately.

| Case | Objective | Depends on |
| --- | --- | --- |
| [65](94_case-65-fixture-admission.md) | Admit one isolated board and its measurement limits | 7 |
| [66](94_case-66-wire-capture.md) | Capture the read-only probe on the wire | 65 |
| [67](94_case-67-startup-capture.md) | Validate a loaded board through the startup recipe | 11, 66 |
| [68](94_case-68-ram-capture.md) | Verify process RAM transfers in both directions | 21, 40, 67 |
| [69](94_case-69-manager-capture.md) | Observe SyncManager and mailbox handover with a peer | 23, 68 |
| [70](94_case-70-interrupt-capture.md) | Measure interrupt service and both watchdogs | 23, 24, 40, 67 |
| [71](94_case-71-clock-capture.md) | Measure clock reads, SYNC and LATCH | 40, 44, 67 |
| [72](94_case-72-services-capture.md) | Check timers, pins, PHY status and EEPROM read | 28, 30, 31, 32, 40, 67 |
| [73](94_case-73-load-recovery.md) | Measure throughput, faults and recovery under load | 14, 68 |
| [74](94_case-74-profile-evidence.md) | Publish the evidence for one compatibility profile | 39, 66, 67, 68, 69, 70, 73 |
| [75](94_case-75-phy-capture.md) | Measure loopback, cable tests, mode changes and signal quality | 46, 47, 72 |
| [76](94_case-76-eeprom-capture.md) | Test one EEPROM word write and one reload | 43, 72 |
| [77](94_case-77-wake-capture.md) | Measure power transitions and wake causes | 40, 49, 67 |
| [78](94_case-78-direct-capture.md) | Qualify direct SPI on LAN9253 or LAN9254 | 40, 53, 65 |
| [79](94_case-79-rates-capture.md) | Measure the faster direct SPI options | 54, 78 |
| [80](94_case-80-lanes-capture.md) | Measure dual, quad and SQI transfers | 40, 56, 67 |
| [81](94_case-81-parallel-capture.md) | Qualify one parallel bus configuration | 40, 60, 65 |
| [82](94_case-82-beckhoff-capture.md) | Qualify Beckhoff SPI on LAN9253 or LAN9254 | 40, 61, 65 |
| [83](94_case-83-emulation-capture.md) | Observe an emulated EEPROM boot and reload | 40, 62, 65 |
| [84](94_case-84-digital-capture.md) | Check the digital I/O mode with a network peer | 42, 65 |
| [85](94_case-85-board-options.md) | Check port routing, media and test pins | 65 |
