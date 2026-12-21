# 15 — Check a caller-approved single-buffer window

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [8](8_verify-compatibility.md), [13](13_sync-managers.md)

## Source audit

[Buffer lifecycle](../reference/process-data.md#open-and-close-a-buffer-exactly-once), [FIFO conflict](../reference/registers.md#process-ram-limits) and [burst planner](../../include/LAN925x/FifoPlan.h).

## Implementation and limits

Validate a transfer declaration against one manager, direction, base,
single-image length, access mode, caller storage and mapping generation. Check
silicon limits first by subtraction, then ownership and frame capacity. Keep
`0x80` in `0x1000–0x1FFF` on all parts. Require first-to-last order. Reserve
isolated scratch access for an explicit fixture capability. No traffic or
inferred PDO layout.

## Acceptance tests

Accept four bytes at `0x1FFC` and reject five. Reject zero, overflow, the other
direction, a stale generation, a triple-buffer allocation passed as one image,
an undersized destination and any cross-manager spill. Test the one-byte
watchdog special case separately. An 8 KiB budget must never authorize the upper
compatibility window.

## Review and checkpoint

Construct a legal RAM budget with an illegal transfer window and confirm zero
chip selects.

Record `image-window` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
