# Campaign progress

The [report index](../reports/index.md) records completed software work
through 64 and the baseline runner in 86. Keep active work and case
results here. See the [report format](../reports/index.md#checkpoint-format)
and [chip inventory](../reference/chip-inventory.json).

| Prompt | Objective | Current state and evidence |
| --- | --- | --- |
| [87](87_campaign-options.md) | Implement the optional profiles and equipment procedures | COMPLETE [report](../reports/prompt_87.md) |
| [88](88_campaign-rehearsal.md) | Rehearse all cases offline and freeze the HIL bundle | COMPLETE [report](../reports/prompt_88.md) |
| [89](89_hil-campaign.md) | Qualify the frozen build in one attended HIL campaign | NOT_STARTED |

The [`campaign-options` evidence](../reports/prompt_87.md#local-verification)
covers 234 profiles for cases 75–85. The offline checks exercised 2,537
optional trials and kept 120 exclusions explicit. All bench results remain open.

The [`campaign-bundle` evidence](../reports/prompt_88.md) covers the 21-case
offline rehearsal and format 3 freeze. All 243 profiles were checked,
with 4,987 simulated comparisons and 397 exclusions. The rehearsal
manifest has no authorized fixtures. All physical measurements remain
open under 89.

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
