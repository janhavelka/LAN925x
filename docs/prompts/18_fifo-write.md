# 18 — Write an image with explicit commitment uncertainty

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [16](16_pram-engine.md)

## Source audit

[Wire capacity example](../spi.md#indirect-access-on-0x80) and [manager handoff](../reference/process-data.md#open-and-close-a-buffer-exactly-once).

## Implementation and limits

Accept only an immutable complete source for the current grant. Use
`planFifoBurst` and live free slots. Fill unused lanes deterministically and
count wire, FIFO and valid image bytes separately. Check generation between
bursts. Wait for actual engine completion after the final push. Preserve
possible ESC visibility on any ambiguous return. Do not retry automatically.

## Acceptance tests

Compare the 112-byte aligned split of 63 and 55 wire bytes on a 64-byte port
with a second burst receiving fewer credits. Exercise every alignment, guards
and sizes 255, 256, 257 and 400. Inject rejection and acceptance of the final
byte with identical lost replies. Check the observed device image, reported
progress and inhibited next write.

## Review and checkpoint

Build an independent byte-lane oracle and verify the last push is never treated
as proof of publication.

Record `fifo-write` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
