# 44 — Exercise the public chip API from a standalone client

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_reset-recovery.md), [14](14_fmmu.md), [19](19_mailbox-buffer.md), [20](20_handoff-faults.md), [22](22_al-events.md), [23](23_watchdogs.md), [25](25_sync-pulses.md), [26](26_edge-capture.md), [34](34_host-timers.md), [38](38_diagnostics.md)

## Source audit

[Ownership split](../architecture.md), [host consumer](../../examples/README.md) and [shared source list](../../cmake/LAN925xSources.cmake).

## Implementation and limits

Add an opt-in portable example and host contract test built against public
headers only. Demonstrate a serialized caller for two independent devices,
declared board values, cold startup, checked register access, raw manager
buffers, an authorized AL event mask update, event recheck, timestamp capture,
passive diagnostics and invalidation. Supply opaque bytes and mock wakeups. No
network stack, application state machine, object dictionary, measurement
processing or task framework.

## Acceptance tests

Run startup and a raw read/write exchange with one device failing while the
other completes. Revoke a window between transactions. Keep deadlines, scratch
ownership, caller status mapping and reset generations distinct. Compile a
minimal headless client with tests and examples omitted. Exercise no-ADC and
no-other-fieldbus use.

## Review and checkpoint

Act as a firmware consumer. Flag missing chip primitives, dependencies on
internals and any example logic that leaked into public headers.

Record `portable-client` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
