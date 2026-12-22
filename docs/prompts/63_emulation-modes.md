# 63 — Boot an emulated EEPROM over the other host interfaces

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [42](42_config-area.md), [59](59_parallel-direct.md), [61](61_beckhoff-transport.md), [62](62_eeprom-emulation.md)

## Source audit

Emulation selectors and defaults in tables 13-3 and 13-4 on 53 pp. 369–371 and
54 pp. 391–393, and the load sequence from
[prompt 62](62_eeprom-emulation.md).

## Implementation and limits

Extend the emulation module to the remaining selectors. `100` boots `0x82`,
`101` boots `0x05`, `010` boots `0x91` and `011` boots `0x93`. Selector `001`
boots `0x95` on LAN9253 and `0x97` on LAN9254.

Until the load ends the chip uses the default settings of table 13-4 and not
those of the image. WAIT_ACK is off, so use worst-case waits. For Beckhoff SPI
four more straps give SPI mode, CS polarity and sample mode. For selector
`010` the strap EE_EMUL_ALELO_POL gives the ALE polarity. Take these settings
from the declaration for the load.

The new configuration takes effect after the last data write. Keep CS inactive
for at least 1.5 µs, then switch the port to the settings of the image and run
the normal startup. Before answering, check the supplied words with
[prompt 42](42_config-area.md). The image should keep the PDI type of the
strap. A change between direct mapped and compatible access of the same type
is allowed. Polarity of CS must not change. In three-port mode only the SPI
selectors are usable.

Build option `LAN925X_ENABLE_EEPROM_EMULATION`, off by default.

## Acceptance tests

Script a load for every selector on both parts and compare the port settings
before and after it. Reject an image with another PDI type, a changed CS
polarity, a wrong checksum and a parallel selector in three-port mode. Inject
a reset in the middle of the load and an access within 1.5 µs. Confirm that
the later read, write and reload requests use the same shared code.

## Review and checkpoint

Compare every default with table 13-4 of the exact part. Check that selector
`001` differs between the two parts.

Record `emulation-modes` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
