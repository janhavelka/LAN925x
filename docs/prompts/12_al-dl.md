# 12 — Expose link and application register handshakes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md)

## Source audit

[Core map and PDI rights](../reference/register-catalog.md#primary-evidence) and [event consumption](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Expose passive data link, station and port observations separately from a named
AL Control consume operation. Transfer both control bytes once under the stack
owner's grant. Allow explicit legal AL Status and Status Code publication with
documented ordering and partial effects. Respect emulation and owner
restrictions. Account for Station Alias and AL Control write effects with
explicit owner actions where permitted and tested refusals otherwise. Return raw
requests to the caller. No state transition decisions, error policy or mailbox
service.

## Acceptance tests

Check port counts, alias versus address and masked link bits. A passive snapshot
must leave AL Control pending. Simulate a request arriving during
acknowledgement, a failed second status operation and a lost control read.
Report which acknowledgement or status may have committed. Verify that no
subsequent state is chosen automatically.

## Review and checkpoint

Audit the allowed PDI directions and build a two-request race fixture.

Record `al-dl` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
