# 92 — Guide the operator through approvals, execution and recovery

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).
Work offline only. No device discovery, hardware traffic, provisioning or flashing.

Prerequisites in [sequence](SEQUENCE.json) · [91](91_equipment-adapters.md)

## Deliverable

Provide a guided operator workflow in [the campaign CLI](../../tools/lan925x_hil.py)
using the fixture, transport and acquisition paths from 89–91. Exercise it
with scripted input, simulated instruments and fake time only.

1. Show the planned scope, connections, required limits, missing equipment,
   exclusions, prerequisite reviews, next action and current result. Separate
   preparation, admission, action approval, measurement and restoration.
   Keep the operator and independent reviewer distinct. Record each
   permission against the current fixture, evidence and request.
2. Resolve the [confirmation timing](../campaign-rehearsal.md#attended-use).
   The [firmware](../../examples/esp_idf_bringup/main/main.cpp) currently
   waits ten seconds after its greeting. The timing in [88](../reports/prompt_88.md)
   covers software inspection and issuance only. Move all eligible setup
   before the greeting. Measure the complete path including human delay.
   If a protocol change is needed, update both endpoints and their tests.
   Require a fresh, explicit decision for the actual boot and request.
   Keep the wait bounded and reject expiry without automatic confirmation.
3. Support pause and resume only at a verified safe boundary. On interruption
   show the first failure, outstanding requests, recovery steps and required
   independent checks. Preserve claims, original records and reviewer
   decisions across restarts. Never let a progress display imply permission.

## Acceptance tests

Script a firmware trial, an external observation, a denied intrusive action
and an incomplete prerequisite. Exercise realistic operator delays, decisions
just before and after expiry, cancellation during transfer, a changed
admission, lost reply and failed restore. Compare emitted bytes and permit
digests with the expected transcript. Check that only a current approval can
issue one action, that uncertain effects prevent a second issue, and that
the private log and redacted report agree.

## Review and checkpoint

Record `operator-workflow` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
Include the checks, negative controls and unresolved inputs. Claim no physical results.
