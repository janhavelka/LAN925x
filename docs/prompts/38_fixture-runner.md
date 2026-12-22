# 38 — Automate chip tests from one host script

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [37](37_console.md)

## Source audit

[Qualification record](../verification.md),
[printable worksheet](../reference/LAN925x-bring-up.pdf) and
[example boundary](../../examples/README.md).

## Implementation and limits

Provide one Python script, `tools/lan925x_hil.py`, that drives the console
over the scripted host executable by default or an explicitly selected serial
port. Match replies by request number, boot identifier and firmware identity.
Record configuration, case, limits, results and errors in one file per run.
Support listing and a dry run without device discovery. Keep it out of the
package. No service, database or second script.

## Acceptance tests

Register the host console run in CI and execute it locally. Test stale and
reordered replies to an identical command, a reboot during a run, wrong part
or firmware, missing output, timeout and interruption after execution but
before the reply. Never repeat a consuming read, write or disruptive
command after a lost reply.
Unknown and skipped cases cannot count as passed. Scripted results cannot
become hardware evidence.

## Review and checkpoint

Replay invalid and reordered transcripts and check the recorded identity
against the original request.

Record `fixture-runner` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
