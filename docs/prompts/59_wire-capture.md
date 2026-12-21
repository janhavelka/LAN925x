# 59 — Compare compatibility startup and read instructions

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [58](58_fixture-admission.md)

## Source audit

[LAN9252 example](../reference/boards.md#lan9252-spi-board), [cold start](../spi.md#cold-start-and-register-spaces) and [pin timing](../spi.md#pin-and-register-timing).

## Fixture and procedure

Start with LAN9252, 0x80 and external EEPROM. Repeat separately on compatible
53/54 boards. Use the same input and build for each rate. Observe cold power,
reset exit, first CS, BYTE_TEST, READY and ID_REV. Compare 20 MHz READ with 40
MHz FASTREAD within both board and instruction limits. Do not select a faster
candidate from a successful probe. For any proposed higher FASTREAD rate, first
compare the receiver sampling point and worst-case delays offline. Keep rates
through 80 MHz as studies until the exact route, instruction and revision have
independent timing proof and separate authorization.

## Acceptance tests

Capture actual SCK, duty, CS setup, hold and high time, MOSI, dummy count, MISO
margin and total latency. Match each transaction to a scripted vector. Include a
reset repeat and a rejected configuration with no edges. Keep an unachievable
rate unqualified and record why. No core writes.

## Review and checkpoint

Recalculate minimum pin margins with uncertainty. Distinguish the requested
frequency from the clock measured on the board.

Record `wire-captures` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
