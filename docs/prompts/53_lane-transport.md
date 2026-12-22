# 53 — Add an optional multi-lane SPI transport

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [21](21_buffer-handoff.md)

## Source audit

[Instructions](../spi.md#instructions), LAN9252 §10 and LAN9253/54 §9 with
their timing figures. Check each opcode and lane combination by part.

## Implementation and limits

Add an optional port interface that describes command, address, dummy and data
phases with their lane counts. Encode the documented dual and quad reads and
writes and SQI with EQIO and RSTQIO. Keep the four-wire `SpiPort` unchanged
and a build without this module identical.

SQI commands are short enough that the register wait tables matter, so apply
the calculator from [stage 6](6_host-framing.md). Keep the mode state in the
controller. A reset returns the chip to SPI. After an uncertain EQIO or RSTQIO
only the documented recovery is legal. Start with `0x80`.

## Acceptance tests

Compare independent pin samples for each phase and part. Inject a lost mode
change, wrong dummy count, swapped address width, wrong nibble order and a
reset between commands. Reject illegal lane, PDI and frequency combinations
without an edge. Run the register and buffer suites over the new transport.

## Review and checkpoint

Rebuild one read and one write manually from the figures, including the
turnaround.

Record `lane-transport` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
