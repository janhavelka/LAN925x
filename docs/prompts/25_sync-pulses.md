# 25 — Inspect and acknowledge SYNC0 and SYNC1

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [21](21_host-irq.md), [24](24_clock-observations.md)

## Source audit

[Cyclic unit registers](../reference/events-and-clocks.md#read-the-right-clock) and [pin routing](../hardware.md#clock-and-capture).

## Implementation and limits

Read SYNC ownership, activation, next-pulse times and pulse mode. Check
[device tables](../reference/README.md) pp. 285–286 / 356–357 / 378–379.
Reading `0x0990` observes next SYNC0. The start-time meaning applies to
permitted writes. Read next SYNC1 at `0x0998`. Do not assume a latched pair.
Expose separate explicit per-channel acknowledgements for the documented mode.
Distinguish an electrical pulse, an AL event and a local notification. Report
conflicts with LATCH and pin mux. No scheduler, sample trigger policy or default
time writes.

## Acceptance tests

Test zero pulse length versus a nonzero length in 10 ns units. Check the
single-shot case at `0x09A0`, SYNC1 timing relative to SYNC0 at `0x09A4` and
rollover between reads. Reject an unowned or unavailable acknowledgement. Test
simultaneous requests, a lost release reply and a masked event. Passive
observation must avoid `0x098E/F` and never release the other channel.

## Review and checkpoint

Derive the channel routing vectors from the corrected pin table and ensure the
test can detect swapped SYNC pins.

Record `sync-observation` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
