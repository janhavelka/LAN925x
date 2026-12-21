# 55 — Model the parallel host bus variants and strobes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [45](45_fixture-cases.md)

## Source audit

[Straps](../hardware.md#port-and-strap-review) and [data sheets](../reference/README.md), LAN9252 §9 and LAN9253/54 §8. Confirm each bus width and multiplexing option before generating a cycle.

## Implementation and limits

Add a table-driven test fixture for supported indexed, multiplexed and LAN9254
demultiplexed cycles. Cover 8/16-bit lanes, one or two address phases where
specified, byte enables, endian selection, READY or fixed waits, indirect
windows and direct HBI on eligible parts. Separate package pins from logical bus
phases. Do not add a portable HBI backend.

## Acceptance tests

Check alternate lanes, odd endpoints, latch timing, back-to-back direction
changes, a busy index, timeout, reset and bus turnoff. Refuse unavailable
widths, simultaneously driven pins and impossible strap combinations before
emitting a cycle. Validate against independent timing sketches.

## Review and checkpoint

Trace the last byte of a transfer for each supported wiring class. Check that
the bus returns to high impedance.

Record `parallel-vectors` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
