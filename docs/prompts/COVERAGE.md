# What the chip library should let a caller test

Use the numbered [plan](README.md) to open a stage. The [ledger](PROGRESS.md)
and [reports](../reports/index.md) show actual progress. This map is a
verification target. A number identifies a task, never a support claim.

## Feature map

52, 53 and 54 denote LAN9252, LAN9253 and LAN9254. Start with 52, external
EEPROM and four-wire Microchip SPI in compatibility mode. Repeat separately
on 53 and 54. Unless restricted below, check each part's documented subset,
package, revision, owner and PDI. The [device comparison](../device-support.md),
[register catalog](../reference/register-catalog.md) and [primary sources](../reference/README.md)
supply the starting inventory.

| Function or test surface | Host work and negative tests | Physical evidence | Ownership limit |
| --- | --- | --- | --- |
| Identity, resources, RAM budgets and read-only probe | 1–3, 44 | 58–60 | Caller declares the board and revision |
| Four-wire framing, rates, read/write widths and timing | 4–5, 7, 10 | 59–61 | No fallback scan or unmeasured speed claim |
| Startup, access lifetime, CSR reads and writes, reset | 5–11 | 60, 65 | Device permission and errors only |
| User RAM at `0x0F80–0x0FFF` | 9–10, 41 | 61, 70 | Separate owner grant and readback |
| AL, DL, event acknowledgements, protections and port counters | 9–12, 21–23, 38 | 60, 62–63, 76 | Stack decides transitions |
| SyncManagers, FMMUs and mapping observations | 13–15 | 62 | Peer configures mappings |
| Process RAM, FIFO, odd edges, mailbox and buffer handoff | 15–20 | 61–62, 65 | Opaque bytes, no protocol replies |
| Host interrupts, AL masks and the two watchdogs | 21–23 | 63 | Caller schedules service and owns command expiry |
| Time, SYNC0/1, LATCH0/1 and permitted DC controls | 24–27 | 64 | No clock servo or sample processing |
| EEPROM status, word access, maintenance and reload | 5, 8, 28–29 | 60, 68 | No image authoring or automatic provisioning |
| MII arbitration, PHY status, extended registers and diagnostics | 30–33 | 67, 76 | Link policy stays external |
| Free-running counter, timer, GPIO, LEDs and mux | 34–35 | 66 | No board pin assignments or job queue |
| Power states, wake filters, PME | 36–37 | 69 | Caller chooses transitions |
| Passive diagnostics, counters, failed and late actions | 3, 9, 38 | 60, 63, 65 | No background monitor |
| Direct SPI 0x82 on 53/54, status, waits and upper RAM | 39–43 | 70 | Separate proof per instruction and range |
| Portable caller, self-tests, CLI and automation | 44–48, 52 | 58 onward | Opt-in examples and tests |
| ESP-IDF and Arduino-hosted S3 | 49–51 | 58 onward with matching port | No SDK in portable core |
| Supported dual, quad and SQI variants | 53 | 71 | Fixture only |
| Beckhoff SPI 0x05 on 53/54 | 54 | 72 | Fixture only |
| HBI by package, including demultiplexed on 54 | 55 | 73 | Fixture only |
| EEPROM emulation on 53/54 | 56 | 74 | Scripted equipment only |
| Standalone digital I/O PDI 0x04 | 57 | 75 | No MCU driver dependency |
| Strap routing, third port, MII, copper and alternate media | 1, 31, 35 | 58, 76 | Board and peer equipment |
| Reset pins, clock outputs, test access and isolation | 1, 35 | 58, 77 | Physical checks only |
| Compatibility profile acceptance | 52 | 78 | Optional cases keep separate results |

## Close gaps by feature

For each row, compare the cited edition's feature list, applicable chapters,
register tables, errata and board options against the implementation. Stage
9 starts a per-part register inventory, including gaps outside the current
selectors. Each subsequent owner extends it. Record the source page, part,
revision, PDI, access and effect, operation or fixture case, test ID,
expected bytes or signal, actual result and outstanding limits. Include
reserved, destructive, network-only and undocumented cases explicitly.
Group repeated banks only when widths, rights and effects agree.

A public operation needs a positive oracle and a failure or refusal case.
For a peer-owned function exercise the legal observation and denied action.
For a hardware-only property give a measurement procedure and prerequisites.
Track missing proof as open with its next test. Keep unsafe actions disabled.
Add a focused stage if the inventory reveals an uncovered device feature.
Preserve existing IDs and update the sequence, index, ledger and map together.

Use [decision D12](../decisions.md) for the disputed upper compatibility
window and [direct timing](../spi.md#direct-timing) for 0x82.
Qualification never propagates between profiles. The [scope audit](../scope-prompts/README.md)
can remove a policy dependency while preserving these tests. The
[external handoff](../verification.md#optional-external-interoperability)
describes the separate work a complete networked application would need.
