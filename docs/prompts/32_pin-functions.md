# 32 — Operate GPIO and LED functions per package

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [13](13_csr-write.md)

## Source audit

[Pin tables](../hardware.md#connections-to-reserve),
[conflict list](../hardware.md#documentation-conflicts-and-errata) and GPIO
sections on 52 p. 201, 53 p. 267 and 54 p. 288.

## Implementation and limits

Provide named access to General Purpose Output `0x0F10` and Input `0x0F18`,
RUN and ERR LED override `0x0138/9`, LED_DIS in PMT_CTRL and the 53/54 HW_CFG
LED polarity bits. Decode the readable extended PDI configuration and compare
it with the declared routing. Strap-only selections stay declarations.

GPO is writable by both the network and the PDI, and it stays readable and
writable when no pin is available. Readback therefore proves no pin. GPI then
reads zero. Digital output data at `0x0F00` is read-only here. An AL Status
change cancels a RUN override and a new error cancels an ERR override, and the
override register always shows the current LED output. `0x0139` is reserved on
52. Refuse an undeclared or disputed pin.

## Acceptance tests

Check overrides, their cancellation and the reserved 52 field. Exercise
noncontiguous allowed pins, wrong package, three-port conflicts and an ERRLED
ground conflict. Verify that disabled routing yields a refusal without a
write. Test a partial update without clobbering unrelated bits and a
concurrent network write to GPO.

## Review and checkpoint

Reconcile GPIO availability and ownership with the pin and mode tables. List
pins that only a meter can check.

Record `pin-functions` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
