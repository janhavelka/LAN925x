# 73 — Measure one supported parallel wiring and bus mode

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [55](55_parallel-vectors.md), [58](58_fixture-admission.md)

## Source audit

[Board review](../reference/boards.md), HBI model and part-specific parallel timing table.

## Fixture and procedure

Choose one documented package, wiring, width and mode. Use a dedicated test host
with known high-impedance startup and bounded strobes. Capture address phases,
byte enables, read, write, data direction, READY or fixed waits and bus release.
Use an isolated reversible scratch range.

## Acceptance tests

Verify byte ordering, odd boundaries where legal, back-to-back direction
changes, busy handling and reset. Compare latched values and observed pin
margins to the fixture model. Restore contents. Keep untested widths, mux
options and direct paths separate.

## Review and checkpoint

Identify actual driven intervals at both ends of the bus. Reject contention and
unmeasured timing assumptions.

Record `parallel-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
