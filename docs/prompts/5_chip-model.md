# 5 — Build a scripted chip model for all host tests

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [4](4_operation-result.md)

## Source audit

[Instruction formats](../spi.md#instructions),
[register spaces](../reference/registers.md#address-spaces-and-readiness),
[access effects](../reference/register-catalog.md#side-effects-to-account-for)
and the existing fake in
[test_host_probe.cpp](../../tests/test_host_probe.cpp).

## Implementation and limits

Add `tests/support/ChipModel.h`, a test-only model behind an `SpiPort` with a
controllable clock. It decodes raw MOSI bytes with its own tables and never
includes production framing or address helpers. Cover the system registers
used by discovery, READY and wake behavior, the CSR command engine and a core
register space with PDI rights and read effects.

Provide hooks that later prompts fill in for FIFO engines, SyncManager
buffers, AL events, clocks, EEPROM, MII and PHYs. Add fault injection at any
byte: rejection before CS, short or late return, lost reply after acceptance,
reset, stuck busy and failed release. Record accepted device effects
separately from what the host was told. Support two instances on separate
buses and on one shared bus. Keep the model out of the package.

## Acceptance tests

Replay every existing probe vector through the model for all five profiles and
get unchanged results. Feed hand-written legal and illegal frames from the
data sheets, including a wrong final SI level, a wrong length byte and an
early CS. Show that a deliberately wrong production byte order fails.

## Review and checkpoint

Check that no expected value comes from production code. Later prompts extend
this model and never add a second one.

Record `chip-model` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
