# 75 — Verify the standalone digital I/O pins with a test peer

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [57](57_digital-vectors.md), [58](58_fixture-admission.md)

## Source audit

[Digital I/O fixture](../reference/boards.md#lan9254-digital-io-board), expected pin table, board buffers and PDI 0x04 case vectors.

## Fixture and procedure

Use a peer preconfigured for the fixture and isolated indicators or logic loads.
Check reset inhibit and physical output enables before connecting stimuli. Apply
input patterns and compare peer observations. Exercise only approved output
masks and sample each supported latch or update mode separately. No SPI driver
is required for this PDI.

## Acceptance tests

Verify timing, direction, polarity, unselected pins and input propagation. Stop
updates to measure watchdog effects. Observe loss of link and reset, then return
to the inhibited state before removing equipment.

## Review and checkpoint

Map each trace channel back to the fitted pin. Check for an unintended
transition on any unselected output.

Record `digital-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
