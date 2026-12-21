# 7 — Read one indirect core field under exclusive ownership

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [4](4_host-framing.md), [6](6_access-state.md)

## Source audit

[Indirect command sequence](../reference/registers.md#indirect-core-registers) and [AN1995 interruption case](../reference/implementations.md#stack-boundaries).

## Implementation and limits

Implement the private `0x80` CSR read primitive. Validate the entire range below
`0x1000`, 1/2/4-byte widths, natural alignment and the requested route before
I/O. During validation accept only the next required recipe read. Require idle,
issue one CMD, bound the busy polls and extract the low DATA bytes only on
completion. Retain ownership and quarantine unresolved command state after
faults.

## Acceptance tests

Assert `0xC0010140`, `0xC0020110` and a legal aligned four-byte read from
scripted data. Reject 0, 3, 5, odd pairs, unaligned words, process RAM and
`0x82` with zero calls. Interrupt between CMD and DATA with a second request,
reset or deadline. Ensure no overwrite, stale DATA read, infinite poll or second
launch.

## Review and checkpoint

Reconstruct the idle, request, wait and data frames without using the production
encoder.

Record `csr-read` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
