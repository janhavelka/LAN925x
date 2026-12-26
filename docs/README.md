# LAN925x engineering guide

**Start here for a measurement node.** The C++17 library budgets RAM and
FIFO bursts, describes register access and [probes the SPI host](host-probe.md).
The first target is **LAN9252 with Microchip SPI `0x80`, an external
EEPROM and 40 MHz FASTREAD**. The 112-byte input example fits in its lower 4 KiB. Evaluate
LAN9253 for a compact new board and LAN9254 for additional I/O. There is
no default board, live process data service or qualified cycle rate.

## Find an answer

| Question | Read first | Check against |
| --- | --- | --- |
| What can I run today? | [Public API and ownership](architecture.md) | [Buildable examples](../examples/README.md) and [test evidence](verification.md) |
| Which controller fits? | [Chip comparison](device-support.md) | [Worked buffer layout, PDO direction and master checks](reference/process-data.md) |
| What goes on the board? | [Power, straps, reset, EEPROM and pin mux](hardware.md) | [Evaluation board schematics and connectors](reference/boards.md) |
| Which declarations and registers work? | [Host profiles and callbacks](host-probe.md) | [Register catalog and effects](reference/register-catalog.md) |
| Which bytes should I see on SPI? | [Probe vectors, instructions and timing](spi.md) | [Register fields, CSR examples and FIFO transfers](reference/registers.md) |
| How much wire time does a measurement need? | [Example with command and measurement traffic](spi.md#what-a-complete-exchange-costs) | [Qualification plan](verification.md) |
| How can a read lose an event? | [IRQ, watchdogs, SYNC and LATCH](reference/events-and-clocks.md) | [Event service tests](prompts/23_al-events.md) |
| How do I bind an ESP32-S3? | [SDK timeouts, DMA and CS](reference/esp-idf.md) | [One-shot probe and fixture exerciser](../examples/esp_idf_bringup/README.md) |
| Can I use the console under Arduino? | [ESP32-S3 build and board declaration](../examples/02_arduino_bringup_cli/README.md) | [Shared command format](../examples/01_bringup_cli/README.md#requests) |
| Which software should I compare? | [Stack, driver and master options](ecosystem.md) | [Source walkthrough](reference/implementations.md) and [popular projects and bug fixes](reference/issue-review.md) |
| How does this fit the other chip libraries? | [Foundation audit](library-comparison.md) | [Design decisions](decisions.md) |
| How do I test the chip without a product? | [Feature map](prompts/COVERAGE.md) | [Ownership rules](architecture.md#what-belongs-in-this-repository) |
| What should I implement next? | [Ordered prompts](prompts/README.md) | [Startup procedure](../START_HERE.md) and [progress ledger](prompts/PROGRESS.md) |

The [reference index](reference/README.md) has the original publisher
links, editions, optional local PDF collection and printable worksheets.
Read the cited figures and footnotes for the intended revision.

## Findings to resolve

The 2026-12-21 review compared manufacturer documents, ETG and Beckhoff
guides, SDK code and independent examples. These are engineering findings.
Only a correction published by the manufacturer is vendor errata.

| Priority | Finding | Action before relying on it |
| --- | --- | --- |
| Before schematic release | [LAN9254 pin references conflict](hardware.md#documentation-conflicts-and-errata) for VDD33BIAS, IRQ, MII_LINK and the PHY B pair. The LAN9253 checklist also reverses the SYNC order. | Cross-check package drawing, schematic and footprint. Confirm disputed nets with Microchip. Check the Schmitt input correction for 54 separately. |
| Before reusing a board | [LAN9252 SPI evaluation board](reference/boards.md#lan9252-spi-board) grounds pins 9 and 10. LAN9253 can drive pin 10 and must not enable ERRLED on pin 9. | Confirm actual continuity, clock sources, straps, host voltage and PDI before fitting a different part. |
| Before enabling upper FIFO addresses | [LAN9253/54 procedure notes and address registers disagree](reference/registers.md#process-ram-limits) at `0x2000`. | Keep 8 KiB for resource planning. Restrict initial `0x80` tests to the lower 4 KiB and keep the upper range a separate option. Obtain revision-specific clarification and exercise guarded patterns to detect aliasing. |
| Before direct SPI | [Direct timing is preliminary](spi.md#direct-timing). Even 20 MHz can miss first-byte readiness with no dummy clocks. | Start with FASTREAD at 10 to 12 MHz, which needs no WAIT_ACK. Capture timing at the receiving pin before raising the clock. Host ID reads exercise a different path. |
| Before resetting the chip from the host | [The PDI reset command](reference/registers.md#reset-scopes) drives RST# low for at least 80 ms. | Check whether RST# also resets the MCU. Plan for both restarting together. |
| Before accepting a deadline | [ESP-IDF v6.1.1](reference/esp-idf.md) can retain an in-flight transaction after a timeout. | Prove buffer lifetime, bus isolation and bounded recovery under contention and delayed completion. |
| Before publishing data | [SM handoff](reference/process-data.md) and [event acknowledgement](reference/events-and-clocks.md) occur at different points. A matching working counter can accompany stale data. | Compare complete images, direction, sequence and sample age. Inject a failed last chunk and a stalled producer. |
| Before relying on watchdog disable | [The process data timer note names the PDI timer](reference/events-and-clocks.md). | Confirm the zero-count behavior on the intended revision. Exercise both watchdogs independently and keep local command expiry. |

## How to read the evidence

- **Implemented** means the [local source](../include/LAN925x/LAN925x.h)
  and its [tests](../tests/test_foundation.cpp) provide the behavior.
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
[progress ledger](prompts/PROGRESS.md) for the next implementation work.
