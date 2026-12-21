# 3 — Preserve independent operation and transfer outcomes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [2](2_spi-discovery.md)

## Source audit

[Probe contract](../host-probe.md), [public types](../../include/LAN925x/HostProbe.h) and [implementation](../../src/HostProbe.cpp). Start with the early returns in `timely`.

## Implementation and limits

Add a self-contained result header to the public umbrella. Give callers a stable
primary code, operation, phase, address space and offset, counts, native and
cleanup errors. Capture late return, generation change, possible device effects
and invalid time independently on each attempt. Preserve the first failure and
cumulative known progress through cleanup.

Extend the existing probe additively. A CS edge can wake the part. Keep invalid
RX out of `value`. Document how existing code can keep using `ProbeStatus` and
`matched()`.

## Acceptance tests

Extend `tests/test_host_probe.cpp`. Combine reset, deadline equality, a short
prefix and failed release in one exchange. Recover every observation, reject the
word and issue no retry. Distinguish zero attempts from an unknown clocked
prefix. Compile an unchanged aggregate caller and both headers alone.

## Review and checkpoint

Review the fault precedence table against the old API. Independently inject
simultaneous failures.

Record `operation-result` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
