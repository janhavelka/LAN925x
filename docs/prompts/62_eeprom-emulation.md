# 62 — Serve emulated EEPROM requests through the PDI

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [14](14_reset-recovery.md), [23](23_al-events.md), [39](39_standalone-checks.md)

## Source audit

[EEPROM and initial configuration](../hardware.md#eeprom-and-initial-configuration),
the emulation sections of LAN9253 and LAN9254, EEPROM registers on 53 pp.
331–334 and 54 pp. 353–356, and tables 13-3 and 13-4 on 53 pp. 369–371 and 54
pp. 391–393.

## Implementation and limits

Add a small optional module for 53/54 with emulation straps. Provide three
operations: return the pending command from `0x0502` and the word address from
`0x0504` when AL event bit 5 is set, supply up to 8 data bytes, and finish by
writing the executed command value into bits 10–8 with an optional error in
bits 13 and 11. Errors are accepted only while busy. The caller owns storage
and content.

Startup differs, because the chip waits for the host before the configuration
exists. The probe accepts only external EEPROM profiles and stays unchanged.
Add a separate declaration for emulation and a load sequence before the normal
startup: BYTE_TEST, then the EEPROM registers, then READY. READY also reports
that the configuration was read, so it cannot come first (53 pp. 57–59, 369).
The data sheet elsewhere calls writes before READY invalid. Record that
conflict for [prompt 83](83_emulation-capture.md). The IRQ mask hides bit 5 by
default, so poll it. Support selector `000`, which boots `0x80`. Refuse the
other selectors here. [Prompt 63](63_emulation-modes.md) adds them. A reload
asks for 16 bytes in two parts of 8, although the register table marks
`0x0508[63:16]` read-only for the PDI. Record that conflict too. Keep 1.5 µs
between the last emulation data write and the next access.

Build option `LAN925X_ENABLE_EEPROM_EMULATION`, off by default.

## Acceptance tests

Script the initial load, a later read, write and reload with synthetic words.
Inject an unknown command, an error acknowledgement after busy cleared, a
reset in the middle and a missing answer. Refuse a declaration of 52 or of
external memory straps before any access. Confirm that device emulation in
`0x0141` is reported separately.

## Review and checkpoint

Check that the module stores nothing and that a build without it is unchanged.

Record `eeprom-emulation` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
