# 62 — Observe SyncManager, FMMU and mailbox buffer handovers

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [14](14_fmmu.md), [19](19_mailbox-buffer.md), [61](61_ram-capture.md)

## Source audit

[Buffer ownership](../reference/process-data.md#open-and-close-a-buffer-exactly-once) and [event acknowledgement](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Fixture and procedure

Use a configured test peer that can exercise one mapped manager at a time.
Supply known external mappings, modes and benign payloads. Compare observed FMMU
entries, manager configuration and status to them. Exercise buffered exchange
and one raw mailbox buffer in each permitted direction. Keep protocol replies
and AL decisions in the equipment.

## Acceptance tests

Check first and final byte effects, byte and bit boundaries, single-buffer full
and empty indications, repeat handling, producer overrun and invalidation on
reconfiguration. Compare bytes from both sides with an independent trace. Never
reopen a consumed buffer to diagnose it.

## Review and checkpoint

Trace one received image through release and prove diagnostics did not cause an
additional handover. Record peer limitations.

Record `manager-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
