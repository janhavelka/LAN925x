# Which prompt covers which chip function

Use the numbered [plan](README.md) to open a prompt. The [ledger](PROGRESS.md)
and [reports](../reports/index.md) show actual progress. A number identifies
a task or a campaign case and never a support claim.

Bench numbers 65–85 name the [21 case specifications](README.md#hil-cases)
inside [89](89_hil-campaign.md). [86](86_campaign-baseline.md) prepares
65–74, including the startup app work previously in 67. [87](87_campaign-options.md)
prepares 75–85. [88](88_campaign-rehearsal.md) rehearses all branches,
reports and failure paths before a fixture is connected.

## Feature map

52, 53 and 54 denote LAN9252, LAN9253 and LAN9254. Every software prompt
covers the documented subset of each part. The [device comparison](../device-support.md),
[register catalog](../reference/register-catalog.md) and [primary sources](../reference/README.md)
supply the starting inventory.

| Function | Host work | Bench | What stays with the caller |
| --- | --- | --- | --- |
| Register and function inventory | 3, checked in 39 and 64 | | |
| Identity, straps, resources and read-only probe | 1, 2, 8, 11 | 66, 67 | Declares board and revision |
| Four-wire framing, clock and wait limits | 6 | 66 | Certifies the board clock limit |
| Startup, controller state, register reads and writes | 8–13 | 67 | Starts it and supplies time |
| Chip, core, digital and PHY resets, recovery | 14 | 73 | External reset, power and retry |
| Data link, AL Control and Status, station alias | 15 | 69 | State decisions |
| SyncManagers and FMMUs | 16 | 69 | Mapping checks and mailbox protocol |
| Process RAM, FIFO, buffers, mailbox spans and User RAM | 13, 17–21 | 68, 69 | Content and meaning |
| Upper 4 KiB of 53/54 over `0x80` | 17, option | 68 | |
| Host interrupt, clock test output, AL events and masks | 22, 23 | 70 | Interrupt routine and schedule |
| PDI and process data watchdogs | 24 | 70 | Command expiry and safe outputs |
| Distributed clock reads, SYNC and LATCH | 25–27 | 71 | Sampling and synchronization |
| Remaining PDI clock settings and SYNC start time | 44 | 71 | Values |
| EEPROM read | 28 | 72 | Content |
| EEPROM word write and reload | 43 | 76 | Images and provisioning |
| ESC configuration area of the EEPROM, all PDI types | 42 | 84, 83 | Identity, categories and ESI |
| Digital I/O without a host, PDI `0x04` | 42, configuration only | 84 | Network master and board |
| PHY management, link and errors | 29, 30 | 72 | Link policy |
| Extended PHY registers and Energy Efficient Ethernet | 45 | 77 | |
| Loopback, cable tests, forced modes | 46 | 75 | When to disturb a link |
| Signal quality index on 53/54 | 47 | 75 | Address of one undocumented register |
| Free-running counter and general purpose timer | 31 | 72 | Software timers |
| GPIO, LEDs and pin sharing | 32 | 72 | Board wiring |
| Passive snapshot and error counters | 33 | 72, 73 | Health decisions |
| PHY power-down, low-power states, wake sources and PME | 48, 49 | 77 | When to sleep |
| Direct SPI `0x82` on 53/54 | 50–53 | 78 | |
| SETCFG, WAIT_ACK, long frames and higher direct clocks | 54 | 79 | Port that can pause a command |
| Dual, quad and SQI transfers on `0x80` and `0x82` | 55, 56 | 80 | Four routed data lines |
| Parallel bus, compatible modes `0x88–0x8F` | 57, 58, 60 | 81 | `bus-cycles` covers plans and `parallel-legacy` covers host parity and recovery. `parallel-port` exercises the ESP32-S3 dual-ALE GPIO adapter for `0x8A` and `0x8B`. Physical checks remain open. |
| Parallel bus, direct mapped modes `0x90–0x97` on 53/54 | 57, 59, 60 | 81 | `parallel-direct` covers native cycles, window parity and recovery. `parallel-port` exercises the ESP32-S3 adapter for `0x92` and `0x93`, including WAIT_ACK. Other addressing families need a caller port. Physical checks remain open. |
| Beckhoff SPI `0x05` on 53/54 | 61 | 82 | `beckhoff-spi` covers frames, mapped access, termination faults and recovery. The ET1100 source comparison and hardware timing remain open. |
| EEPROM emulation on 53/54 | 62, 63 | 83 | `eeprom-emulation` and `emulation-modes` cover all six selectors, image validation and port handoff with synthetic commands. Storage and content remain caller-owned. |
| Access for a slave stack | 34 | 69 | The stack and its adapter |
| Portable client, cases, console, runner | 35–39, 86–88 | 65–85 | Product commands |
| ESP32-S3 with ESP-IDF or Arduino | 7, 40, 41, 86–88 | 65–85 | Tasks and pins |
| Three-port routing, fiber, test pins | 8, 29, 32 | 85 | Board design |

These functions stay refused, because the host has no way to use them.

| Function | Reason |
| --- | --- |
| Network reset request `0x0040` and registers that only the network can write | The PDI has no write right. The library reads them where allowed. |
| Digital output data `0x0F00` | Writable by the network only. |
| PHY address change in PHY register 18 | The ESC core would lose its own management access. |

## Close gaps by feature

[Prompt 3](3_chip-inventory.md) creates the [chip inventory](../reference/chip-inventory.json) from the data
sheets before looking at the code. Each later prompt fills in the rows it
owns. [Prompt 39](39_standalone-checks.md) fails if an applicable row has no tested
operation, tested refusal, bench procedure, exclusion or named evidence gap.
Rows of optional functions stay open there. [Prompt 64](64_complete-checks.md)
reconciles all-feature CTest results and requires a driver test for each
software disposition. The inventory maps applicable functions to bench
cases by owning prompt or row. Board and peer rows declare their case
numbers explicitly.
Keep the inventory as the only list. Do not start a second table of
operations, commands or cases.

A public operation needs a positive test against independent expected bytes
and a refusal or failure test. For a function the network owns, test the
legal observation and the denied action. For a property that only a meter can
show, name the bench prompt. Track missing proof as open with its next test.
If the inventory reveals an uncovered function, add its row and assign it to
the closest open software prompt. If it is too large, give it the next
free ID and insert it before the rehearsal. Update the checker, dependencies,
index, ledger and this map together. Keep 89 last. Preserve existing file
names and numbers because a running queue refers to them.

Use [decision D12](../decisions.md) for the disputed upper compatibility
window and [direct timing](../spi.md#direct-timing) for `0x82`. The
[external handoff](../verification.md#optional-external-interoperability)
describes the separate work a complete networked application would need.
