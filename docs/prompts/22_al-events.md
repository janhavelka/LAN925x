# 22 — Service one bounded pass of pending AL events

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [12](12_al-dl.md), [13](13_sync-managers.md), [20](20_handoff-faults.md), [21](21_host-irq.md)

## Source audit

[Event ownership and race vector](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Return the raw 32-bit AL request, selected mask and pending causes. Keep network
ECAT events distinct. Provide an owner-requested AL mask update and readback at
`0x0204`. Respect reserved bits and leave unowned sources unchanged. Deny PDI
writes to `0x0200`. Allow only explicit owner acknowledgements. Recheck a valid
session under a pass and time bound. Preserve residual or possibly consumed
events at exhaustion. Supply a caller-driven poll for missed edges. The caller
schedules rechecks and owns ISR notification. No task, interrupt installation or
stack dispatch table in the library.

## Acceptance tests

Inject request `0x0401`, consume AL Control once and fail just after opening
SM2. Raise bit 6 while the line stays asserted. For an intact session require a
bounded recheck, rejected image and no duplicate acknowledgement. On a bus fault
retain possible effects and unknown pending work. Do not recheck until fresh
startup and reconciliation. Test an event arriving during clear, a lost edge, an
unauthorized mask change, a lost mask write and a frozen clock. Unhandled
watchdog or clock causes stay pending.

## Review and checkpoint

Trace every acknowledgement to the operation that consumes it. Verify no SPI
occurs in interrupt context.

Record `event-service` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
