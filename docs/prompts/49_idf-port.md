# 49 — Prove a finite synchronous ESP-IDF SPI adapter

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [4](4_host-framing.md), [11](11_reset-recovery.md), [45](45_fixture-cases.md)

## Source audit

[ESP-IDF timeout review](../reference/esp-idf.md#a-timeout-leaves-work-to-finish), [SpiTransfer](../../include/LAN925x/HostProbe.h) and [pinned CI SDK](../../.github/workflows/ci.yml).

## Implementation and limits

Build an example-only ESP32-S3 port. Use the actual clock and one continuous CS
session per exact frame. Trace acquisition, transfer, release, queue and cleanup
through the pinned SDK. Make an explicit finite return and physical retirement
argument including failure. A queued or DMA implementation must own compatible
buffers and descriptors until completion. If finite retirement cannot be
established, report `BLOCKED` with the exact wait. Never return with work in
flight or silently change `SpiTransfer`.

## Acceptance tests

Inject contention, queue saturation, lost and late completion, reset, invalid
clock and release failure at the SDK seam. Prove no reuse, retained pointer or
late RX into returned storage. If using DMA add misalignment, allocation failure
and the seven-byte frame. A supervisor timeout or successful compile alone
cannot demonstrate retirement.

## Review and checkpoint

Trace the worst-case SDK wait and cleanup path independently. Challenge any
claim based solely on a tick timeout.

Record `idf-port` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
