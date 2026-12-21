# 35 — Validate muxed GPIO and LED functions per package

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md), [13](13_sync-managers.md)

## Source audit

[Pin tables](../hardware.md#connections-to-reserve), [conflict list](../hardware.md#documentation-conflicts-and-errata) and [EEPROM configuration](../hardware.md#eeprom-and-initial-configuration).

## Implementation and limits

Describe the declared routing and the readable extended PDI configuration
separately. Expose supported observations and only legal PDI LED or GPIO actions
with explicit ownership and allowed pins. Distinguish SPI plus GPIO, standalone
digital I/O, alternate functions and network-controlled outputs. Keep strap-only
selections as declarations. Never guess a pin number or drive an unverified pad.

## Acceptance tests

Check RUN and ERR overrides, including reserved 52 fields. Exercise
noncontiguous allowed pins, wrong package, three-port conflicts, SYNC/LATCH
contention, an ERRLED ground conflict and emulation straps. Verify that disabled
or disputed routing yields a refusal without a write. Test a partial update
without clobbering unrelated bits.

## Review and checkpoint

Reconcile GPIO availability and ownership with pin mux and mode tables. List
test-only and physically unavailable routes.

Record `pin-functions` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
