# 16 — Control FIFO launch, credits, completion and abort

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md), [11](11_reset-recovery.md), [15](15_image-window.md)

## Source audit

[Indirect FIFO steps](../reference/registers.md#indirect-fifo-transfers) and [system timing](../spi.md#pin-and-register-timing).

## Implementation and limits

Implement the private engine shared by PRAM read and write. Check idle, program
the original byte count and start address, launch once and observe availability,
direction-specific command state and final busy clear. Preserve the original
request independently of advancing silicon fields. Cap polls and bursts. Keep
abort an explicit bounded recovery action. Require both idle and manager
reconciliation before reopening an uncertain path.

## Acceptance tests

Decode `0x80001001`, zero, then two credits. Reject counts above 16, idle write
space and loss of busy with outstanding words. Inject busy forever, abort
failure, reset, controller timeout and an engine that never returns idle. Test
the FIFO-to-status interval. Show that abort cannot reverse an already committed
write.

## Review and checkpoint

Model a stalled engine with a frozen clock and independently count the maximum
wire operations.

Record `pram-engine` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
