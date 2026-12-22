# 57 — Define the parallel bus port and plan its cycles

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [6](6_host-framing.md), [8](8_startup-recipe.md), [39](39_standalone-checks.md)

## Source audit

HBI chapters: 52 §9 (from p. 62), 53 §8 (from p. 68) and 54 §8 (from p. 68).
AN3764 pp. 2 and 11–17 in the [source index](../reference/README.md) and the
[strap review](../hardware.md#port-and-strap-review).

## Implementation and limits

Add an optional bus port with four primitives: latch an address, read one
unit, write one unit and release the bus. Each returns within a bound and
reports the outcome in the form of [prompt 4](4_operation-result.md). The
declaration names part, PDI value, data width, address phases, strobe type,
polarities, ALE qualification, byte order and WAIT_ACK. Reject any combination
the part does not document.

Plan cycles offline for every mode. LAN9252 and LAN9253 offer one-phase and
two-phase multiplexed and indexed access in 8 and 16 bits. LAN9254 adds
demultiplexed access. In 16-bit mode address bit 1 goes to AD0. The byte order
select sits one bit above the highest address bit and FIFO select one bit
above that. Indexed mode has three index and data pairs, a FIFO address at
`18h` and a byte order register at `1Ch`.

Encode the rules that differ from SPI. A system DWORD takes effect only after
all of its bytes or words were transferred. The chip counts transfers and does
not check that they were different. BYTE_TEST and other registers marked for
polling may be read in single units. After initialization and after any
low-power state the chip ignores writes until the first read. Take pulse,
setup, recovery and cycle times from the timing tables of each part.

Build option `LAN925X_ENABLE_PARALLEL_BUS`, off by default.

## Acceptance tests

Compare the pin sequence of each mode and width with traces drawn by hand from
the figures. Cover the highest address, big-endian order, a repeated half, a
missing half, a write before the first read and a direction change without
recovery time. Reject demultiplexed modes on 52 and 53, direct mapped modes on
52 and every parallel mode in a three-port configuration. No access to a port
in this prompt.

## Review and checkpoint

Check the timing values and the address shift separately for each part. The
three data sheets number their tables differently.

Record `bus-cycles` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
