# 26 — Observe, acknowledge and configure SYNC0 and SYNC1

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [22](22_host-irq.md), [25](25_clock-observations.md)

## Source audit

[Cyclic unit registers](../reference/events-and-clocks.md#read-the-right-clock)
and [pin routing](../hardware.md#clock-and-capture). 52 pp. 282–286, 53 pp.
353–357, 54 pp. 375–379.

## Implementation and limits

Read SYNC ownership, activation, pending first pulse at `0x0984`, next-pulse
times and pulse mode. Reading `0x0990` gives next SYNC0 and `0x0998` next
SYNC1. Do not assume a latched pair. Expose separate acknowledgements per
channel for acknowledge mode (pulse length zero). The host may acknowledge
while the network owns the cyclic unit. Distinguish an electrical pulse, an AL
event and a local notification. Report conflicts with LATCH and pin mux.

When `0x0980[0]` assigns the unit to the PDI, provide checked writes of cycle
times `0x09A0/A4` and every documented bit of Activation `0x0981`, including
auto-activation, the start time check and the debug pulse. Refuse `0x0990`
writes here. [Prompt 44](44_clock-controls.md) adds the start time as an
option, because its register note conflicts with the other SYNC registers. No
scheduler, sample trigger policy or default time writes.

## Acceptance tests

Test zero pulse length versus a nonzero length in 10 ns units, single shot at
`0x09A0`, SYNC1 relative timing and rollover between reads. Reject an
acknowledgement for a missing channel or outside acknowledge mode. Accept it
when the network owns the unit. Reject every control write without PDI
ownership. Test simultaneous requests, a lost release reply and a masked
event. Passive observation must avoid `0x098E/F` and never release the other
channel.

## Review and checkpoint

Derive the channel routing vectors from the corrected pin table and ensure the
test can detect swapped SYNC pins.

Record `sync-pulses` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
