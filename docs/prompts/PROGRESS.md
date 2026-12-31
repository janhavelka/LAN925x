# Campaign progress

The [report index](../reports/index.md) records completed software work
through 64 and the baseline runner in 86. Keep active work and case
results here. See the [report format](../reports/index.md#checkpoint-format)
and [chip inventory](../reference/chip-inventory.json).

| Prompt | Objective | Current state and evidence |
| --- | --- | --- |
| [87](87_campaign-options.md) | Implement the optional profiles and equipment procedures | COMPLETE [report](../reports/prompt_87.md) |
| [88](88_campaign-rehearsal.md) | Rehearse all cases offline and freeze the HIL bundle | COMPLETE [report](../reports/prompt_88.md) |
| [89](89_fixture-configuration.md) | Prepare private fixture declarations and verify the firmware build | COMPLETE [report](../reports/prompt_89.md) |
| [90](90_campaign-transport.md) | Connect the campaign runner to a bounded serial transport | COMPLETE [report](../reports/prompt_90.md) |
| [91](91_equipment-adapters.md) | Collect independent equipment and peer observations | COMPLETE [report](../reports/prompt_91.md) |
| [92](92_operator-workflow.md) | Guide the operator through approvals, execution and recovery | COMPLETE [report](../reports/prompt_92.md) |
| [93](93_integrated-rehearsal.md) | Rehearse the complete operator workflow and freeze the tested bundle | COMPLETE [report](../reports/prompt_93.md) |
| [94](94_hil-campaign.md) | Qualify the frozen build in one attended HIL campaign | NOT_STARTED |

The [`campaign-options` evidence](../reports/prompt_87.md#local-verification)
covers 234 profiles for cases 75–85. The offline checks exercised 2,537
optional trials and kept 120 exclusions explicit. All bench results remain open.

The [`campaign-bundle` evidence](../reports/prompt_88.md) covers the 21-case
offline rehearsal and format 3 freeze. All 243 profiles were checked,
with 4,987 simulated comparisons and 397 exclusions. The rehearsal
manifest has no authorized fixtures. The [integrated freeze](../reports/prompt_93.md)
supersedes that manifest and preserves the rehearsal evidence.

The [`fixture-build` review](../reports/prompt_89.md) verified three
synthetic fixture entries and the default, driver-absent and diagnostic
controls. The offline freeze preserves all 397 exclusions. No fixture
has permission for physical work.

The [`campaign-transport` review](../reports/prompt_90.md) verified
one selector and one approved confirmation against the compiled
parser and fake streams. Eight interrupted processes left their
attempts reserved. Replay requires the recorded serial exchange.
The synthetic build and replay carry no physical credit.

The [`equipment-observations` review](../reports/prompt_91.md) checked
the instrument map for 4,987 applicable requests and preserved all 397
frozen exclusions. Eight synthetic imports passed. Missing observations
and failed restoration stopped dependent trials. Real calibration,
clock alignment and independent stop evidence remain open.

The [`operator-workflow` review](../reports/prompt_92.md) checked a
scripted firmware confirmation and a file-only peer observation.
Changed inputs, denial, expiry, lost replies and failed restoration
prevented another issue. The last accepted confirmation returned
7.918 seconds after selector start on a fake clock. Real operator
timing and physical recovery remain unverified.

The [`integrated-bundle` review](../reports/prompt_93.md) independently
verified the rehearsal-only seal and three synthetic fixture bindings under
a separate seal. It was repeated after repairs in the driver and the
operator tools. The first freeze is superseded. All 21 cases retained the
same 4,987 simulated comparisons and 397 exclusions. Omitting one case
prevented completion. Manual and guided admission both require a declaration
and a verified compile receipt. Neither seal authorizes physical work.
Actual private declarations, builds, authority and a newly reviewed freeze
remain prerequisites for entry.

## HIL cases under 94

The campaign records outcomes here. These are measurements, outside the
software queue. Keep each result tied to its exact profile and proof.

| Case | Objective | Current state and evidence |
| --- | --- | --- |
| [65](94_case-65-fixture-admission.md) | Admit one isolated board and its measurement limits | NOT_STARTED |
| [66](94_case-66-wire-capture.md) | Capture the read-only probe on the wire | NOT_STARTED |
| [67](94_case-67-startup-capture.md) | Validate a loaded board through the startup recipe | NOT_STARTED |
| [68](94_case-68-ram-capture.md) | Verify process RAM transfers in both directions | NOT_STARTED |
| [69](94_case-69-manager-capture.md) | Observe SyncManager and mailbox handover with a peer | NOT_STARTED |
| [70](94_case-70-interrupt-capture.md) | Measure interrupt service and both watchdogs | NOT_STARTED |
| [71](94_case-71-clock-capture.md) | Measure clock reads, SYNC and LATCH | NOT_STARTED |
| [72](94_case-72-services-capture.md) | Check timers, pins, PHY status and EEPROM read | NOT_STARTED |
| [73](94_case-73-load-recovery.md) | Measure throughput, faults and recovery under load | NOT_STARTED |
| [74](94_case-74-profile-evidence.md) | Publish the evidence for one compatibility profile | NOT_STARTED |
| [75](94_case-75-phy-capture.md) | Measure loopback, cable tests, mode changes and signal quality | NOT_STARTED |
| [76](94_case-76-eeprom-capture.md) | Test one EEPROM word write and one reload | NOT_STARTED |
| [77](94_case-77-wake-capture.md) | Measure power transitions and wake causes | NOT_STARTED |
| [78](94_case-78-direct-capture.md) | Qualify direct SPI on LAN9253 or LAN9254 | NOT_STARTED |
| [79](94_case-79-rates-capture.md) | Measure the faster direct SPI options | NOT_STARTED |
| [80](94_case-80-lanes-capture.md) | Measure dual, quad and SQI transfers | NOT_STARTED |
| [81](94_case-81-parallel-capture.md) | Qualify one parallel bus configuration | NOT_STARTED |
| [82](94_case-82-beckhoff-capture.md) | Qualify Beckhoff SPI on LAN9253 or LAN9254 | NOT_STARTED |
| [83](94_case-83-emulation-capture.md) | Observe an emulated EEPROM boot and reload | NOT_STARTED |
| [84](94_case-84-digital-capture.md) | Check the digital I/O mode with a network peer | NOT_STARTED |
| [85](94_case-85-board-options.md) | Check port routing, media and test pins | NOT_STARTED |
