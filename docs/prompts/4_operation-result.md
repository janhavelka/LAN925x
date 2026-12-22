# 4 — Preserve independent operation and transfer outcomes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [2](2_spi-discovery.md), [3](3_chip-inventory.md)

## Source audit

[Probe contract](../host-probe.md),
[public types](../../include/LAN925x/HostProbe.h) and
[implementation](../../src/HostProbe.cpp). Start with the early returns in
`timely`. Read the [consumer contract](../architecture.md#consumer-contract).

## Implementation and limits

Add a self-contained result header to the public umbrella. Give callers a
stable primary code, operation, phase, address space and offset, counts,
native and cleanup errors. Capture late return, generation change, possible
device effects and invalid time independently on each attempt. Preserve the
first failure and cumulative known progress through cleanup.

Name what is still open after a failure as separate flags: transfer not
retired, bus not released, CSR command outstanding, FIFO engine active, buffer
possibly opened and write possibly committed. Each flag states what the caller
must do next. Later prompts use these flags instead of a general request to
reconcile. Include a `Pending` outcome for operations split into start and
check calls ([L925-D15](../decisions.md)).

Append one defaulted field to `SpiTransfer` that says whether any clock may
have been issued. Its default is unknown. `sent == 0` alone never proves that
nothing happened. Keep `ProbeStatus` names and numeric values, positional
`SpiProfile` and `SpiTransfer` initialization, `hostReadBytes` and the
`probeHost` signature.

## Acceptance tests

Extend `tests/test_host_probe.cpp`. Combine reset, deadline equality, a short
prefix and failed release in one exchange. Recover every observation, reject
the word and issue no retry. Distinguish a refusal before CS from an unknown
clocked prefix. Compile an unchanged positional caller that also checks each
`ProbeStatus` value, and both headers alone.

## Review and checkpoint

Review the fault precedence table against the old API. Independently inject
simultaneous failures.

Record `operation-result` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
