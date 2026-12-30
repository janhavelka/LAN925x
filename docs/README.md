# LAN925x engineering guide

The portable C++17 driver [identifies the SPI host](host-probe.md),
validates startup and transfers process data under caller-owned deadlines.
The application supplies the port, buffers and clock, schedules service
and decides when data is stale. Use the [standalone examples](../examples/README.md)
to check sizing and integration without hardware.

The first target is **LAN9252 with Microchip SPI `0x80`, an external
EEPROM and 40 MHz FASTREAD**. The 112-byte input example fits in its lower 4 KiB. Evaluate
LAN9253 for a compact new board and LAN9254 for additional I/O. There is
no default board or qualified cycle rate.

## Find an answer

| Question | Read first | Check against |
| --- | --- | --- |
| What can I run today? | [Public API and ownership](architecture.md) | [Buildable examples](../examples/README.md) and [test evidence](verification.md) |
| Which controller fits? | [Chip comparison](device-support.md) | [Worked buffer layout, PDO direction and master checks](reference/process-data.md) |
| What goes on the board? | [Power, straps, reset, EEPROM and pin mux](hardware.md) | [Evaluation board schematics and connectors](reference/boards.md) |
| Which declarations and registers work? | [Host profiles and callbacks](host-probe.md) | [Register catalog and effects](reference/register-catalog.md) |
| Which bytes should I see on SPI? | [Probe vectors, instructions and timing](spi.md) | [Register fields, CSR examples and FIFO transfers](reference/registers.md) |
| How much wire time does a measurement need? | [Example with command and measurement traffic](spi.md#what-a-complete-exchange-costs) | [Qualification plan](verification.md) |
| How can a read lose an event? | [IRQ, watchdogs, SYNC and LATCH](reference/events-and-clocks.md) | [Event service tests](../tests/test_al_events.cpp) |
| How do I bind an ESP32-S3? | [SDK timeouts, DMA and CS](reference/esp-idf.md) | [One-shot probe and fixture exerciser](../examples/esp_idf_bringup/README.md) |
| Can I use the console under Arduino? | [ESP32-S3 build and board declaration](../examples/02_arduino_bringup_cli/README.md) | [Shared command format](../examples/01_bringup_cli/README.md#requests) |
| Which software should I compare? | [Stack, driver and master options](ecosystem.md) | [Source walkthrough](reference/implementations.md) and [popular projects and bug fixes](reference/issue-review.md) |
| How does this fit the other chip libraries? | [Library comparison](library-comparison.md) | [Design decisions](decisions.md) |
| How do I test the chip without a product? | [Feature map](prompts/COVERAGE.md) | [Ownership rules](architecture.md#what-belongs-in-this-repository) |
| How do I prepare the remaining measurements? | [Campaign plan](prompts/README.md) | [Offline procedure](campaign-baseline.md) and [progress ledger](prompts/PROGRESS.md) |

The [reference index](reference/README.md) has the original publisher
links, editions, optional local PDF collection and printable worksheets.
Read the cited figures and footnotes for the intended revision.

## Findings to resolve

The 2026-12-29 review checked all eight items from 2026-12-21 against
the [cited editions](reference/README.md), implementation and host tests.
Two source conflicts and one ambiguous watchdog note remain. The other
five items are integration checks. None establishes a driver defect or
a failure on hardware. Item numbers preserve the original order.

### Documentation issues

| Item | What the sources establish | What remains open |
| --- | --- | --- |
| 1 · Pin assignments | [LAN9254 pin references disagree](hardware.md#documentation-conflicts-and-errata). The package drawing supports VDD33BIAS 74, IRQ 57, MII_LINK 62 in three-port SPI, MII_LINKPOL 36, MII_RXCLK 49 and TXPB/TXNB 78/79. The LAN9253 checklist reverses SYNC0/1 in its digital I/O text. The pin tables give 34/18. | Check the footprint and selected mux against the drawings and confirm disputed nets with Microchip before release. Apply the separate LAN9254 Schmitt input correction to OSCI. |
| 3 · Compatibility FIFO | On LAN9253/54 the [FIFO procedures and address registers](reference/registers.md#process-ram-limits) give upper limits of `0x1FFF` and `0x2FFF` respectively. The 8 KiB capacity and direct map cannot settle access through `0x80`. | Keep the [default lower 4 KiB](architecture.md#process-ram-windows). The upper window requires explicit selection, revision-specific clarification and [guarded alias tests](prompts/94_case-68-ram-capture.md) before qualification. |
| 8 · Watchdog disable | All three parts document zero at `0x0410` as disabling the PDI watchdog. The [process watchdog note](reference/events-and-clocks.md#two-hardware-watchdogs-and-a-separate-application-deadline) at `0x0420` also names the PDI count. | Determine which zero count disables the process watchdog on the fitted revision. Vary one count at a time and retain application command expiry. |

### Integration checks

| Item | When the warning applies | What to verify |
| --- | --- | --- |
| 2 · Board reuse | The [EVB-LAN9252-SPI schematic](reference/boards.md#lan9252-spi-board) grounds pins 8–10. A LAN9253 substitution changes their functions. WAIT_ACK defaults to disabled. | Confirm actual continuity, clock straps, voltage and PDI. With these grounds use crystal mode with CLK_25 off on pin 8. Keep ERRLED off pin 9, WAIT_ACK off pin 10 and PME off both. |
| 4 · Direct SPI | Continuous single-lane reads of LAN9253/54 `0x82` core or RAM at 20 MHz with reset dummy counts fall short of the [preliminary timing limits](spi.md#direct-timing). READ allows 50 ns of the required 370 ns. FASTREAD allows 450 ns of 610 ns. | Start with 10–12 MHz FASTREAD. At 12 MHz the nine clocks give 750 ns without WAIT_ACK. At 20 MHz two initial FASTREAD dummy bytes after SETCFG give 850 ns. Verify receiver margin and waits on the actual route. Host ID reads use a different path. |
| 5 · Shared reset | The [EtherCAT system reset](reference/registers.md#reset-scopes) drives RST# low for at least 80 ms. The host triggers it with three consecutive byte writes to core `0x0041` (`52 45 53` in hex). The `RESET_CTL` resets do not drive this pulse. | Measure at least 80 ms from the final reset key to the [first recovery CS](campaign-baseline.md). Trace RST# to the MCU and other devices. Plan for a joint restart if they share the reset net. |
| 6 · ESP-IDF deadline | In [v6.1.1](reference/esp-idf.md#a-timeout-leaves-work-to-finish), a timeout in `spi_device_get_trans_result` or `spi_device_polling_end` can leave accepted work outstanding. The [example port](reference/esp-idf.md#polling-port-waits) uses `portMAX_DELAY` and can stall inside the SDK. | Keep buffers live until the SDK releases them. Verify independent supervision, bus isolation and recovery if a call stalls. |
| 7 · Data freshness | Reading the first byte can [clear a SyncManager write notification](reference/events-and-clocks.md#who-acknowledges-each-al-event) before the full image arrives. A [matching working counter](reference/process-data.md#what-a-master-test-can-prove) can accompany a repeated image. | Check direction, complete bytes, sequence and age. Test a stalled producer and a failed final chunk. [Release before the first FIFO pop](reference/process-data.md#open-and-close-a-buffer-exactly-once) remains unmeasured. |

## How to read the evidence

- **Implemented** means the [local source](../include/LAN925x/LAN925x.h)
  and its [registered tests](verification.md) provide the behavior.
  The bounded [handoff simulation](../tests/test_handoff.cpp) uses memory.
- **Derived** means a document or source example supports a calculation,
  proposed test or expected byte sequence. No external example qualifies
  a profile for this library.
- **Measured** requires a recorded fixture, limits, revision, firmware and
  observations. An independent master test and formal conformance each
  need their own evidence. See [verification](verification.md).

The [profile matrix](host-probe.md) requires an expected revision for each
probe. The software checkpoints cover the declared host path. A data sheet
edition cannot identify the silicon fitted to a future board. Follow the
[reports](reports/index.md) for the scope of each completed check.
