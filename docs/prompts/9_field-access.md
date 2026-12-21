# 9 — Enforce register ownership and read side effects

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [8](8_verify-compatibility.md)

## Source audit

[Register catalog](../reference/register-catalog.md), [typed selectors](../../include/LAN925x/Registers.h) and [acknowledgements](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Introduce internal access rules indexed by device, route, direction, width,
mask, effect and responsible operation. Expose read access to reviewed passive
fields only. Explicitly classify every current selector as accessible, reserved
for a named operation or unavailable for that part. Add a table-driven coverage
check that fails for an unclassified selector. Do not expose arbitrary offsets,
implicit widening or a generic register dump.

Start the [per-part inventory](COVERAGE.md#close-gaps-by-feature) from the
actual host, ESC and PHY register tables. Include unlisted fields, access
by direction, effects, and the planned operation, refusal or next stage for
each gap. Cover write protection at `0x0020/21` and `0x0030/31` and physical
read/write offset `0x0108`. Verify PDI observations and denied writes.

## Acceptance tests

Extend the catalog suite with per-model coverage, last legal bank and first
invalid bank. Distinguish system `0x030C` from the core error counter. Prove
passive reads cannot pop a FIFO, read AL Control, acknowledge SM activation or
consume a PHY or latch interrupt. Exercise an adjacent clear-on-read field
without touching it.

## Review and checkpoint

Compare field permissions and side effects with the PDI columns. Try reserved
selectors and invalid casts.

Record `field-access` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
