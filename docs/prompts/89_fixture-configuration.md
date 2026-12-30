# 89 — Prepare private fixture declarations and verify the firmware build

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).
Work offline only. No device discovery, hardware traffic, provisioning or flashing.

Prerequisites in [sequence](SEQUENCE.json) · [88](88_campaign-rehearsal.md)

## Deliverable

Build a private fixture preparation workflow on top of [campaign profiles](../../tools/campaign.py),
[firmware generation](../../tools/campaign_firmware.py) and the [bundle catalogue](../../tools/campaign_bundle.py).
Start from [88's verified rehearsal](../reports/prompt_88.md). The old manifest
contains no authorized fixtures. Keep existing synthetic profiles reproducible.

1. Generate a blank declaration for a selected profile. Separate ESC pads,
   connector contacts and MCU GPIOs. Collect exact part and revision, PDI,
   fitted options, straps, EEPROM image and origin, clock, pin directions,
   timing limits, interlocks and recovery equipment. Reuse the existing
   checks. Never inherit simulated identity, measured values or approvals.
2. Show missing or conflicting fields before producing a build. Keep all
   board inputs and identifying data in the operator's private workspace.
   Generate the reviewed header, feature switches, blank worksheet and
   authorization template from the same declaration.
3. Give the operator a repeatable, compile-only path from the declaration
   to the catalogue entry. Verify the SDK inputs, image and ELF pairing,
   firmware selector, profile seal and build flags. Equipment-only profiles
   require the driver-absent image. Retain the disabled and diagnostic paths.
   Keep the [ESP-IDF guide](../../examples/esp_idf_bringup/README.md) current.

## Acceptance tests

With synthetic inputs, generate a compatibility build, an optional build
and an equipment-only entry. Verify the compiled controls with the pinned SDK.
Reject unknown silicon, conflicting pin use, mismatched EEPROM, substituted
image or ELF, changed switches, a stale selector and a copied approval.
Changing a fixture must invalidate the previous binding. Check redacted outputs
for private data. No real board or authorization is needed for this work.

## Review and checkpoint

Record `fixture-build` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
Include the checks, negative controls and unresolved inputs. Claim no physical results.
