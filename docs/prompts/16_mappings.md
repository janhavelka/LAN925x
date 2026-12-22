# 16 — Observe SyncManagers and FMMUs and perform owned manager actions

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md)

## Source audit

[Manager and mapping layout](../reference/process-data.md#cross-check-the-silicon),
[AL event ownership](../reference/events-and-clocks.md#who-acknowledges-each-al-event)
and [index rules](../reference/register-catalog.md#which-index-to-use).
SyncManager registers on 53 pp. 343–347.

## Implementation and limits

Decode each manager's start, length, direction, mode, control and live status
from offsets +0 to +5. Enable and Repeat Request exist only at +6, and reading
+6 acknowledges the activation change. A passive snapshot therefore reports
enable as unknown or last captured. Provide one named operation that reads +6,
returns the captured byte and records the acknowledgement. Provide PDI
deactivate, reactivate and repeat acknowledge at +7. A stack needs all three.

Decode FMMU logical and physical starts, bit range, length, direction and
enable with wide checked arithmetic. No FMMU writes.

The network can remap at any time without a chip reset. The driver cannot
detect that by itself. Define a mapping token that the caller creates after
its stack has checked the configuration and revokes on an activation change,
AL transition or reset. Bind it to controller, reset generation, manager,
direction, mode and span. The driver checks the token and promises nothing
about remaps the caller has not reported.

## Acceptance tests

Exercise SM3 and reject SM4 on 52. Accept SM7 and reject SM8 on 53/54. Do the
same for FMMU 2 and 7. Inject activation between fields and simultaneous
changes to two managers. A diagnostic read must avoid +6. A write to +7 must
preserve the other defined bit. Cover bit-only mappings, a reversed bit range,
an inactive entry and a range crossing the device limit. Change a mapping and
restore it with an unchanged reset generation. A revoked token must fail with
zero traffic.

## Review and checkpoint

Compute the same first and last bit from a separate table. Reconcile tables
11-19 and 11-20 with the smaller ranges in the headings.

Record `mappings` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
