# 57 — Model the standalone digital I/O PDI

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [45](45_fixture-cases.md)

## Source audit

[Digital I/O board](../reference/boards.md#lan9254-digital-io-board), [strap options](../hardware.md#port-and-strap-review) and LAN9252 §12 and LAN9253/54 §11 in the [data sheets](../reference/README.md).

## Implementation and limits

Create fixture stimuli for documented PDI 0x04 modes by device. Cover pin count,
direction, polarity, input sampling, output update, latch or synchronization
options, output enable and watchdog behavior. Keep the synthetic peer and pin
monitor independent of any MCU SPI session. Keep application signal names, PDO
mapping and load control outside.

## Acceptance tests

Check walking zeros and ones, simultaneous edges, stopped update, inhibited
startup and loss of valid data. Reject absent pins, mixed mux functions and an
undeclared output mask. Verify bounded stop leaves no externally enabled output.

## Review and checkpoint

Compare each pin group with the selected package, ESI-independent equipment
settings and measured-signal requirements. Flag any assumption that needs a
physical probe.

Record `digital-vectors` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
