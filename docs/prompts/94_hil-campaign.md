# 94 — Qualify the frozen build in one attended HIL campaign

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [93](93_integrated-rehearsal.md)

## Entry conditions

This is the sole physical assignment. Verify completion and independent
review of all software through 93. Require its new fixture-bound handoff,
a named operator, explicit fixture and case authority, approved limits,
isolation, inhibited outputs and an independent recovery path. Without those
inputs stay offline and report the blocker. This prompt grants no permission.
No implementation, rebuilding, provisioning or automatic flashing here.

Compare `python tools/lan925x_hil.py --campaign-plan` with the signed-off
scope and frozen bundle. Verify identities, revisions, hashes and limits.
Use **only** the campaign command and settings rehearsed in 93. The planning
command is read-only. It cannot authorize or perform a measurement.

## Run and record

1. Use [cases 65–85](README.md#hil-cases) as the procedure and acceptance
   criteria. Preserve every specified variant, refusal, control and
   independent comparison. Follow case dependencies inside this run.
   Repeat admission for each change of setup. A different board, interface,
   silicon, image, clock or firmware starts a distinct profile. One campaign
   can span multiple attended sessions.
2. Run only approved applicable trials with the declared equipment. Preserve
   peer-only and measurement-only paths. Require the separate permissions in
   each specification, including EEPROM maintenance and boundary scan.
   Keep physical and host evidence distinct. Block missing groups and
   dependents individually. Continue independent cases only in a verified
   safe state under their own authorizations.
3. On unexpected drive, uncertain effect, invalid evidence or failed
   restoration, stop, retain the first failure and follow the rehearsed
   recovery procedure. Never repeat an effect to discover its outcome.
   If a driver, fixture, decoder or procedure needs repair, report it.
   Return the defect to its software owner and repeat 93 before testing
   the revised bundle. Do not patch during measurement or transfer credit.
4. Review the redacted outputs of the runner against private raw records.
   Keep one result per case and profile with limits, uncertainties, actual
   samples, failures and restoration. Generate the linked case reports,
   [ledger](PROGRESS.md) and [report index](../reports/index.md) together.
   Keep private inputs, raw captures and device identifiers outside Git.

## Exit

Record `campaign-evidence` in the [report](../reports/index.md) and
[ledger](PROGRESS.md). Separate the 74 baseline, optional profiles and
unmeasured variants. A case needs passing checks on at least one named
profile for its declared scope. Missing, skipped and failed trials never
count as passing. Keep 94 open until all 21 case records satisfy their
individual exits. Do not claim whole-family coverage, interoperability
or conformance from this campaign.
