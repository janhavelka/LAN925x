# 37 — Add one bounded test console shared by all examples

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [36](36_fixture-cases.md)

## Source audit

[Library boundary](../architecture.md),
[peer conventions](../library-comparison.md) and
[register effects](../reference/register-catalog.md#side-effects-to-account-for).

## Implementation and limits

Add a portable line processor `examples/common/Lan925xCli` and a host console
in `examples/01_bringup_cli/` with injected I/O. Follow the sibling chip
libraries: `help`, `version`, `selftest` with a final pass, fail and skip
count, and bounded `watch N` and `stress N`. Startup and local commands stay
bus-silent.

Connect live commands to the public API through the one owner: probe,
validate, field reads, diagnostics, PHY, events, clocks, EEPROM read and named
cases. Mark consuming reads in the command name. Disruptive maintenance
commands need a separate build option and a literal confirmation word in the
same line. Do not build sessions, leases or an authorization framework.

Every reply line carries the request number the host sent and a boot
identifier. Each request ends with exactly one terminal line that gives the
result and reset generation. `version` reports firmware and profile identity
once. No raw register write, unbounded loop or product command.

## Acceptance tests

Drive the executable with a deterministic transcript. Cover CRLF, fragmented
input, maximum line and token sizes, overflow, invalid index, excess arguments
and recovery at the next newline. Replay success and refusal for each command
group. Exercise a busy owner, a timed-out write, failed CS release and a
repeated request number. A default build rejects maintenance with zero
operations.

## Review and checkpoint

Compare the resulting SPI transcripts with direct API calls. Check every
operation row of the inventory for a command, a case or an exclusion.

Record `console` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
