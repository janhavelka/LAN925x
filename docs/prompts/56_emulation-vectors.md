# 56 — Exercise EEPROM emulation handshakes in a fixture model

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [9](9_field-access.md), [45](45_fixture-cases.md)

## Source audit

[Configuration](../hardware.md#eeprom-and-initial-configuration) and the LAN9253/54 EEPROM emulation command and reload sections of the [data sheets](../reference/README.md).

## Implementation and limits

Create a finite script with supplied synthetic words for the supported 53/54
selectors. Check 000, 100 and 101 against 0x80, 0x82 and 0x05 respectively. For
HBI check 010 and 011 against 0x91 and 0x93. Selector 001 means indexed 0x95 on
53 and demultiplexed 0x97 on 54. Test a cross-part substitution and the
external-memory selectors 110 and 111. Use tables 13-3 and 13-4 on 53 pp.
369–370 and 54 pp. 391–392.

Require matching bus vectors per case, including stages 54 or 55 for Beckhoff or
HBI. Separate initial loading with WAIT_ACK disabled and worst-case waits from
later command servicing. Preserve CS polarity and change allowed parameters only
with CS inactive. Wait at least 1.5 µs from the final emulation data write to
the next access. Keep this equipment outside the external EEPROM boot path. No
persistent emulator or SII generator.

## Acceptance tests

Trace read, write, reload, acknowledge and error behavior. Inject an invalid
image, an intervening reset, wrong ownership, a premature acknowledgement and a
missing response. Refuse 52 or external memory mode before access. Check cleanup
without issuing a second write.

## Review and checkpoint

Compare initial configuration and later reload independently. Check the exact
start and end events of each timing interval.

Record `emulation-vectors` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
