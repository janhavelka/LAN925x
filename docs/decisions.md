# Engineering decisions

These are design choices for the initial development baseline. The
[qualification record](verification.md) separates plans from measurements.

| ID | Choice | Reason and review condition |
| --- | --- | --- |
| L925-D01 | One LAN925x repository with explicit LAN9252, LAN9253 and LAN9254 profiles. | Common controller model with real differences in access and pin use. An unknown part stays unsupported. |
| L925-D02 | Prefer LAN9253 for new two-port sensor prototypes and LAN9252 for reference tests. | Direct SPI on 53 and a strong example ecosystem on 52. Reconsider 54 for parallel I/O. |
| L925-D03 | Start with Microchip four-wire SPI and external EEPROM. | Simplifies startup and observation. Qualify 0x80 on each part. Enable 0x82 separately on 53/54. |
| L925-D04 | Use a portable C++17 core, explicit transactions and application-owned scheduling. | Host tests and ESP-IDF share behavior. Board pins, clocks and DMA allocation stay outside the core. |
| L925-D05 | Integrate the selected stack in the consuming firmware. | Avoid an extra dependency until multiple applications need the same integration. Protocol services remain necessary for a smart node. |
| L925-D06 | Treat SYNC as a timing reference and measure sample age. | Conversion and filter delay remain part of the end-to-end budget. |
| L925-D07 | Keep sources pinned, examples separate and hardware claims traceable. | Reference software and manufacturer literature have separate publication terms. |

## Open work

Choose the first board profile and silicon revision, verify EEPROM provisioning
and pin multiplexing, select a stack for an integration fixture, and set
measurable deadlines for each workload. Optional SQI, 0x05, emulation, parallel
interfaces, fiber validation and third-port boards need independent evidence
before being advertised. LAN9255 and competing chips are comparative references.
