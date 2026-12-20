# 4 — Transfer complete images through the process RAM FIFOs

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Provide bounded, allocation-free process RAM transfers in compatibility mode.

## Source audit

Consult each device’s PRAM address, length, command and FIFO sections. Recheck the [RAM budget example](../../examples/host/budget.cpp).

## Complete implementation work

Validate the complete range before issuing I/O. Respect FIFO availability counts, unaligned boundary words, chip-select framing and completion. Bound abort and recovery. Let callers discard incomplete images and detect uncertain writes.

## Verification and exit criteria

Test both directions at every byte offset, around FIFO boundaries, at the end of RAM and across successive chunks. Exercise stalls, reset, short transfers and guarded buffers.

## Documentation and delegation

Show expected and observed byte streams and the partial transfer policy. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `fifo-images`.
