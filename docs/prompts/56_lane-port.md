# 56 — Drive four data lines from ESP32-S3

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [7](7_idf-port.md), [55](55_lane-transport.md)

## Source audit

[SDK review](../reference/esp-idf.md), the pinned `spi_master` source and the
port rules in [prompt 7](7_idf-port.md).

## Implementation and limits

Add an example port for the multi-lane interface from
[prompt 55](55_lane-transport.md). ESP32-S3 sends command, address, dummy and
data phases with separate line counts in half-duplex mode. Map each documented
opcode to that model and refuse the ones it cannot express. Keep the
retirement, frequency and CS rules of the four-wire port. Build it as an
option of the bring-up app with explicit pins for all four data lines.

Build option `LAN925X_ENABLE_MULTI_LANE`, off by default.

## Acceptance tests

Test the phase mapping on the host against the frames of the lane transport.
Inject acquisition, transfer and release failures. Reject a missing data pin
and an unsupported combination before CS. Build with the pinned SDK in CI,
with and without the option.

## Review and checkpoint

Compare dummy cycles and turnaround with the SDK source and list every opcode
that ESP32-S3 cannot send.

Record `lane-port` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
