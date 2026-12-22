# 6 — Share system register framing and timing checks

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [4](4_operation-result.md), [5](5_chip-model.md)

## Source audit

[Instruction formats](../spi.md#instructions),
[minimum intervals](../spi.md#pin-and-register-timing) and
[probe transcripts](../host-probe.md#exact-transcripts). Tables 5-2 and 5-3 on
52 pp. 35–36 and 53/54 pp. 43–44.

## Implementation and limits

Factor the probe's internal codecs and command executor for an aligned system
DWORD read or write. Use the typed system route, high address byte first and
little-endian data. Preserve optional address-phase observations separately.
Keep writes private and unreachable from discovery. Put the executor behind
one private system-access seam, because [prompt 58](58_parallel-legacy.md) and
[prompt 61](61_beckhoff-transport.md) supply system registers over another
interface.

Record all rows of both wait tables in a pure calculator with conservative
integer bounds. One CS idle time plus the opcode and address clocks of the
next four-wire command already takes about 350 ns at 80 MHz, longer than every
listed wait. Prove that bound once. Do not add a runtime wait tracker for
four-wire commands. [Prompt 55](55_lane-transport.md) needs the calculator
again.

Treat `boardLimitHz` as the board owner's certified sampling limit. Check it
as a frequency. Do not derive a margin inside the driver or change what
`hostReadBytes` and `probeHost` accept today.

## Acceptance tests

Compare full MOSI and RX slices at 20, 30 and 40 MHz and just above 30 MHz on
all five maps. Model the 80 MHz FASTREAD ceiling offline. Reject a clock above
the instruction or board ceiling. Test each wait row at either side of its
limit in the calculator only. Idle time cannot replace dummy clocks. Preserve
the zero-write probe suite.

## Review and checkpoint

Derive independent wire and interval vectors from the primary tables,
including the 53/54 direct system window.

Record `host-frames` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
