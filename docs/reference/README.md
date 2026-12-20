# Engineering references

[Controller selection and RAM example (PDF)](LAN925x-selection.pdf) · [Bring-up and timing worksheet (PDF)](LAN925x-bring-up.pdf)

Both sheets are original A4 documents. Rebuild them with Python and ReportLab 4.4.10
using `python3 scripts/render_sheets.py`. Check the chip revision and board wiring
against the primary documents before using any value as a design constraint.

## Manufacturer PDFs

The links go directly to the original PDFs. The [manifest](sources.json)
pins 12 editions by byte count and SHA-256. From a repository checkout run

```sh
python3 scripts/fetch_references.py --list
python3 scripts/fetch_references.py LAN9253 HW53 AN3621
python3 scripts/fetch_references.py
python3 scripts/fetch_references.py --verify
```

The first command lists documents offline. The second downloads three. The third
completes the collection in `docs/reference/cache/` (about 22 MiB). The last checks
every file offline. Files that differ are reported and left untouched. If a
publisher revises a PDF, compare its revision history, page references and
engineering limits before refreshing the manifest. Builds never fetch documents.

| PDF | Revision | How to use it |
| --- | --- | --- |
| [selection](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/Brochures/00003614.pdf) | DS00003614B | Both pages. Compare resources, use the four-port footnote. |
| [LAN9252](https://ww1.microchip.com/downloads/en/DeviceDoc/00001909A.pdf) | DS00001909A | pp. 102–119, 197–201 and 210–213. SPI framing, DC and FIFO credits. |
| [LAN9253](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9253-Data-Sheet-DS00003421.pdf) | DS00003421B | pp. 41–47, 141–178, 262–268 and 279–280. Reset, direct map, timing, DC and PRAM. |
| [LAN9254](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9254-Data-Sheet-DS00003422.pdf) | DS00003422B | Table 3-1, pp. 162–199, 283–289. Check the actual pin multiplexing and timing. |
| [LAN9255](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/00003646B.pdf) | DS00003646B | Sections 2–3. Integrated MCU comparison only. |
| [HW52](https://ww1.microchip.com/downloads/en/DeviceDoc/Schematic%20Checklist%20LAN9252%20SQFN%20Rev%20B.pdf) | Rev B | Use SQFN guidance for the matching part only. EEPROM straps on p. 23. |
| [HW53](https://ww1.microchip.com/downloads/en/DeviceDoc/LAN9253-HW-Design-Checklist-00003644B.pdf) | DS00003644B | Clock, PHY and strap review. Start from the checklist on p. 37. |
| [HW54](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DesignChecklist/LAN9254-HW-Design-Checklist-00003663.pdf) | DS00003663C | Sections 8–11 and checklist on p. 41. Compare SPI, MII, digital I/O and EEPROM. |
| [AN3621](https://ww1.microchip.com/downloads/en/Appnotes/AN3621-LAN9252-to-LAN9253-and-LAN9254-Migration-Guide-00003621A.pdf) | DS00003621A | Tables 1, 2 and 7. Check reused pins, strap resistors and PDI codes. |
| [AN3762](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ApplicationNotes/ApplicationNotes/AN3762-LAN9253-and-LAN9254-Connectivity-Options-Application-Note-00003762.pdf) | DS00003762B | SPI/SQI, parallel host, direct I/O and expansion wiring. |
| [AN4311](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ApplicationNotes/ApplicationNotes/AN4311-LAN925x-EtherCAT-ESI-EEPROM-Emulation-Application-Note-DS00004311.pdf) | DS00004311A | Bootstrapping and host responsibility for EEPROM requests. |
| [AN1916](https://ww1.microchip.com/downloads/en/Appnotes/00001916B.pdf) | DS00001916B | Historical integration reference. Review current SDK and SSC terms separately. |

## Standards, changes and scope

- [ETG.2200 SubDevice Implementation Guide](https://www.ethercat.org/en/downloads/downloads_7BA2567EB9F443219AD0014448F674F2.htm)
  and [implementation guide PDF](https://www.ethercat.org/download/documents/ETG2200_V3i2i3_G_R_EtherCATImplementationGuide.pdf).
  For the allocation model search for “DPRAM size and number of SyncManagers” and
  “Number of FMMUs”. The [earlier table](https://www.ethercat.org/download/documents/ETG2200_V3i2i2_G_R_EtherCATImplementationGuide.pdf#page=30)
  shows the same single and triple buffer calculation.
- [Beckhoff ESC technology, section I](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_esc_datasheet_sec1_technology_v2.5.pdf)
  explains memory mapping, clocks, SyncManagers and watchdogs. Use each Microchip
  data sheet for actual device addressing, side effects and wait times.
- Review product pages for [LAN9252](https://www.microchip.com/en-us/product/LAN9252),
  [LAN9253](https://www.microchip.com/en-us/product/LAN9253) and
  [LAN9254](https://www.microchip.com/en-us/product/LAN9254) before PCB release.
  Check current errata for the exact revision. In particular, consult the
  [LAN9254 Schmitt input correction](https://support.microchip.com/s/article/KB-LAN9254-Schmitt-Trigger-Input-Mode-Errata)
  and [LAN9253/54 cable diagnostics updates](https://support.microchip.com/s/article/Updates-to-LAN9253-LAN9254-Documentation).
- [ESP32-S3 SPI master](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/spi_master.html)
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
