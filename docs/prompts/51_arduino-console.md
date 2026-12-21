# 51 — Build the same diagnostics for an Arduino-hosted S3

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [47](47_console-operations.md)

## Source audit

[Portable source list](../../cmake/LAN925xSources.cmake), [example conventions](../../examples/README.md) and [distribution checks](../../CONTRIBUTING.md).

## Implementation and limits

Add an opt-in PlatformIO Arduino-ESP32 S3 example on an explicitly pinned IDF
5.5 based environment. Compile the portable library and shared console with
`-std=gnu++17 -fno-rtti`. Keep Arduino types in the example. Default to a
simulated port or an offline prompt. Only enable live I/O for a separately
reviewed finite adapter. Do not install or change global toolchains.

## Acceptance tests

Compile an isolated consumer, compare host and example grammar with the same
transcript and verify a headless client links without console symbols. Test an
unsupported configuration with no traffic. Identify toolchain, framework and
linking mode. Record missing toolchains as blocked. Build evidence does not
establish a working port.

## Review and checkpoint

Review framework includes, hidden allocations and default serial or GPIO side
effects at application startup.

Record `arduino-client` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
