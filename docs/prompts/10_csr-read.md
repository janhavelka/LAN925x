# 10 — Read one core field through a shared access seam

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [6](6_host-framing.md), [9](9_access-state.md)

## Source audit

[Indirect command sequence](../reference/registers.md#indirect-core-registers)
and
[AN1995 interruption case](../reference/implementations.md#stack-boundaries).

## Implementation and limits

Define one private core-access seam for reads and later writes: core address,
width and data in, one result out. All named operations use only this seam, so
the other host interfaces can replace the transport later without touching
them. Implement the `0x80` CSR read behind it.

Validate the range below `0x1000`, 1, 2 or 4 bytes, natural alignment and the
route before I/O. During validation accept only the next required recipe read.
Require idle, issue one CMD, bound the busy polls and extract the low DATA
bytes only on completion. Retain ownership and mark an outstanding command
after faults.

## Acceptance tests

Assert `0xC0010140`, `0xC0020110` and a legal aligned four-byte read. Reject
0, 3, 5, odd pairs, unaligned words, process RAM and `0x82` with zero calls.
Interrupt between CMD and DATA with a second request, reset or deadline.
Ensure no overwrite, stale DATA read, infinite poll or second launch.

## Review and checkpoint

Reconstruct the idle, request, wait and data frames without using the
production encoder.

Record `csr-read` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
