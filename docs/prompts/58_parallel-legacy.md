# 58 — Run the driver over the LAN9252-compatible parallel bus

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [35](35_portable-consumer.md), [57](57_parallel-cycles.md)

## Source audit

PDI modes `0x88–0x8F` on 52 p. 296, 53 p. 368 and 54 p. 390, the register map
in [registers.md](../reference/registers.md#address-spaces-and-readiness) and
the cycle planner from [prompt 57](57_parallel-cycles.md).

## Implementation and limits

Supply the system-access seam of [prompt 6](6_host-framing.md) and the
core-access seam of [prompt 10](10_csr-read.md) over the bus port. The
register layout equals `0x80`, so the CSR command, FIFO engines, window
sessions and resets stay shared. All parts offer `0x88–0x8D`. Only 54 has
`0x8E` and `0x8F`.

Add a read-only identification for the bus port with the same order and
revision rule as `probeHost`, which stays unchanged. Its first cycle is a
read, as the chip requires. In indexed mode poll index register 0 for `0x1234`
first, then select and read BYTE_TEST (52 p. 86, 53 p. 76). Extend the startup
recipe to these PDI values and compare `0x0150` and `0x0152` with the
declaration.

Use FIFO select in multiplexed mode and data address `18h–1Bh` in indexed
mode. This saves only the upper address. Every byte or word still needs its
own lower address and its own strobe, and reading the same unit of a DWORD
twice is not allowed. The modes `0x8E` and `0x8F` have no FIFO select (54 p.
71), so address the FIFO registers there.

A cycle that may not have happened leaves the chip's transfer counter unknown.
The data sheets name only a low-power state as something that clears it. Close
the controller, add this case to the recovery table and require a chip reset
through the external pin.

Build option `LAN925X_ENABLE_PARALLEL_BUS`, off by default.

## Acceptance tests

Extend the chip model with the bus pins and the transfer counters. Run the
register, buffer, event, clock and reset suites on every legacy mode of each
part and compare device effects with SPI `0x80`. Interrupt a DWORD after each
unit, for reads and writes. Test a FIFO burst that crosses a DWORD, a wrong
byte order and a mode loaded from EEPROM that differs from the declaration.
Confirm that a default build contains no bus code.

## Review and checkpoint

Confirm that no named operation gained a second implementation. Check PDI
values and register offsets against the tables of each part.

Record `parallel-legacy` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
