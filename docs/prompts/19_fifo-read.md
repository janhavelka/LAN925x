# 19 — Read process RAM through the compatibility FIFO

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [18](18_pram-engine.md)

## Source audit

[FIFO ports](../spi.md#indirect-access-on-0x80),
[edge lanes](../reference/registers.md#indirect-fifo-transfers) and
[planner regressions](../../tests/test_fifo_plan.cpp).

## Implementation and limits

Use fresh read credits and `planFifoBurst` for every fixed-address burst.
Include the opcode, address, length, dummy and terminal SI rules for the exact
part. Consume complete DWORDs. Discard edge lanes, track logical offsets
beyond 255 and require final completion. Write to caller storage with an
explicit validity contract. Serve whole images and single spans of a window
session. Never report a partial image as usable.

## Acceptance tests

Exercise every alignment and lengths 1, 2, 3, 4, 63, 64, 65, 112, 255, 256,
257 and 400 with a distinctive suffix and guards in scratch RAM. Use 64-byte
calls and varying credits. Inject failure after launch, as shifting starts,
after a pop and on final completion. Preserve possible notification loss and
block reuse until the flag is cleared.

## Review and checkpoint

Supply a FIFO model whose pop point is independent of reported RX length.
Check ignored lanes and guard regions.

Record `fifo-read` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
