# 12 — Enforce register ownership and read side effects

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [3](3_chip-inventory.md), [11](11_verify-compatibility.md)

## Source audit

[Register catalog](../reference/register-catalog.md),
[typed selectors](../../include/LAN925x/Registers.h), the inventory from
[prompt 3](3_chip-inventory.md) and
[acknowledgements](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Introduce internal access rules indexed by device, route, direction, width,
mask, effect and responsible operation. Add selectors for the core rows the
inventory shows as missing from the catalog, among them `0x0020/21`,
`0x0030/31`, `0x0040`, `0x0108`, digital output data `0x0F00`, General Purpose
Output `0x0F10`, General Purpose Input `0x0F18` and User RAM `0x0F80`. Expose
reads of reviewed passive fields by selector.

Classify every selector as readable, reserved for a named operation or
unavailable for that part, and keep it consistent with the inventory. A
reserved field names the operation that owns its effect. Arbitrary offsets,
implicit widening and a register dump stay out.
[Prompt 34](34_stack-access.md) later adds a checked address form on the same
rules.

## Acceptance tests

Extend the catalog suite with per-model coverage, last legal bank and first
invalid bank. Distinguish system `0x030C` from the core error counter. Prove
that passive reads cannot pop a FIFO, read AL Control, acknowledge SM
activation or consume a PHY or latch interrupt. Exercise an adjacent
clear-on-read field without touching it. Fail on a selector without a class.

## Review and checkpoint

Compare field permissions and side effects with the PDI columns. Try reserved
selectors and invalid casts.

Record `field-access` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
