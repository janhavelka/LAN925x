# Which stage covers which chip function

Use the numbered [plan](README.md) to open a stage. The [ledger](PROGRESS.md)
and [reports](../reports/index.md) show actual progress. A number identifies
a task and never a support claim.

## Feature map

52, 53 and 54 denote LAN9252, LAN9253 and LAN9254. Every software stage
covers the documented subset of each part. The [device comparison](../device-support.md),
[register catalog](../reference/register-catalog.md) and [primary sources](../reference/README.md)
supply the starting inventory.

| Function | Host work | Bench | What stays with the caller |
| --- | --- | --- | --- |
| Register and function inventory | 3, checked in 39 | | |
| Identity, straps, resources and read-only probe | 1, 2, 8, 11 | 56, 57 | Declares board and revision |
| Four-wire framing, clock and wait limits | 6 | 56 | Certifies the board clock limit |
| Startup, controller state, register reads and writes | 8–13 | 57 | Starts it and supplies time |
| Chip, core, digital and PHY resets, recovery | 14 | 63 | External reset, power and retry |
| Data link, AL Control and Status, station alias | 15 | 59 | State decisions |
| SyncManagers and FMMUs | 16 | 59 | Mapping checks and mailbox protocol |
| Process RAM, FIFO, buffers, mailbox spans and User RAM | 13, 17–21 | 58, 59 | Content and meaning |
| Host interrupt, AL events and masks | 22, 23 | 60 | Interrupt routine and schedule |
| PDI and process data watchdogs | 24 | 60 | Command expiry and safe outputs |
| Distributed clock reads, SYNC and LATCH | 25–27 | 61 | Sampling and synchronization |
| Remaining PDI-owned clock settings | 43 | 61 | Values |
| EEPROM read | 28 | 62 | Content |
| EEPROM word write and reload | 42 | 66 | Images and provisioning |
| PHY management, link and errors | 29, 30 | 62 | Link policy |
| Extended PHY registers | 44 | 67 | |
| Loopback, cable tests, forced modes | 45 | 65 | When to disturb a link |
| Free-running counter and general purpose timer | 31 | 62 | Software timers |
| GPIO, LEDs and pin sharing | 32 | 62 | Board wiring |
| Passive snapshot and error counters | 33 | 62, 63 | Health decisions |
| PHY power-down, low-power states, wake sources and PME | 46, 47 | 67 | When to sleep |
| Direct SPI `0x82` on 53/54 | 48–51 | 68 | |
| Dual, quad and SQI transfers | 53, 54 | 69 | Four routed data lines |
| EEPROM emulation on 53/54 | 52 | 70 | Storage and content |
| Access for a slave stack | 34 | 59 | The stack and its adapter |
| Portable client, cases, console, runner | 35–39 | 55 onward | Product commands |
| ESP32-S3 with ESP-IDF or Arduino | 7, 40, 41 | 55 onward | Tasks and pins |
| Three-port routing, fiber, test pins | 8, 29, 32 | 71 | Board design |
| Beckhoff SPI, parallel bus, digital I/O PDI | 3 and 8, refusal only | | Excluded by [L925-D19](../decisions.md) |
| 53/54 signal quality index | 44, refusal only | | Waits for a register description from Microchip |

## Close gaps by feature

[Stage 3](3_chip-inventory.md) creates `docs/reference/chip-inventory.json` from the data
sheets before looking at the code. Each later stage fills in the rows it
owns. [Stage 39](39_standalone-checks.md) fails if an applicable row has no tested
operation, tested refusal, bench procedure, exclusion or named evidence gap.
Keep the inventory as the only list. Do not start a second table of
operations, commands or cases.

A public operation needs a positive test against independent expected bytes
and a refusal or failure test. For a function the network owns, test the
legal observation and the denied action. For a property that only a meter can
show, name the bench stage. Track missing proof as open with its next test.
If the inventory reveals an uncovered function, add a focused stage at the
end of its group before work on it starts, and update the sequence, index,
ledger and this map together. Completed stages keep their numbers.

Use [decision D12](../decisions.md) for the disputed upper compatibility
window and [direct timing](../spi.md#direct-timing) for `0x82`. The
[external handoff](../verification.md#optional-external-interoperability)
describes the separate work a complete networked application would need.
