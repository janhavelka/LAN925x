# 6 — Handle interrupts and Distributed Clocks

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Expose bounded event service and clock observations through the portable API.

## Source audit

Check event masks, acknowledgement side effects, time-read coherence, SYNC and LATCH multiplexing in the data sheets and [hardware guide](../hardware.md).
Use the [event and clock tables](../reference/events-and-clocks.md) to assign
each acknowledgement to one owner. Check both timer settings and the
conflicting watchdog disable note before assuming zero-count behavior.

## Complete implementation work

Keep the ISR limited to notification. Route SPI through its owner. Distinguish application events, synchronization pulses and captured edges. Surface stale data, clock loss and reset. Leave synchronization policy to the application.
Report coherent timestamp acquisition, timestamp origin and clock
generation separately from synchronization validity. The application or
stack supplies loss and reacquisition. Unknown validity is a distinct state.

## Verification and exit criteria

Inject coalesced interrupts, events during acknowledgement, counter rollover and late service. Prove bounded draining and that stale observations cannot refresh previous measurements.
Lose synchronization while the DC counter stays readable, then reacquire.
Old observations and scheduled actions must not become valid again.
Keep pending causes when the work cap is reached and let the owner
schedule a periodic recheck after a missed edge. Run the [failure test](../reference/events-and-clocks.md#who-acknowledges-each-al-event)
with simultaneous AL Control and SM2 events, a failed SM2 read and a
watchdog event while IRQ stays high. Run the [rollover test](../reference/events-and-clocks.md#read-the-right-clock)
with the low word read before the high word under one owner. Reject a
pair after a short read, timeout or reset and report a possibly consumed
latch event. Keep clock-control writes out of the observation API.

## Documentation and delegation

Document timestamp origin, invalidation and recovery. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `event-service`.
