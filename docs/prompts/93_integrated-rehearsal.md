# 93 — Rehearse the complete operator workflow and freeze the tested bundle

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).
Work offline only. No device discovery, hardware traffic, provisioning or flashing.

Prerequisites in [sequence](SEQUENCE.json) · [92](92_operator-workflow.md)

## Deliverable

Rehearse [the attended campaign](94_hil-campaign.md) end to end using the
same interfaces the operator will use, with fake devices, simulated time
and retained exports. Include the whole path from blank fixture declaration
through builds, approval, transport, acquisition, comparison, restoration
and reporting. Keep all sessions isolated from real endpoints.

1. Reconcile the [case register](README.md#hil-cases), [inventory](COVERAGE.md)
   and generated selectors with all 21 cases. Compare with [88](../reports/prompt_88.md)
   and account for every change from its 243 profiles, 3,691 target selections,
   1,296 equipment comparisons and 397 exclusions. Independently recompute
   timing, workload, coverage and exclusion totals from the inputs.
2. Exercise loss, refusal, conflicting authorizations, expiry, partial writes,
   operator cancellation, power interruption in the model, process restart,
   changed firmware and missing evidence. Prove a missing case prevents a
   full result. Confirm that preparation and simulation cannot issue live
   commands or contribute physical credit.
3. Run the [standalone checks](../../CONTRIBUTING.md#standalone-acceptance),
   package consumers, pinned firmware matrix and controls. Verify the
   operator commands from a clean checkout. Update the [handoff](../campaign-rehearsal.md)
   with setup, measured time budgets, storage, safe stop, recovery, evidence
   review and the exact offline and attended commands.
4. Replace the historical rehearsal freeze. Bind the reviewed source,
   instructions, test vectors, acceptance limits, dependencies, artifacts
   and procedures. Verify rejection after changes to any bound input.
   Demonstrate a synthetic fixture binding and a separately verified
   rehearsal-only bundle. Neither authorizes real hardware.

## Acceptance tests

Require independent review of every implementation stage and the complete
offline rehearsal. Record exact revisions, hashes, checks and exclusions.
Demonstrate that an unbound or unapproved fixture is refused. Before 94,
prepare and independently verify each actual private declaration, build
and new bundle offline. Repeat affected checks and this freeze for any
changed input. An unavailable fixture keeps physical entry closed without
preventing completion of the synthetic rehearsal.

## Review and checkpoint

Record `integrated-bundle` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
Include the checks, negative controls and unresolved inputs. Claim no physical results.
