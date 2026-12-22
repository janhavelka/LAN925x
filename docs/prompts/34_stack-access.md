# 34 — Prove that a slave stack can sit on the public API

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [15](15_al-dl.md), [21](21_buffer-handoff.md), [23](23_al-events.md), [24](24_watchdogs.md), [26](26_sync-pulses.md), [27](27_edge-capture.md), [32](32_pin-functions.md)

## Source audit

[Consumer contract](../architecture.md#consumer-contract) and
[stack boundaries](../reference/implementations.md#stack-boundaries). SOES and
SSC hardware layers call `read(address, length)` and `write(address, length)`.

## Implementation and limits

Add `readSpan` and `writeSpan` on the controller for a core or process RAM
address and length. Resolve every byte to a classified field or an open window
first. Reject the whole span if any byte is reserved, unowned or undocumented
for that part. If a span touches a consuming byte, a mask parameter must allow
that effect. A thin adapter may keep the mask constant. Split a legal span
into the required widths in ascending order and report exact progress. Route
process RAM through the window session. A declared mapping token is enough, so
a span at the first byte opens the session without another call. This is no
raw register interface: it adds an address form to operations that already
exist.

Write a test-only list of the accesses a stack makes, derived from the pinned
SOES source and public SSC documentation. Describe each access by address,
length, direction and expected effect. Copy no stack code. Include the 8-byte
manager block, AL Control, AL Status and code, event mask, SM PDI control,
watchdog status, 32-bit time, SYNC settings, whole cyclic images and the
mailbox pattern. Document how an adapter with `void` calls keeps the last
error.

## Acceptance tests

Replay the list on all three parts against the chip model and compare bytes,
consumed events and buffer state. Reject the same list with one consuming
effect not named, a span crossing from a readable into a reserved field, a
revoked token and `0x0E00–0x0FFF` writes outside User RAM and GPO. Measure
chip selects and bytes for one cyclic exchange and one mailbox exchange. List
every access that needed more than a thin adapter.

## Review and checkpoint

Act as the author of a firmware adapter. Report anything that still requires
private headers, a copied register table or bus access outside the library.

Record `stack-access` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
