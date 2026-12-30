# Case 84 — Check the digital I/O mode with a network peer

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [42](../reports/prompt_42.md), [65](94_case-65-fixture-admission.md)

## Source audit

[LAN9254 digital I/O board](../reference/boards.md#lan9254-digital-io-board),
the pin map and image words from [prompt 42](../reports/prompt_42.md), and the
digital I/O timing on 52 p. 200, 53 p. 266 and 54 p. 287.

## Fixture and procedure

Use a board configured for PDI `0x04`. Read its EEPROM with an external
reader, decode words 0 to 7 with [prompt 42](../reports/prompt_42.md) and compare
the result with the board. Drive only isolated indicators or logic inputs. A
network master writes the outputs at `0x0F00` and reads the inputs from
process RAM. No host driver runs in this mode.

## Acceptance tests

Check direction, polarity and position of each used pin with a walking bit in
both directions. Measure output update, input sampling and OUTVALID for the
configured events. Stop the updates and observe the watchdog reaction. Repeat
after reset and link loss. Finish with all outputs inactive.

## Review and checkpoint

Match every trace channel to a package pin and to one configuration bit. List
configured events and modes that were not tested.

Record `digital-pins` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
