# Libraries and implementation examples

For an MCU-hosted instrument, start with the LAN9252 SPI examples, compare
how the stacks hand over a complete process image, then check the result
from a separate master. The [source walkthrough](reference/implementations.md)
links the actual functions, version-specific pitfalls, terms and test cases.
The [GitHub survey](reference/issue-review.md) separates popular projects,
confirmed corrections and unresolved symptoms. The portable library has
no stack dependency. Derive wire layouts and tests from the manufacturer
tables. Keep outside firmware, register headers, copied test fixtures and
images out of the library and packages. Review any future dependency and
its distribution terms independently.

## Portable library conventions

The [library comparison](library-comparison.md) covers repository layout,
builds, the public API and transport ownership across the chip libraries.

| Reference | What to reuse or compare |
| --- | --- |
| [DP8382x public API](https://github.com/janhavelka/DP8382x/blob/128338ca659161f4fc6b398b96bbbc9c94ae3a0a/include/DP8382x/DP8382x.h) | Family naming, explicit parts and revisions, separation of transport and application. A standalone PHY driver is unnecessary for the two internal PHYs. |
| [LDC161x](https://github.com/janhavelka/LDC161x/blob/a875dcbae58410cebee78933d8bb06f0ec86b472/README.md) | Caller-owned bus, deadlines, cooperative progress and fixed storage. An ESC has different chip-select and process-image requirements. |
| [TUSB32x owner service](https://github.com/janhavelka/TUSB32x/blob/0b59866c64747a47f26a1b14932acce5e33f4874/examples/02_owner_service/README.md) | Keep event collection short and serialize transactions in the owner. |
| [OneWireEEPROM](https://github.com/janhavelka/OneWireEEPROM/blob/5152e44530f27b4f33881e7add8fb4d3fb021b13/README.md) | Portable C++17 foundation, packaging, implementation sequence and separate hardware evidence. Its 1-Wire devices do not serve as the ESC's I²C EEPROM. |

## EtherCAT software and examples

| Engineering question | Where to start | What to verify |
| --- | --- | --- |
| Which code runs on the MCU? | [Beckhoff ET9300 SSC](https://www.beckhoff.com/en-gb/products/i-o/ethercat-development-products/etxxxx-software/et9300.html), [SOES](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/README.md) or [KickCAT](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/README.md) | The firmware chooses the stack, supplies its adapter and owns the product data. Compare [stack boundaries](reference/implementations.md#stack-boundaries) before selecting one. |
| How does a LAN9252 SPI transaction reach the core? | [Microchip Harmony for LAN9252](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/docs/readme_drvlan9252.md), [SOES Linux HAL](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/hal/linux-lan9252/esc_hw.c) and [KickCAT C++](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/lib/slave/src/ESC/Lan9252.cc) | Trace a CSR read and a multi-burst FIFO operation. [Compare busy polling, alignment and timeouts](reference/implementations.md#lan9252-indirect-spi). |
| What changes on LAN9253? | [Harmony LAN9253](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/docs/readme_drvlan9253.md) and [Microchip ESF](https://github.com/MicrochipTech/ethercat-software-framework/blob/769ce5e0c7fc99b68d77dda1413254c73198bfd5/ESF/Source/ESC/LAN925x.c) | [Review each SPI mode](reference/implementations.md#lan9253-spi-modes), even when the host register offsets match LAN9252. |
| What does a LAN9254 implementation look like? | [Paul Scherrer Institute FPGA interface](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/blob/4a3617c36efa4b918383171f345bf4df82793888/hdl/Lan9254HbiImpl.vhd) | This design uses a [parallel host bus](reference/implementations.md#lan9254-parallel-interface). SPI still needs separate evidence. |
| How does a sensor publish data? | [ESP32 Hall sensor + LAN9252](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/README.md) and [NuttX accelerometer example](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/examples/slave/lan9252/freedom-k64f/nuttx/main.cc) | [Check field offsets, freshness and command replay](reference/implementations.md#measurement-applications) independently of the link. |
| How can another ESC inform the design? | [ESP32-S3 + AX58100](https://github.com/ferneediaz/ethercat_proj/blob/afa14354c79a87afa6341cfe6f2716c9dd78167e/firmware/src/ax58100.c) and [Beckhoff EL9820 with ET1100](https://www.beckhoff.com/en-gb/products/i-o/ethercat-development-products/elxxxx-etxxxx-fbxxxx-hardware/el9820.html) | Compare event handling and application ownership. Each controller has its own wire protocol. |
| How can a second system check the node? | [SOEM](https://github.com/OpenEtherCATsociety/SOEM/blob/49fc34923b973c17700592319159af22157350c9/samples/slaveinfo/slaveinfo.c), [EtherCrab](https://github.com/ethercrab-rs/ethercrab/blob/b0f17d80383005e94343324861e9816d34b02d58/examples/dc-lan9252-groups.rs), [IgH](https://docs.etherlab.org/ethercat/1.6/doxygen/group__ApplicationInterface.html) and [Espressif SOEM ecat_io](https://components.espressif.com/components/espressif/soem/versions/0.1.0/examples/ecat_io) | [Compare mappings, clocks and recovery](reference/implementations.md#independent-masters). The Espressif example uses an ESP32-P4 master and a digital I/O slave. |

[LAN9252 is the first driver verification target](decisions.md) because
the indirect SPI path has several independent examples to compare. For a new
compact board, evaluate LAN9253 direct access against the measured workload.
No external example qualifies a timing limit or a board for this library.

See [ownership](architecture.md), [part selection](device-support.md),
[SPI limits](spi.md), the [PDF index](reference/README.md) and
[verification](verification.md).
