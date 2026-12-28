# 83 — Observe an emulated EEPROM boot and reload

Case under [campaign 89](89_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](40_idf-exerciser.md), [62](62_eeprom-emulation.md), [65](65_fixture-admission.md)

## Source audit

[Emulation straps](../hardware.md#eeprom-and-initial-configuration), a
synthetic image and the part's initial load and reload timing.

## Fixture and procedure

Require a 53/54 board strapped for emulation and a way back to a known
configuration. Start with the selector for `0x80`. A board strapped for
another interface from [prompt 63](63_emulation-modes.md) is a separate
profile row. Serve the initial load from the ESP32-S3, then a read, write and
reload requested by the network master. Record what the chip does with
`0x0508[63:16]` in the reload answer.

## Acceptance tests

Compare the loaded configuration with the supplied words. Exercise a missing
answer, an error answer, a reset during load and recovery. Measure the
interval after the final data write. Check the refusal with external EEPROM
straps.

## Review and checkpoint

Account for every command on the capture. Record whether the network can
operate while the host is stopped.

Record `emulated-boot` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
