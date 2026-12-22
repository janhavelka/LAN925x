# 20 — Write process RAM with explicit commitment uncertainty

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [18](18_pram-engine.md)

## Source audit

[Wire capacity example](../spi.md#indirect-access-on-0x80) and
[manager handoff](../reference/process-data.md#open-and-close-a-buffer-exactly-once).

## Implementation and limits

Accept an immutable source for the current window or span. Use `planFifoBurst`
and live free slots. Fill unused lanes deterministically and count wire, FIFO
and valid image bytes separately. Check generation and token between bursts.
Wait for actual engine completion after the final push. Report possible ESC
visibility on any ambiguous return. Do not retry automatically.

## Acceptance tests

Compare the 112-byte aligned split of 63 and 55 wire bytes on a 64-byte port
with a second burst receiving fewer credits. Exercise every alignment, guards
and sizes 255, 256, 257 and 400. Inject rejection and acceptance of the final
byte with identical lost replies. Check the observed device image, reported
progress and inhibited next write.

## Review and checkpoint

Build an independent byte-lane oracle and verify the last push is never
treated as proof of publication.

Record `fifo-write` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
