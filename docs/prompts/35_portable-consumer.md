# 35 — Exercise the public chip API from a standalone client

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [14](14_reset-recovery.md), [28](28_eeprom-read.md), [31](31_host-timers.md), [32](32_pin-functions.md), [33](33_diagnostics.md), [34](34_stack-access.md)

## Source audit

[Ownership split](../architecture.md),
[host consumer](../../examples/README.md) and
[shared source list](../../cmake/LAN925xSources.cmake).

## Implementation and limits

Add an opt-in portable example and host contract test built against public
headers only. Demonstrate two controllers, declared board values, cold startup
in steps, checked register access, raw manager buffers, an AL event mask
update, event recheck, timestamp capture, passive diagnostics, invalidation
and recovery. Use at most 64 bytes per SPI exchange. Aim for 2 ms per call and
stay below 32 ms, the ceiling of the first known consumer for one bus
dispatch. An image may need several exchanges. Supply opaque bytes and mock
wakeups. No network stack, application state machine, object dictionary,
measurement processing or task framework.

## Acceptance tests

Run three cases separately: independent buses with one failing device, a
shared bus with a device-local refusal, and a shared bus with an uncertain CS
release where the owner must stop both. Revoke a window between transactions.
Assert the maximum exchanges and time per call for every public operation.
Compile a minimal headless client with tests and examples omitted.

## Review and checkpoint

Act as a firmware consumer. Flag missing chip primitives, dependencies on
internals and any example logic that leaked into public headers.

Record `portable-client` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
