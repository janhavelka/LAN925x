# 74 — Observe emulated boot and reload on an isolated board

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [56](56_emulation-vectors.md), [58](58_fixture-admission.md)

## Source audit

[Emulation straps](../hardware.md#eeprom-and-initial-configuration), approved synthetic fixture image and the exact part's initial load and reload timing.

## Fixture and procedure

Require a supported 53/54 selector, dedicated service equipment for the selected
PDI and matching serial or parallel vectors. Verify independent restoration to a
known configuration. Check part-specific selector 001, unchanged CS polarity,
bus changes while inactive, worst-case startup without WAIT_ACK, the first
access, last write and the following delay. Observe later requests from the peer
with finite scripted responses.

## Acceptance tests

Compare initial configuration and later reload to expected words and error
behavior. Exercise a missing response, recovery and a controlled reset. Confirm
the ordinary external EEPROM client cannot enter this mode. Restore fixture
straps and verify cold startup.

## Review and checkpoint

Check the final-write interval at the pins and account for every later command.
Flag any dependence on a permanent host service.

Record `emulation-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
