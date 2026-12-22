# 18 — Control FIFO launch, credits, completion and abort

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md), [14](14_reset-recovery.md), [17](17_image-window.md)

## Source audit

[Indirect FIFO steps](../reference/registers.md#indirect-fifo-transfers), 53
p. 279 and [system timing](../spi.md#pin-and-register-timing).

## Implementation and limits

Implement the private engine shared by PRAM read and write. Check idle,
program the original byte count and start address, launch once and observe
availability, direction-specific command state and final busy clear. Preserve
the original request independently of advancing silicon fields. Cap polls and
bursts.

A read launch lets the core fill a 16-DWORD FIFO before the host clocks any
data. Treat the launch as the point where a buffer may open. For an image of
64 bytes or less the last byte may already be read, so the buffer may also
close and its event clear. Track core-side and host-side progress separately.
Keep abort an explicit bounded recovery action that clears only the FIFO
engine flag. Add its row to the recovery table and walk it in a test. Extend
the chip model with both engines.

## Acceptance tests

Decode `0x80001001`, zero, then two credits. Reject counts above 16, idle
write space and loss of busy with outstanding words. Inject busy forever,
abort failure, reset and an engine that never returns idle. Accept a launch
and return no data. Report a possibly consumed buffer with zero bytes
received. Show that abort cannot reverse a committed write.

## Review and checkpoint

Model a stalled engine with a frozen clock and independently count the maximum
wire operations.

Record `pram-engine` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
