# 15 — Expose link and application register handshakes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md)

## Source audit

[Core map and PDI rights](../reference/register-catalog.md#primary-evidence)
and
[event consumption](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Expose passive data link, DL Control including the alias enable bit, station
and port observations separately from a named AL Control consume operation.
Transfer both control bytes once. Provide writes of AL Status `0x0130` and AL
Status Code `0x0134`. The data sheets give no order, so write the code first
as existing stacks do and say so. Report which of the two may have committed.

AL Status is writable only while Device Emulation in `0x0141[0]` is off (53 p.
309). With it on, AL Status mirrors AL Control and no AL Control event occurs.
Refuse the writes in that mode. Station Alias is writable by the PDI on all
parts. Return raw requests to the caller. No state transition decisions, error
policy or mailbox service.

## Acceptance tests

Check port counts, alias versus address and masked link bits. A passive
snapshot must leave AL Control pending. Simulate a request arriving during
acknowledgement, a failed second status write and a lost control read. Run the
same calls with identical valid EEPROM status but device emulation on. Verify
that no subsequent state is chosen automatically.

## Review and checkpoint

Audit the allowed PDI directions and build a two-request race fixture.

Record `al-dl` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
