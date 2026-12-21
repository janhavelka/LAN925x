# 76 — Verify port routing, link modes and medium options

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [58](58_fixture-admission.md)

## Source audit

[Straps and port assignments](../hardware.md#port-and-strap-review), [medium constraints](../hardware.md#rails-and-ethernet) and approved schematics.

## Fixture and procedure

Choose one physical topology per run. Test two-port copper or the applicable
three-port SPI configuration with external MII equipment. Check both route
orders on distinct valid setups. For eligible boards cover LAN9252 fiber with an
external transceiver and documented 53/54 transformerless arrangements
separately. Never convert a live product or bypass required isolation.

## Acceptance tests

Correlate sampled straps, link direction, force settings, reference clocks,
signal detect, partner status and forwarding. Remove one link at a time. Observe
upstream and downstream continuity during reset and power loss. Record cable,
termination and isolation limits. Keep unavailable topologies open.

## Review and checkpoint

Confirm actual signal direction and connector labels from the traces. Separate
PHY observations from the external peer's forwarding checks.

Record `port-routing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
