# 4 — Share system register framing and timing checks

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [3](3_operation-result.md)

## Source audit

[Instruction formats](../spi.md#instructions), [minimum intervals](../spi.md#pin-and-register-timing) and [probe transcripts](../host-probe.md#exact-transcripts).

## Implementation and limits

Factor the probe's internal codecs and command executor for an aligned system
DWORD read or write. Use the typed system route, high address byte first and
little-endian data. Preserve optional address-phase observations separately.
Keep writes private and unreachable from discovery. Account for CS, frame
capacity, actual SCK and known waits across calls using conservative integer
bounds. Count overlapping bus clocks once. Reject unsupported timing before CS.

## Acceptance tests

Compare full MOSI and RX slices at 20, 30 and 40 MHz and just above 30 MHz on
all five maps. Model the 80 MHz FASTREAD ceiling offline. Reject a clock above
the instruction or board ceiling and a profile with no sampling margin. Inject
wrong final SI, missing length and early CS. Test 45 ns dependent read, 50 ns
FIFO to command and 170/180 ns interrupt readbacks at either side of the limits.
Idle time cannot replace dummy clocks. Preserve the existing zero-write probe
suite.

## Review and checkpoint

Derive independent wire and interval vectors from the primary tables, including
the 53/54 direct system window.

Record `host-frames` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
