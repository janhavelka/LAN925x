# 52 — Write direct registers and transfer process images

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [21](21_buffer-handoff.md), [51](51_direct-reads.md)

## Source audit

[Direct access on 0x82](../spi.md#direct-access-on-0x82),
[RAM windows](../reference/registers.md#process-ram-limits) and
[handoff rules](../reference/process-data.md#open-and-close-a-buffer-exactly-once).

## Implementation and limits

Implement the write half of the seam and direct process RAM transfers in both
directions. Start with User RAM. Cover byte and DWORD buffering, address
control bits and complete aligned system DWORDs. Wait for a pending core write
before any new command, including an unrelated system read.

Carry window sessions over the direct path with the same opening and closing
rules. There is no FIFO launch, so the buffer opens at the first data byte.
Plan each command against port capacity and waits before opening a manager.
RAM above `0x1FFF` is allowed here for the part's full 8 KiB.

Build option `LAN925X_ENABLE_DIRECT_SPI`, off by default.

## Acceptance tests

Check byte and DWORD addressing, one to four final lanes, a pending write
before an ID read, early CS, timeout and reset. Transfer five bytes from
`0x1001`, one byte, a full 64-byte command and spans across `0x1FFF/0x2000`
and `0x2FFF/0x3000`. A legal upper window here must not enable the same range
on `0x80`. An uncertain partial write is never repeated.

## Review and checkpoint

Count valid and padded bytes from an independent address trace.

Record `direct-writes` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
