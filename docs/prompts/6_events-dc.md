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

## Verification and exit criteria

Inject coalesced interrupts, events during acknowledgement, counter rollover and late service. Prove bounded draining and that stale observations cannot refresh previous measurements.

## Documentation and delegation

Document timestamp origin, invalidation and recovery. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `event-service`.
