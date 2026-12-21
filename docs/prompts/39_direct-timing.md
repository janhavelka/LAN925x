# 39 — Preflight direct SPI instructions and internal timing

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [4](4_host-framing.md), [5](5_startup-recipe.md)

## Source audit

[Preliminary direct timing](../spi.md#direct-timing), §§9.2–9.3 and tables 9-1, 9-3 and 9-4 of [53 and 54](../reference/README.md). AN3621 tables 3 and 7 cover offsets and PDIs only.

## Implementation and limits

Build an offline capability and timing matrix for `0x82`. Separate core and RAM
from upper-window system registers. Prove first, interior, boundary, final and
pending-write waits for each opcode and frequency. Account for actual dummy
counts and sample edges. Compare static framing to an explicitly supported pause
or WAIT_ACK port, with polarity, drive, pin conflict and finite timeout. An
opaque exchange cannot promise arbitrary gaps.

## Acceptance tests

Reject 52, invalid windows, continuous zero-dummy core READ at 20 MHz and
unsupported hidden gaps. Test 370, 610, 250 and 490 ns boundaries and
posted-write overlap once. Verify length 127/128 offline. Keep SETCFG disabled
until figures 9-1 and 9-2 agree with table 9-3 or a revision-specific
clarification resolves the discrepancy. Check the final indices 39 and 25
against table index 38. Never infer timing from a successful ID read.

## Review and checkpoint

Work out worst-case timing independently using actual SCK and verify the pin
multiplexing conditions.

Record `direct-timing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
