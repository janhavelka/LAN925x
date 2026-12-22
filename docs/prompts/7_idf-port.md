# 7 — Provide an ESP32-S3 SPI port and minimal bring-up app

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [6](6_host-framing.md)

## Source audit

[ESP-IDF timeout review](../reference/esp-idf.md#a-timeout-leaves-work-to-finish),
[SpiTransfer](../../include/LAN925x/HostProbe.h),
[consumer contract](../architecture.md#consumer-contract) and
[pinned CI SDK](../../.github/workflows/ci.yml).

## Implementation and limits

Build `examples/esp_idf_bringup/` with an example-owned ESP32-S3 port and an
app that runs the read-only probe once on request. Use polling transfers
without DMA, up to 64 bytes, mode 0, manual CS, 1 µs setup, hold and idle, and
a check of the frequency the SDK reports. These settings match the first known
consumer. Keep queues and DMA out.

Return only when the transfer is retired. The pinned SDK can wait forever for
its bus lock or polling start. Reserve the host for this device so the lock is
uncontended, state the remaining unbounded wait in the port contract and leave
recovery from it to an independent watchdog or reset. That declared limit
completes this prompt. Never return with work in flight or report a supervisor
timeout as retirement.

Require explicit pins, revision, EEPROM profile and board limit at build time.
Without them the app stays offline.

Also add one CMake switch `LAN925X_ENABLE_ALL` that turns on every present and
later `LAN925X_ENABLE_<NAME>` option, and a CI configuration for the host
tests with it. Let the CI job build every ESP-IDF example configuration listed
in one file in the repository. Later prompts then add options and
configurations without a change to the workflow.

## Acceptance tests

Put a thin seam around the SDK calls and test it on the host. Inject
acquisition, transfer and release failures, a frequency mismatch, a reset
generation change and a late return. Show no retained pointer and no RX after
return. Build for ESP32-S3 with the pinned SDK in CI, with and without a board
declaration.

## Review and checkpoint

Trace each SDK wait in the pinned source and list which ones are finite. Do
not claim a timing result from a build.

Record `idf-port` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
