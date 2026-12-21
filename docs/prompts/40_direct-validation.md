# 40 — Bootstrap and validate direct register reads

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [8](8_verify-compatibility.md), [9](9_field-access.md), [39](39_direct-timing.md)

## Source audit

[Direct access rules](../spi.md#direct-access-on-0x82) and [loaded configuration](../reference/registers.md#address-spaces-and-readiness).

## Implementation and limits

Implement the smallest provable direct read subset on each larger part. Use safe
first validation reads before trusting the loaded WAIT_ACK configuration. Reuse
the closed recipe, exclusive generation, deadline and field permissions,
including DL Status and `0x0150`. Preserve optional early status independently.
Add an explicit port capability only if required. Leave capture-dependent paths
disabled. If no valid bootstrap exists, report `BLOCKED`.

## Acceptance tests

Compare READ termination and FASTREAD length, dummy and alignment bytes. Inject
incorrect WAIT_ACK polarity, unavailable first data, a stuck wait, a bad PDI or
resources and reset between validation reads. Check `0x0064` versus `0x3064`. No
fallback scan, indirect command or general write may occur on failure.

## Review and checkpoint

Audit the first core access without assuming any loaded control bit. Record the
exact enabled subset.

Record `direct-reads` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
