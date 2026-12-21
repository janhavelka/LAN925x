# 4 — Transfer complete images through the process RAM FIFOs

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Provide bounded, allocation-free process RAM transfers in compatibility mode.

## Source audit

Consult each device’s PRAM address, length, command and FIFO sections. Recheck the [RAM budget example](../../examples/host/budget.cpp).
Use the [FIFO limit review](../reference/registers.md#process-ram-limits)
and the [handoff sequence](../reference/process-data.md). Keep the initial
53/54 compatibility window below `0x2000` per [L925-D12](../decisions.md).

## Complete implementation work

Validate the complete range before issuing I/O. Respect FIFO availability counts, unaligned boundary words, chip-select framing and completion. Bound abort and recovery. Let callers discard incomplete images and detect uncertain writes.
Check the silicon window and any caller-declared buffer bounds. A
budgeted 53/54 layout can fit 8 KiB yet place a block above `0x1FFF`.
Report that block as not transferable under the initial policy.

## Verification and exit criteria

Extend the [offline sizing tests](../../tests/test_fifo_plan.cpp) through
the actual engine. Include 255, 256, 257 and 400 bytes with a distinct
suffix beyond byte 255, and sequences of 16, zero and two credits.
Test both directions at every byte offset, around FIFO boundaries, at the end of the permitted window and across successive chunks. Exercise stalls, reset, short transfers and guarded buffers.
At `0x1FFC` exercise a four-byte transfer and reject a five-byte request
before traffic under the initial policy. Test insufficient credits after
the first burst even when the previous burst filled the adapter.

Run a 112-byte image through a scripted 64-byte full-duplex adapter. Count every header and edge byte against its call limit. Verify CS continuity and live credits independently. Reject impossible framing before I/O. A late or incomplete last chunk
must not report success or publish a staged read. For a write, the ESC
may already have accepted the final bytes and exposed the image. Record
that possible effect and require reconciliation before any retry. Test
accepted and unaccepted final writes against simulated ESC state.

## Documentation and delegation

Show expected and observed byte streams and the partial transfer policy. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `fifo-images`.
