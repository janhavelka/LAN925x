# 88 — Rehearse all cases offline and freeze the HIL bundle

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [87](87_campaign-options.md)

The [completed rehearsal](../reports/prompt_88.md) covers the original
file-based workflow. Use [93](93_integrated-rehearsal.md) for the new
operator workflow and the final freeze before campaign 94.

## Deliverable

With no ports, hardware or flashing, perform an independent end-to-end
rehearsal of [campaign 94](94_hil-campaign.md). Use one command through
[the existing runner](../../tools/lan925x_hil.py). Finish every software
fix before handing the procedure to the operator.

1. Compare `python tools/lan925x_hil.py --campaign-plan` to the
   [case specifications](README.md#hil-cases), [chip inventory](COVERAGE.md)
   and reports 64, 86 and 87. Inventory actual callable code and independently
   checked results for every trial. Test an execution path for each case
   using models or equipment replays. A listing or compiled binary alone
   is insufficient. Verify bounded waits and the order of all dependencies.
2. With the same implementation, exercise full offline execution, single
   profile, missing equipment, denied permission, unknown silicon, mixed
   images, wrong timing units, stopped runs and failed restoration. Simulate
   a host restart after an effect but before a reply. Resume only from a
   verified safe boundary and fresh admission. Require a deliberate external
   decision for uncertain state. Never replay a disputed command.
3. Generate and check the campaign summary and individual case reports from
   synthetic records **in a temporary copy**. Check status and provenance,
   missing and duplicate trial rejection, private-data filtering and blocked
   dependents. Verify one missing case prevents a full pass. No host,
   scripted, stale or partial record can fill a physical result. Reproduce
   measured statistics independently from the supplied data.
4. Fix gaps and rerun affected checks. Run the full host suite in both
   default and all-feature builds, both package checks and the applicable
   pinned firmware builds. Test disabled and diagnostic configurations.
   Keep the default firmware inert. Review production boundaries and run
   the instructions from a clean checkout, using the synthetic inputs.

## Freeze and checkpoint

Freeze the reviewed source, toolchains, dependency revisions, firmware
variants, runner, plan, test vectors, acceptance limits, workload, capture
formats and operating procedures. Record exact revisions and digests.
Keep board-specific inputs private. Prepare the procedure to bind a
declared fixture and its matching built image before connection. If a
new board requires a program change or another build, return to offline
preparation and rerun affected checks before the attended session.

Give the operator one tested campaign command, an offline rehearsal command,
equipment and setup checklists by profile, pause and recovery instructions,
storage limits, record locations and expected outcomes. Keep separate
authorization points for each intrusive action. Demonstrate that campaign
mode refuses a changed bundle and requires explicit live selection. Preserve
single-case diagnostics. Do not auto-enable live operation on host success.

Record `campaign-bundle` in the [report](../reports/index.md) and
[ledger](PROGRESS.md). Require all 21 cases prepared and all software
checks passed before completion. List remaining **physical** evidence only.
Keep raw records and private declarations out of Git.
