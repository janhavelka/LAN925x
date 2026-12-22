# 60 — Drive the parallel bus from ESP32-S3

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [7](7_idf-port.md), [59](59_parallel-direct.md)

## Source audit

[SDK review](../reference/esp-idf.md), the port contract in
[prompt 7](7_idf-port.md), the bus port from
[prompt 57](57_parallel-cycles.md) and the ESP32-S3 pin list in the pinned
SDK.

## Implementation and limits

Add an example bus port as an option of the bring-up app. Check in the pinned
SDK whether a peripheral can perform read cycles. Its parallel LCD driver is
made for writes. If none can, drive the pins through GPIO registers in short
sections with a stated maximum duration.

An 8-bit multiplexed bus with two address phases needs 13 signals and is the
first configuration. Add 16-bit and WAIT_ACK as options if the pins allow it.
Require every pin explicitly and refuse pins used by flash, PSRAM, USB or
straps. Keep all strobes inactive and the data pins as inputs from boot until
the first cycle and between cycles.

Build option `LAN925X_ENABLE_PARALLEL_BUS`, off by default.

## Acceptance tests

Put a seam around the pin accesses and compare the edge order with the cycle
planner on the host. Reject a missing or duplicate pin and a mode the port
cannot run. Test a WAIT_ACK timeout and a stop between address and data. Build
with the pinned SDK in CI, with and without the option.

## Review and checkpoint

Look for any moment at which both sides could drive the data pins. Do not
claim a bus rate from a build.

Record `parallel-port` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
