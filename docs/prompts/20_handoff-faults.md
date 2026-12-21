# 20 — Exercise image handoff against an independent memory model

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [17](17_fifo-read.md), [18](18_fifo-write.md), [19](19_mailbox-buffer.md)

## Source audit

[Worked RAM map](../reference/process-data.md#place-a-concrete-image), [known failures](../reference/issue-review.md) and [existing simulation](../../tests/test_handoff.cpp).

## Implementation and limits

Add an in-repository host fixture for PRAM, a single protected buffer and an
independent producer or reader. Compare the public transactions with expected
bytes at the simulated ESC and the next local or network read. Extend scripted
helpers only where needed. Keep the model out of the package. No fieldbus or
application implementation.

## Acceptance tests

Use SM3 at `0x1130–0x119F`. Stop before opening, after the first byte, one
before the end and just after the last write. Switch configuration between
chunks, stall the producer and let it outrun the reader. Include decreasing
credits. Use a separate approved window of at least 257 bytes for the 256-byte
offset regression. Compare the old and new complete images, consumed
notifications and recovery state separately.

## Review and checkpoint

Derive the oracle without production framing or offset helpers. Inject a
repeated prefix and prove the test catches it.

Record `handoff-evidence` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
