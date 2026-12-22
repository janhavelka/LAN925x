# Engineering decisions

These are design choices for the initial development baseline. The
[qualification record](verification.md) separates plans from measurements.

| ID | Choice | Reason and review condition |
| --- | --- | --- |
| L925-D01 | One LAN925x repository with explicit LAN9252, LAN9253 and LAN9254 profiles. | Common controller model with real differences in access and pin use. An unknown part stays unsupported. |
| L925-D02 | Verify LAN9252 in 0x80 first for the external-MCU sensor path. Evaluate LAN9253 for a new compact board. | The compatibility path can stand alone. Direct SPI on 53 needs independent timing evidence. Reconsider 54 for parallel I/O. No default part or board is selected. |
| L925-D03 | Start with Microchip four-wire SPI and external EEPROM. | Simplifies startup and observation. Qualify 0x80 on each part. Enable 0x82 separately on 53/54. |
| L925-D04 | Use a portable C++17 core, explicit transactions and application-owned scheduling. | Host tests and ESP-IDF share behavior. Board pins, clocks and DMA allocation stay outside the core. |
| L925-D05 | Integrate the selected stack in the consuming firmware. | Avoid an extra dependency until multiple applications need the same integration. Protocol services remain necessary for a smart node. |
| L925-D06 | Treat SYNC as a timing reference and measure sample age. | Conversion and filter delay remain part of the end-to-end budget. |
| L925-D07 | Keep sources pinned, examples separate and hardware claims traceable. | Reference software and manufacturer literature have separate publication terms. |
| L925-D08 | [Separate host identification from ESC validation](spi.md#cold-start-and-register-spaces). | In 0x80, reading core identity fields requires a host command write. A successful read-only probe alone never opens the data path. |
| L925-D09 | [Bound each bus call, CS session and complete operation](architecture.md#driver-contract) independently. | A frame may exceed the adapter limit and an image can require many commands. Require continuous CS within a command and preserve uncertain effects on late return. |
| L925-D10 | Keep one portable source list, checked-in version header and opt-in consumers. | A parent may build a source snapshot, link a CMake target or register an IDF component. The [comparison](library-comparison.md) identifies which peer conventions apply now. |
| L925-D11 | Treat the ESC as an optional, independent machine connection. | The service must wake without a sensor conversion or another fieldbus. The application owns publication, freshness, command permissions and recovery policy. |
| L925-D12 | Preserve 8 KiB for LAN9253/54 sizing. Limit initial compatibility process RAM access to the lower 4 KiB. Use the FIFOs for images and keep CSR commands below `0x1000`. | [The data sheets disagree](reference/registers.md#process-ram-limits). A budget can fit 8 KiB while a block above `0x1FFF` stays untransferable in 0x80. Offer the upper half as a separate option that stays unverified until guarded boundary tests on the exact revision. Direct SPI has separate evidence requirements. |
| L925-D13 | Bring up a dedicated external configuration EEPROM and four-wire SPI. Compare 20 MHz READ with **40 MHz FASTREAD** on the first board. | Use the actual clock and a board ceiling. Check CS, SCK duty and MISO margin on the fitted route. Higher rates through 80 MHz remain [framing and timing studies](spi.md#pin-and-register-timing). |
| L925-D14 | Require one exact host revision for each [probe](host-probe.md). Maintain independent register metadata and regression tests derived from the specifications. | No wildcard acceptance, mode guessing, external driver code or stack dependency. Host tests use synthetic revisions. Identify each fitted revision from marking, order code and errata, never from the reply. Revisit new silicon with its errata, board evidence and build identity. |
| L925-D15 | Run each driver call synchronously under one absolute deadline in monotonic microseconds, with single-attempt exchanges and a documented maximum count. Split any operation that waits for the chip into a start call and a check call that returns `Pending`. | A shared bus owner limits one dispatch to a few milliseconds. A chip reset takes at least 80 ms, and EEPROM, PHY and power operations can also exceed that limit. A blocking wrapper stays optional. |
| L925-D16 | Keep a [chip operation](architecture.md#what-belongs-in-this-repository) callable by a standalone client. Put CLI, board adapters and automated cases in optional examples or tests. Keep one console, one case list and one host script. | A chip can be exercised without implementing a stack, product commands or a resident service. The library adds no permits, retries, background polling or stored settings. |
| L925-D17 | Track [feature evidence](prompts/COVERAGE.md) in one inventory and check the [ownership rules](architecture.md#what-belongs-in-this-repository) within the same plan. | A second promptset for scope repeated the same review. Change ownership only for a demonstrated violation. A host test, physical measurement and external application exchange have different limits. One inventory derived from the data sheets lists every register and function. |
| L925-D18 | Offer a checked read and write by address and length for a slave stack, and window sessions with partial spans for mailboxes. | SOES and SSC call their hardware layer this way. Named operations alone would force each consumer to copy a register table. Every byte still resolves to a classified field, and a consuming effect must be named. |
| L925-D19 | Implement every function that the three chips offer to a host, also those that no current product needs. This covers Microchip SPI `0x80` and `0x82`, the parallel bus, Beckhoff SPI and the configuration of digital I/O. Verify `0x80` first. Keep everything outside the standard path a build option that is off by default. | A later product can then choose any function without new driver work. Each interface sits behind the same core-access seam, so named operations exist once. Refuse only what the silicon or network ownership forbids to the host. An unclear data sheet leads to a bench-unverified option, not to a missing function. |
| L925-D20 | Provide EEPROM emulation for all boot interfaces and dual, quad and SQI transfers as optional modules in the library. | Both are chip functions that firmware could need, and only a library operation makes them testable. The caller owns the stored content and the multi-lane port. A build without them is unchanged. |

## Open work

Choose the first board profile and silicon revision, verify EEPROM provisioning
and pin multiplexing, and set measurable deadlines for each workload.
Stack selection belongs to an optional external integration. Decide
distribution terms before a release. The [license file](../LICENSE) records the current status.
Optional SQI, emulation, fiber and third-port boards need independent
evidence before being advertised. LAN9255 and competing chips are comparative references.
