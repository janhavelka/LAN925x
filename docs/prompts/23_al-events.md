# 23 — Service one bounded pass of pending AL events

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [15](15_al-dl.md), [16](16_mappings.md), [21](21_buffer-handoff.md), [22](22_host-irq.md)

## Source audit

[Event ownership and race vector](../reference/events-and-clocks.md#who-acknowledges-each-al-event).
AL Event Mask on 52 p. 250, 53 p. 321 and 54 p. 343.

## Implementation and limits

Return the raw 32-bit AL request, selected mask and pending causes. Keep
network ECAT events distinct. Provide a mask update and readback at `0x0204`.
Its reset value `0x00FFFF0F` leaves SM activation, EEPROM emulation and
watchdog events off the IRQ line. Document that a caller must enable or poll
them. Deny PDI writes to `0x0200`.

Allow only explicit acknowledgements through the operation that owns each
cause. For an activation change return which managers changed and which
Activate bytes were consumed. Recheck under a pass and time bound. Preserve
residual or possibly consumed events at exhaustion. Supply a caller-driven
poll for missed edges. No task, interrupt installation or stack dispatch table
in the library.

## Acceptance tests

Inject request `0x0401`, consume AL Control once and fail just after launching
the SM2 read. Raise bit 6 while the line stays asserted. For an intact session
require a bounded recheck, rejected image and no duplicate acknowledgement. On
a bus fault keep possible effects and stop until recovery. Test an event
arriving during clear, a lost edge, a lost mask write, the reset mask and a
frozen clock. Unhandled causes stay pending.

## Review and checkpoint

Trace every acknowledgement to the operation that consumes it. Verify no SPI
occurs in interrupt context.

Record `event-service` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
