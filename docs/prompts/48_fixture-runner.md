# 48 — Automate repeatable chip tests and evidence capture

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [47](47_console-operations.md)

## Source audit

[Qualification record](../verification.md), [printable worksheet](../reference/LAN925x-bring-up.pdf) and [example boundary](../../examples/README.md).

## Implementation and limits

Provide an opt-in host runner for the shared console using a scripted endpoint
by default. Allow an explicitly selected local fixture endpoint. Record a
per-run identity, firmware, configuration, case ID, limits, results, errors and
redacted trace references. Support listing and a dry run with no device
discovery or side effects. Keep host tooling and raw logs outside the package.
No persistent service.

## Acceptance tests

Run CI against the scripted endpoint. Test stale responses from another run,
wrong part or firmware, missing output, timeout, malformed records, interruption
and cleanup failure. Never retry a disruptive command after a lost reply. Verify
unknown and skipped cases cannot count as passed and scripted results cannot
become hardware evidence.

## Review and checkpoint

Replay invalid and reordered transcripts and check the recorded identity against
the original request.

Record `fixture-runner` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
