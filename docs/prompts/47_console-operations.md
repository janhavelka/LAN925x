# 47 — Expose chip operations and self-tests in the shared CLI

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [45](45_fixture-cases.md), [46](46_console-parser.md)

## Source audit

[Host probe](../host-probe.md), [register effects](../reference/register-catalog.md#side-effects-to-account-for) and [verification contract](../verification.md).

## Implementation and limits

Connect explicit live commands to the public API through the same single owner
as the exerciser. Include probe, validate, permitted reads, diagnostics, PHY,
events, clocks and named self-tests. List availability and prerequisites per
profile. Make consuming reads explicit. Require a separate maintenance build,
trusted local authorization and a single-use operation permit for disruptive
cases. No unrestricted raw write, automatic polling loop or product command
shell. Reconcile the entire stage 45 inventory with accessible commands, named
tests or an explicit reason for exclusion. Show blocked and unsupported
operations without enabling them.

## Acceptance tests

Replay success and refusal transcripts. Exercise a stale permit after reset, a
busy owner, hidden clear-on-read, an invalid range, a timed-out write and failed
CS release. Local input cannot grant itself access. A default build must reject
maintenance including EEPROM writes with zero operations. Output includes phase,
generation, known progress, native and cleanup errors and possible effects.

## Review and checkpoint

Compare resulting SPI transcripts with direct API calls and check for alternate
paths bypassing the grant.

Record `console-operations` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
