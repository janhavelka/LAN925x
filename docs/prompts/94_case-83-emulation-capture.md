# Case 83 — Observe an emulated EEPROM boot and reload

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](../reports/prompt_40.md), [62](../reports/prompt_62.md), [65](94_case-65-fixture-admission.md)

## Source audit

[Emulation straps](../hardware.md#eeprom-and-initial-configuration), a
synthetic image and the part's initial load and reload timing.

## Fixture and procedure

Require a 53/54 board strapped for emulation and a way back to a known
configuration. Start with the selector for `0x80`. A board strapped for
another interface from [prompt 63](../reports/prompt_63.md) is a separate
profile row. Serve the initial load from the ESP32-S3, then a read, write and
reload requested by the network master. Record what the chip does with
`0x0508[63:16]` in the reload answer.

## Acceptance tests

Compare the loaded configuration with the supplied words. Exercise a missing
answer, an error answer, a reset during load and recovery. Measure the
interval after the final data write. Check the refusal with external EEPROM
straps.

For `emulation-external-straps` on S3, keep the SPI or HBI emulation ports
and selector, declare an external EEPROM with one address byte and call
`EepromEmulation::poll`. Require `op=93 phase=0 code=0` (InvalidRequest)
with every other field zero. Verify no selects or strobes independently.
This tests the declaration guard before SDK initialization. The separate
`host-stopped` observation records network behavior without a host request.

## Review and checkpoint

Account for every command on the capture. Record whether the network can
operate while the host is stopped.

Record `emulated-boot` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
