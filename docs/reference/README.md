# Engineering references

[Documentation guide](../README.md) · [Open questions](../README.md#findings-to-resolve) · [Verification status](../verification.md)

| What to check | Source guide |
| --- | --- |
| Controller package, reset, straps, EEPROM and SYNC/LATCH | [Pin tables and corrections](../hardware.md) and [board schematics](boards.md) |
| Implemented register selectors and callbacks | [Typed catalog](register-catalog.md) and [SPI host probe](../host-probe.md) |
| Complete register and chip function ownership | [Chip inventory](chip-inventory.json), checked by [check_inventory.py](../../scripts/check_inventory.py) |
| Probe order, command bytes and timing | [SPI](../spi.md) and [register map, access rules and conflicting FIFO limits](registers.md) |
| Buffer placement and the master's view | [Worked process image, PDO direction, states and working counters](process-data.md) |
| IRQ clearing, watchdogs and timestamp capture | [Events and distributed clocks](events-and-clocks.md) |
| Stack, HAL, sensor applications and masters | [Source comparison](../ecosystem.md) and [pinned code walkthrough](implementations.md). See the [GitHub survey and fixes](issue-review.md). |
| ESP32-S3 binding | [ESP-IDF v6.1.1 driver limits](esp-idf.md) |

[Controller selection and RAM example (PDF)](LAN925x-selection.pdf) · [Bring-up and timing worksheet (PDF)](LAN925x-bring-up.pdf)

Both sheets are original A4 documents. Rebuild them with Python and ReportLab 4.4.10
using `python3 scripts/render_sheets.py`. Check the chip revision and board wiring
against the primary documents before using any value as a design constraint.

## Manufacturer PDFs

The links go directly to the original PDFs. The [manifest](sources.json)
pins 32 PDFs (1,909 pages) by byte count and SHA-256. From a repository checkout run

```sh
python3 scripts/fetch_references.py --list
python3 scripts/fetch_references.py LAN9253 HW53 AN3621
python3 scripts/fetch_references.py
python3 scripts/fetch_references.py --verify
```

The first command lists documents offline. The second downloads three. The third
completes the collection in `docs/reference/cache/` (about 63.8 MiB). The last checks
every file offline. Files that differ are reported and left untouched. If a
publisher revises a PDF, compare its revision history, page references and
engineering limits before refreshing the manifest. Builds never fetch documents.

Review date **2026-12-21**. Page numbers below are one-based PDF pages.
Use the document number on the title page to identify an edition. The AN1920
download URL contains `AN1910` even though the document is DS00001920B.
The [offline checker](../../scripts/check_repository.py) compares each index
row to the manifest and checks links to numbered pages in that collection.
When updating a source, verify the original page count
and recheck affected sections and diagrams before changing both files.

### Controllers and hardware checklists

| PDF | Revision | How to use it |
| --- | --- | --- |
| [selection](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/Brochures/00003614.pdf) | DS00003614B | Both pages. Compare resources, use the four-port footnote. |
| [LAN9252](https://ww1.microchip.com/downloads/en/DeviceDoc/00001909A.pdf) | DS00001909A | pp. 102–119, 197–201, 209–213 and 278–290. SPI, pin functions, FIFO credits and clock reads. |
| [LAN9253](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9253-Data-Sheet-DS00003421.pdf) | DS00003421B | pp. 41–47, 141–178, 262–268, 279–281, 289, 291 and 349–365. Reset, timing, RAM limits and clocks. |
| [LAN9254](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9254-Data-Sheet-DS00003422.pdf) | DS00003422B | Table 3-1, pp. 162–199, 283–289, 300–302, 310, 312 and 371–387. Pin mux, timing, RAM limits and clocks. |
| [LAN9255](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/00003646B.pdf) | DS00003646B | Sections 2–3. Integrated MCU comparison only. |
| [HW52](https://ww1.microchip.com/downloads/en/DeviceDoc/Schematic%20Checklist%20LAN9252%20SQFN%20Rev%20B.pdf) | Rev B | Use SQFN guidance for the matching part only. EEPROM straps on p. 23. |
| [HW53](https://ww1.microchip.com/downloads/en/DeviceDoc/LAN9253-HW-Design-Checklist-00003644B.pdf) | DS00003644B | Clock, PHY and strap review. Start from the checklist on p. 37. |
| [HW54](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DesignChecklist/LAN9254-HW-Design-Checklist-00003663.pdf) | DS00003663C | Sections 8–11 and checklist on p. 41. Compare SPI, MII, digital I/O and EEPROM. |

### Application notes

| PDF | Revision | How to use it |
| --- | --- | --- |
| [AN3621](https://ww1.microchip.com/downloads/en/Appnotes/AN3621-LAN9252-to-LAN9253-and-LAN9254-Migration-Guide-00003621A.pdf) | DS00003621A | Tables 1, 2 and 7. Check reused pins, strap resistors and PDI codes. |
| [AN3762](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ApplicationNotes/ApplicationNotes/AN3762-LAN9253-and-LAN9254-Connectivity-Options-Application-Note-00003762.pdf) | DS00003762B | SPI/SQI, parallel host, direct I/O and expansion wiring. |
| [AN4311](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ApplicationNotes/ApplicationNotes/AN4311-LAN925x-EtherCAT-ESI-EEPROM-Emulation-Application-Note-DS00004311.pdf) | DS00004311A | Bootstrapping and host responsibility for EEPROM requests. |
| [AN1916](https://ww1.microchip.com/downloads/en/Appnotes/00001916B.pdf) | DS00001916B | Historical integration reference. Review current SDK and SSC terms separately. |
| [AN1907](https://ww1.microchip.com/downloads/en/Appnotes/00001907C.pdf) | DS00001907C | pp. 5, 11–17 and 21. Compare PDI selection, SPI protocols and software changes. |
| [AN1911](https://ww1.microchip.com/downloads/en/Appnotes/00001911.pdf) | DS00001911A | pp. 2–5. Clock gating, disabling the EtherCAT core and power states. Check recovery assumptions. |
| [AN1920](https://ww1.microchip.com/downloads/en/Appnotes/AN1910-Application-Note-DS00001920B.pdf) | DS00001920B | pp. 3–5 and 9–15. Distinguish the startup bytes from the full image and the HBI/SPI workflow. |
| [AN1995](https://ww1.microchip.com/downloads/aemDocuments/documents/OTH/ApplicationNotes/ApplicationNotes/00001995A.pdf) | DS00001995A | pp. 4–9. SSC hardware hooks, indirect register access and the interrupted CSR example. |
| [AN2189](https://ww1.microchip.com/downloads/en/Appnotes/00002189A.pdf) | DS00002189A | pp. 2–9. Special link partners, isolation limits and PHY configuration. Keep outside the standard copper profile. |
| [AN2655](https://ww1.microchip.com/downloads/en/Appnotes/AN2655-LAN9252-SDK-Firmware-API-Guide-DS00002655A.pdf) | DS00002655A | pp. 6–8 and 12–17. Trace legacy SSC callback widths and ISR variants. Review ownership before reuse. |
| [AN3756](https://ww1.microchip.com/downloads/en/Appnotes/AN3756-LAN9253-LAN9254-Cable-Diagnostics-00003756A.pdf) | DS00003756A | pp. 2–4. Historical TDR and link estimates. Check the subsequent documentation update before relying on any feature. |
| [AN3764](https://ww1.microchip.com/downloads/en/Appnotes/AN3764-Parallel-Interfaces-LAN9253-LAN9254-00003764A.pdf) | DS00003764A | pp. 2, 11–17. Compare HBI configurations and bus cycles separately from SPI. |

### Evaluation boards and layout

| PDF | Revision | How to use it |
| --- | --- | --- |
| [SPI52](https://ww1.microchip.com/downloads/en/DeviceDoc/50002604A.pdf) | DS50002604A | pp. 13–15 and 18. Check the connector, power source, resets and hardwired straps against the schematic. |
| [HBI52](https://ww1.microchip.com/downloads/en/DeviceDoc/50002333C.pdf) | DS50002333C | pp. 11–12 and 19–20. Switch settings select DIGIO, HBI or SPI with GPIO. |
| [SAM52](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9252_SAM-D51-Evaluation-Board-Users-Guide-50003012A.pdf) | DS50003012A | pp. 9, 15 and 18–20. Trace the on-board MCU, shunts and QSPI nets. |
| [EL53](https://ww1.microchip.com/downloads/en/DeviceDoc/EVB-LAN9253-ADD-ON-for-Beckhoff-EL9800-UG-50003052.pdf) | DS50003052B | pp. 14–17 and 40. Confirm SW2, the host source and J1 routing against the standalone schematic. |
| [DIO52](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9252-DIGIO-EtherCAT-Evaluation-Board-User%27s-Guide-50002332C.pdf) | DS50002332C | pp. 12–16. Compare chip mode, fiber strap and indicator behavior on a digital I/O board. |
| [DIO54](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9254-DIGIO-Evaluation-Board-UG-50003032.pdf) | DS50003032B | pp. 13–15 and 34. Check configuration and the package pin numbers independently of the design checklist. |
| [PCB52](https://ww1.microchip.com/downloads/en/DeviceDoc/Placement%20Checklist%20for%20LAN9252%20SQFN.pdf) | Rev A | pp. 2–5, 7 and 9. Magnetics, fiber, crystal placement and straps for SQFN. |
| [ROUTE52](https://ww1.microchip.com/downloads/en/DeviceDoc/Routing%20Checklist%20for%20LAN9252%20SQFN.pdf) | Rev A | pp. 2–4 and 6–9. Compare copper pairs, fiber, clock, strap and termination guidance for SQFN. |
| [E54](https://ww1.microchip.com/downloads/aemDocuments/documents/OTH/ProductDocuments/UserGuides/LAN9252-SAME54-EtherCAT-Application-Quick-StartGuide-70005377A.pdf) | DS70005377A | pp. 3–5, 11–14. PICtail SPI wiring, signal integrity and matching the EEPROM for the example. |
| [PORT52](https://ww1.microchip.com/downloads/en/DeviceDoc/50002440A.pdf) | DS50002440A | pp. 13–18 and 31–36. PIC32 demo and historical SSC workflow. Use separate PHY and wiring evidence. |
| [SCH53](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/BoardDesignFiles/EVB-LAN9253-ADD-ON_Schematic.PDF) | 03-00120 Rev 1 | Sheets 2–3. Trace SW2 and the J1 clock and watchdog paths separately for external and baseboard hosts. |
| [COUPLER54](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/SupportingCollateral/6-Port-EtherCAT-Coupler-EVB-LAN9254-DIGIO-50003263.pdf) | DS50003263A | pp. 9–15. Four controllers, MII expansion, clock routing and six external ports. |

## Standards, changes and scope

- [Beckhoff ET1100 data sheet v2.1](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_et1100_datasheet_v2i1.pdf),
  section III §6.3, printed pp. III-55–III-62. This is the comparison
  source for PDI 05h. Prompt 61 used its transcribed values because the
  original was unavailable in the offline reference cache. The
  [report](../reports/prompt_61.md) records the still-open comparison.

- [ETG.2200 SubDevice Implementation Guide](https://www.ethercat.org/en/downloads/downloads_7BA2567EB9F443219AD0014448F674F2.htm)
  and [v3.2.3, PDF pp. 30–31](https://www.ethercat.org/download/documents/ETG2200_V3i2i3_G_R_EtherCATImplementationGuide.pdf#page=30).
  Check buffer counts and mapping against the device perspective on p. 34.
  See pp. 38–46 for tooling and conformance.
- [Beckhoff ESC technology, section I](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_esc_datasheet_sec1_technology_v2.5.pdf)
  covers working counters, memory mapping, clocks and watchdogs in §§2.4,
  7–9 and 13. [Section II, register descriptions](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_esc_datasheet_sec2_registers_v3.3.pdf)
  is useful for comparisons. Use each Microchip data sheet for actual device
  addressing, implemented features, side effects and wait times.
- Review product pages for [LAN9252](https://www.microchip.com/en-us/product/LAN9252),
  [LAN9253](https://www.microchip.com/en-us/product/LAN9253) and
  [LAN9254](https://www.microchip.com/en-us/product/LAN9254) before PCB release.
  Check current errata for the exact revision. In particular, consult the
  [LAN9254 Schmitt input correction](https://support.microchip.com/s/article/KB-LAN9254-Schmitt-Trigger-Input-Mode-Errata)
  and [LAN9253/54 cable diagnostics updates](https://support.microchip.com/s/article/Updates-to-LAN9253-LAN9254-Documentation).
- [ESP32-S3 SPI master v6.1.1](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/api-reference/peripherals/spi_master.html)
  covers transaction phases, DMA, GPIO routing, input delay and bus locking.
  Record the exact SDK version in each build and test report.
- Use the [library and stack source map](../ecosystem.md) for executable examples.
  The [controller comparison](../device-support.md) links competing manufacturers.

The manifest records engineering references, with no transfer of rights to
publisher documents, trademarks, stacks or generated files. Keep third-party
PDFs, extracted text and member-only materials outside public commits.
See [Microchip's publication guidance](https://www.microchip.com/en-us/about/legal-information/copyright).
For local text search use, for example,
`pdftotext -layout docs/reference/cache/LAN9253-DS00003421B.pdf -`.
Check diagrams, bit ranges and table footnotes in the rendered original.
