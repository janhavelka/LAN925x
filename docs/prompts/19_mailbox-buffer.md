# 19 — Transfer one owner-authorized mailbox buffer

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_sync-managers.md), [17](17_fifo-read.md), [18](18_fifo-write.md)

## Source audit

[Mailbox versus buffered mode](../reference/process-data.md#open-and-close-a-buffer-exactly-once) and [SM notifications](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Provide a raw single-buffer transaction for the caller's mailbox manager and
approved length. Keep first and last byte access, padding and direction
explicit. Let the stack supply permission, buffer contents, full/empty handling
and any repeat request. Reuse the image engine and expose relevant status,
including a possibly consumed handshake. No mailbox parser, queue, retry service
or object dictionary.

## Acceptance tests

Simulate both directions, a short payload in a larger approved span, busy or
denied ownership and a repeat request during transfer. Ensure padding never
crosses into another manager. Fail before opening, after opening and at the
final byte. Verify no hidden repeat acknowledgement, double close or automatic
resend.

## Review and checkpoint

Test mailbox edge handling with an opaque non-protocol byte pattern and track
each owner action.

Record `mailbox-buffer` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
