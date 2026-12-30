# Case 69 — Observe SyncManager and mailbox handover with a peer

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [23](../reports/prompt_23.md), [68](94_case-68-ram-capture.md)

## Source audit

[Buffer ownership](../reference/process-data.md#open-and-close-a-buffer-exactly-once)
and
[event acknowledgement](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Fixture and procedure

Use a network master that can configure one manager at a time and read and
write known bytes. Compare observed FMMU and manager settings with that
configuration. Exercise a buffered image and a mailbox in each direction, with
whole images and with the partial mailbox spans a stack uses. Have the master
write AL Control and read back AL Status and its code, and compare the station
alias. Protocol replies stay in the equipment.

Settle the open launch question: start a FIFO read of a small image with bench
frames, do not pop it and observe with the master whether the buffer was
already released.

## Acceptance tests

Check first and last byte effects, full and empty states, repeat handling, a
producer that overruns the reader, and a remap during use. Compare the bytes
on both sides. Never reopen a consumed buffer to diagnose it.

## Review and checkpoint

Trace one image from producer to release. Record the launch result in
[process-data.md](../reference/process-data.md#open-and-close-a-buffer-exactly-once)
and limits of the peer.

Record `manager-handover` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
