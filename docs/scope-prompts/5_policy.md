# 5 — Remove product decisions from reusable data paths

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_inventory.md)

## Source audit

[Handoff example](../../tests/test_handoff.cpp), [verification levels](../verification.md) and [engineering decisions](../decisions.md).

## Implementation and limits

Look for product identifiers, sampling and filtering pipelines, freshness and
command authorization rules, persistent application configuration, network
services or multi-device orchestration in shipped code. Where confirmed, retain
only the needed opaque buffers, counters, timestamps, capabilities and errors.
Provide a generic migration note for the owner. Preserve offline calculators and
the simulation that demonstrates incomplete or stale handoff. No new
persistence, commands or replacement application.

## Acceptance tests

Exercise existing opaque or synthetic payload clients and the budget and handoff
tests. Confirm no measurement schema, actuator, board service, ADC or other bus
becomes required. Demonstrate both a failed and a successful handoff where
available. Separate a chip access permit from a product command permission.

## Review and checkpoint

Review identifiers and default configurations in package inputs. Verify
redaction and confirm that moved behavior has a documented owner and migration
path.

Record `policy-boundary` in the [report](../reports/scope/index.md) and [ledger](PROGRESS.md).
