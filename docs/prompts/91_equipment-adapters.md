# 91 — Collect independent equipment and peer observations

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).
Work offline only. No device discovery, hardware traffic, provisioning or flashing.

Prerequisites in [sequence](SEQUENCE.json) · [90](90_campaign-transport.md)

## Deliverable

Connect independent measurements to the existing [capture checks](../../tools/campaign_capture.py),
[optional comparisons](../../tools/campaign_options.py) and [worksheets](../campaign-baseline.md).
Use recorded exports, fake transports and synthetic peers throughout.

1. Map each applicable [case](README.md#hil-cases) to its required channels,
   instruments and independent observations. Implement bounded adapters for
   scope or logic analyzer traces, power and supervisor observations,
   EtherCAT peer records and external host captures. Support a documented
   export format when a device has no declared automation interface.
   Provide executable imports and sample files for each supported path.
2. Keep acquisition separate from expected vectors. Preserve original
   records privately, with source, calibration, units, uncertainty, time
   origin and the trial and fixture association. Reconcile cross-channel
   timestamps and reject ambiguous correlations. Feed measured values to
   the same evaluators used for replay.
3. Distinguish observation from stimulus. Require separate authority for
   active equipment actions. Bound setup, capture, abort and restoration.
   Preserve an independent stop path. Retain equipment-only trials with
   zero target commands and keep unsupported cases explicitly excluded.

## Acceptance tests

Replay each adapter through the campaign interface with known independent
values. Include a peer-only path, a silent bus control, a timing boundary
and a restoration failure. Reject missing or stale channels, wrong units,
calibration or fixture, excessive skew, duplicate or corrupted samples,
simulated evidence presented as physical, and unavailable equipment.
Confirm a missing observation blocks its dependents and cannot become a
pass or a new exclusion. Check that public summaries omit raw captures
and identifiers.

## Review and checkpoint

Record `equipment-observations` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
Include the checks, negative controls and unresolved inputs. Claim no physical results.
