# 13 — Observe SyncManagers and perform owned acknowledgements

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md)

## Source audit

[Manager layout](../reference/process-data.md#cross-check-the-silicon) and [AL event ownership](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Decode the manager's physical start, length, direction, mode, control and live
status. Separate passive reads from the Activate byte that acknowledges changes.
Expose the permitted PDI disable and repeat-acknowledge actions only on explicit
owner requests. Preserve mixed-generation evidence and require the caller to
revalidate a changed mapping. Leave allocation, repeat decisions and mailbox
policy outside.

## Acceptance tests

Exercise SM3 and reject SM4 on 52. Accept SM7 and reject SM8 on 53/54. Inject
activation between fields, reset during acknowledge and simultaneous changes to
two managers. A diagnostic read must avoid offset +6. A write to +7 must
preserve other defined bits and avoid adjacent addresses.

## Review and checkpoint

Compare actual fields with the device tables and try widening a read across the
Activate byte.

Record `sm-fields` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
