# 59 — Use direct mapped access on the parallel bus

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [53](53_direct-parity.md), [58](58_parallel-legacy.md)

## Source audit

HBI chapters: 52 §9 (from p. 62), 53 §8 (from p. 68) and 54 §8 (from p. 68),
§8.4.3 for direct mapped cycles, their timing from 53 p. 120 and 54 p. 131,
and the PDI table on 53 p. 368 and 54 p. 390.

## Implementation and limits

Add the direct mapped modes: `0x90–0x95` on 53 and 54, `0x96` and `0x97` on 54
only. Core registers and process RAM appear at their own addresses, system
registers from `0x3050`. Reuse the window sessions, the pending-write rule and
the 8 KiB window of [prompt 52](52_direct-writes.md).

Accesses to the core can be one byte or one word wide. In 16-bit modes byte
enables select the byte. In indexed mode they are bits 16 and 0 of the index
register. On a board designed for LAN9252 the two pins may be open and then
select both bytes, so refuse a single-byte access unless the declaration says
they are connected. System registers still need complete DWORDs.

Every read and every access after a posted write has to wait. Offer two
methods. A fixed wait uses the worst case to valid data. That is the WAIT_ACK
time plus 5 ns, for example 320 ns for a 16-bit read on 53 and 580 ns with a
16-bit write pending. A non-posted write also waits for its own internal cycle
(53 p. 78). WAIT_ACK uses a bounded wait and must match the loaded polarity,
drive and delay. Support posted and non-posted writes as selected in `0x0152`.

Build option `LAN925X_ENABLE_PARALLEL_BUS`, off by default.

## Acceptance tests

Test odd addresses, single bytes, words and both byte orders, a read directly
after a posted write and a window across `0x1FFF/0x2000`. Inject WAIT_ACK
stuck in either state, an open byte enable and an interrupted access. Produce
each fault listed for the parallel modes in `0x030E`. Run the direct parity
suite and compare the results with `0x82`. Refuse every mode on 52.

## Review and checkpoint

Rebuild one read and one write per mode family from the timing figures,
including the time for a pending write.

Record `parallel-direct` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
