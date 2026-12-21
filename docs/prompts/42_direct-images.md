# 42 — Transfer authorized direct process images

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [15](15_image-window.md), [20](20_handoff-faults.md), [41](41_direct-writes.md)

## Source audit

[Direct framing vectors](../spi.md#direct-access-on-0x82), [RAM windows](../reference/registers.md#process-ram-limits) and [handoff rules](../reference/process-data.md#open-and-close-a-buffer-exactly-once).

## Implementation and limits

Transfer one approved image through the direct byte or DWORD path. Reuse
direction, generation and publication rules. Separate header, length, alignment
padding, dummy spacing and payload. Preflight every command against port
capacity and internal timing before opening a manager. Keep long, unverified
transactions disabled. No compatibility FIFO fallback.

## Acceptance tests

Exercise five bytes from `0x1001`, all four lanes, one byte, the 64-byte port
limit, `0x1FFF/0x2000` and `0x2FFF/0x3000`. Test independently approved upper
windows without authorizing the corresponding `0x80` range. Check partial final
CS, stale configuration and a late last return. Confirm the next image and
uncertainty agree with the simulated device.

## Review and checkpoint

Count valid versus padded bytes from an independent address trace and check both
manager boundaries.

Record `direct-images` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
