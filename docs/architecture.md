# Who handles an EtherCAT cycle?

A sensor can use this library plus an existing stack integrated directly into
its firmware. A second general-purpose library is optional. The four
responsibilities below can coexist in one firmware build.

| Owner | Responsibility | Example |
| --- | --- | --- |
| ESC silicon | Forwards frames in hardware, maps data and protects memory, runs its distributed clock. | Inserts the most recently published input image as the frame passes. |
| LAN925x | Models resources now. Planned SPI transport handles part-specific register and process RAM operations, event status and diagnostics. | Writes a complete 112-byte input image using FIFO or direct transfers. |
| Selected slave stack in firmware | Handles EtherCAT application state requests, validates enabled mappings and services configured mailboxes. | Responds to a configuration upload over CANopen over EtherCAT (CoE). |
| Application | Owns acquisition, permissions, object dictionary values, units, freshness and output policy. Supplies the board's bus and clock. | Validates a gain change, timestamps samples and marks gaps. |

## What changes with the product?

- For simple hardwired I/O, an appropriately configured ESC can operate in
  digital I/O mode without a host stack. That path does not use this SPI library.
- For an instrument, the application can integrate Beckhoff SSC or SOES through
  a local adapter. The stack uses its own object dictionary and calls the
  driver's register and process RAM operations. Choose the stack and licensing
  separately in the firmware build. No stack is bundled or linked here.
- If two products later share identical stack integration, extract just that
  proven common code. A second chip family can use its own transport against
  the same stack API. See [specific reference implementations](ecosystem.md).

## Current API

Include `<LAN925x/LAN925x.h>` and link `LAN925x::LAN925x` from CMake.
The library has no initialization step or side effects.

- `capabilities(Device)` returns a static record, or null for an unknown part.
  `Device` is a software selection. Its integer value is unrelated to ID_REV.
- `processImageBytes(channels, samplesPerChannel, bytesPerSample, overheadBytes, result)`
  checks arithmetic. A zero payload factor leaves only overhead. Failure clears
  the result.
- `ramBudget(Device, RamRequest)` counts the two single-buffered mailboxes
  and two triple-buffered cyclic blocks. Each nonempty block costs one SM.
  Include per-image padding inside each length and one-time gaps in
  `paddingBytes`. Check the status before consuming counts. A zero remaining
  count can mean exact fit or overflow of device capacity.

`UnknownDevice` and `Overflow` return no counts. `OverCapacity` reports the
required bytes and SM count. `Fits` applies only to this four-block model.
The helper cannot validate fragment placement, FMMU assignment, bus throughput
or a complete device description. See the [host example](../examples/host/budget.cpp).

## Driver contract for later stages

One application-owned service serializes SPI per bus. Give it borrowed
buffers, monotonic time and an absolute deadline. An interrupt handler records
a wakeup. The service reads pending events in task context and rechecks after
clearing them. Bound every poll, FIFO chunk, retry and recovery action. One
physical SPI command holds CS throughout. Preserve logical operation ownership
across commands so another caller cannot replace an outstanding CSR request.

Report the failed operation, phase, address, actual bytes known, hardware status
and whether a write may already have taken effect. Never retry a side-effecting
operation blindly. A partial read cannot update the active image. Reset invalidates
the current generation, timestamp relationship and pending transactions.

At application level tag images with a sequence, sample time, validity and
configuration generation. A fresh frame can carry repeated data. On link loss,
watchdog expiry or exit from Operational, expire commands and apply the product's
declared output policy. Local measurement may continue. Require a verified state,
fresh commands and valid timing before resuming controlled outputs.
