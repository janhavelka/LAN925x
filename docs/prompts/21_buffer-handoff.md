# 21 — Transfer mailbox and process buffers and prove the handoff

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [19](19_fifo-read.md), [20](20_fifo-write.md)

## Source audit

[Mailbox versus buffered mode](../reference/process-data.md#open-and-close-a-buffer-exactly-once),
[SM notifications](../reference/events-and-clocks.md#who-acknowledges-each-al-event),
[worked RAM map](../reference/process-data.md#place-a-concrete-image) and
[known failures](../reference/issue-review.md).

## Implementation and limits

Join window sessions and FIFO transfers into public raw operations for one
mailbox buffer and one buffered process image. Expose manager status and a
possibly consumed handshake. The stack supplies permission, contents, full or
empty handling and any repeat request. No mailbox parser, queue, retry service
or object dictionary. Add the opened-buffer and committed-write rows to the
recovery table.

Extend the chip model with single and triple buffers, mailbox full and empty
states and an independent network-side producer and reader. Compare public
transactions with expected bytes on both sides.

## Acceptance tests

Run the stack mailbox pattern in both directions: header, payload, last byte
alone, a one-byte acknowledge and then the next mailbox from its first byte.
Try a short payload in a larger window, denied ownership and a repeat request
during transfer. Use SM3 at `0x1130–0x119F` and stop before opening, after the
first byte, one before the end and just after the last write. Revoke the token
between spans, stall the producer and let it outrun the reader. Use a scratch
window of at least 257 bytes for the 256-byte offset regression. Verify no
hidden repeat acknowledgement, double close or resend.

## Review and checkpoint

Derive the oracle without production framing or offset helpers. Inject a
repeated prefix and prove the test catches it.

Record `buffer-handoff` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
