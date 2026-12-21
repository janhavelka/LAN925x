# 27 — Gate PDI-owned clock and cyclic unit controls

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [10](10_csr-write.md), [25](25_sync-pulses.md), [26](26_edge-capture.md)

## Source audit

[DC access rights](../reference/register-catalog.md#side-effects-to-account-for) and the [time register pages](../reference/events-and-clocks.md).

## Implementation and limits

Read offset, propagation delay, deviation and filter fields where permitted.
Keep explicit PDI control actions separate from observation. Cover documented
start, cycle and activation fields only for the assigned owner and supported
revision. For 53/54 check special conditions before any control-loop input. Deny
reserved and network-owned actions. Do not implement a time servo,
synchronization policy or scheduled jobs.

## Acceptance tests

Exercise ownership changes, output disabled during setup, one failed step before
activation and a late final commit. A rejected request must issue no control
write. Verify 52 restrictions and start-time exceptions. A time read must never
write the low word. Invalidate dependent observations after uncertain writes.

## Review and checkpoint

Independently compare PDI and network access columns. Mark unproven controls
unavailable and record the precise missing condition.

Record `owned-clock-controls` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
