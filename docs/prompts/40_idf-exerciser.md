# 40 — Run the console and cases on ESP32-S3

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [7](7_idf-port.md), [38](38_fixture-runner.md)

## Source audit

[ESP32-S3 constraints](../reference/esp-idf.md) and
[component builds](../../examples/README.md).

## Implementation and limits

Extend `examples/esp_idf_bringup/` from [prompt 7](7_idf-port.md) with the
shared cases and console over one application-owned port. Build 20 MHz READ
and 40 MHz FASTREAD configurations. Add an example-owned IRQ and SYNC input
path: the ISR stores a timestamp and wakes the owner, the owner services and
rechecks, and a periodic poll covers missed edges. Report ISR, owner and
first-CS times separately. Bench prompts measure exactly this path.

Add a bench build option that sends one complete hand-written frame through
the example port while the controller is closed. It exists for measurements of
accesses that the library refuses. Every use ends with a new startup. A normal
build does not contain it.

Keep SPI out of ISRs and avoid product profiles. Keep scheduling in the
example.

## Acceptance tests

Test the notification path on the host with the chip model: coalesced wakeups,
an already asserted line, a lost edge, pass exhaustion and an interrupted
acknowledgement. Build in CI with the pinned SDK, with and without a board
declaration, plus an image without the driver. Compare map files for driver
and console inclusion. Exercise a boot without a board, invalid pins and an
unsupported frequency through the non-I/O seam. Prove that the bench frame is
refused while the controller is open and absent from a normal build. No flash
or hardware claim.

## Review and checkpoint

Check that compilation cannot select a real board, start traffic or energize
an output without explicit configuration.

Record `idf-exerciser` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
