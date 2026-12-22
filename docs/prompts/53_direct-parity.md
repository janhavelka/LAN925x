# 53 — Run the existing suites on both SPI modes

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [40](40_idf-exerciser.md), [52](52_direct-writes.md)

## Source audit

[Direct-mode limits](../spi.md#direct-timing) and
[event ownership](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Parameterize the existing public tests by PDI and run them on `0x82` for both
larger parts: registers, stack access list, buffers, events, clocks, services
and resets. Compare results and device effects. Fix differences in the shared
path. Add the `0x82` profile to the example build, the cases and the
inventory. Test the direct-only faults behind error code `0x030E` here. Keep
an explicit list of refused features and name the prompt that adds each one.

Build option `LAN925X_ENABLE_DIRECT_SPI`, off by default.

## Acceptance tests

Include pending interrupts, a failed timestamp half and a partial final write.
Confirm rejection on 52 and that direct maps never touch the indirect
registers. Count chip selects for one cyclic exchange on both modes. Host
parity says nothing about electrical timing.

## Review and checkpoint

Look for an implementation error that both paths would share.

Record `direct-parity` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
