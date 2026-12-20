# Libraries and implementation examples

These are pinned public references. There is no runtime dependency on another
project. Check the exact license and any generator conditions before introducing
third-party code. Reuse an interface only when the electrical and timing
semantics agree.

## Portable library conventions

| Reference | What to reuse or compare |
| --- | --- |
| [DP8382x public API](https://github.com/janhavelka/DP8382x/blob/128338ca659161f4fc6b398b96bbbc9c94ae3a0a/include/DP8382x/DP8382x.h) | Family naming, explicit parts and revisions, separation of transport and application. A standalone PHY driver is unnecessary for the two internal PHYs. |
| [LDC161x](https://github.com/janhavelka/LDC161x/blob/a875dcbae58410cebee78933d8bb06f0ec86b472/README.md) | Caller-owned bus, deadlines, cooperative progress and fixed storage. An ESC has different chip-select and process-image requirements. |
| [TUSB32x owner service](https://github.com/janhavelka/TUSB32x/blob/0b59866c64747a47f26a1b14932acce5e33f4874/examples/02_owner_service/README.md) | Keep event collection short and serialize transactions in the owner. |
| [OneWireEEPROM](https://github.com/janhavelka/OneWireEEPROM/blob/5152e44530f27b4f33881e7add8fb4d3fb021b13/README.md) | Portable C++17 foundation, packaging, implementation sequence and separate hardware evidence. Its 1-Wire devices do not serve as the ESC's I²C EEPROM. |

## EtherCAT software and examples

| Reference | Useful evidence | Limits |
| --- | --- | --- |
| [Beckhoff ET9300 SSC](https://www.beckhoff.com/en-gb/products/i-o/ethercat-development-products/etxxxx-software/et9300.html) | Slave stack, application hooks and device generation workflow. | Select and obtain under the applicable terms for the product. |
| [Microchip Harmony for LAN9252](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/docs/readme_drvlan9252.md) and [LAN9253](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/docs/readme_drvlan9253.md) | Device-to-SSC interface, startup and demonstration applications. | MCU-specific. Check each driver against the current data sheet before adapting. |
| [SOES Linux LAN9252 port](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/hal/linux-lan9252/esc_hw.c) and [stack](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/README.md) | Study the SPI boundary between a slave stack and its controller. | Inspect the [license](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/LICENSE), target assumptions and timeouts. |
| [ESP32 Hall sensor + LAN9252](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/README.md) | Example of separate SPI hosts for a sensor and EasyCAT. | Application example. Verify actual cycle time and firmware options independently. |
| [ESP32-S3 + AX58100](https://github.com/ferneediaz/ethercat_proj/blob/afa14354c79a87afa6341cfe6f2716c9dd78167e/firmware/src/ax58100.c) | Compare a Zephyr/SOES SPI implementation on another ESC. | Different device, SPI protocol and framework. |
| [Espressif SOEM ecat_io](https://components.espressif.com/components/espressif/soem/versions/0.1.0/examples/ecat_io) | Independent master-side experiment with LAN9252 digital I/O. | The ESP32-P4 runs the master. An MCU-hosted slave requires its own PDI access and application behavior. |

**Practical choice.** LAN9252 provides the widest selection of readily inspectable
SPI examples among these Microchip parts. LAN9253 adds direct addressing in a
compact package. ET1100 has a [Beckhoff reference kit](https://www.beckhoff.com/en-gb/products/i-o/ethercat-development-products/elxxxx-etxxxx-fbxxxx-hardware/el9820.html).
Public project counts describe visibility. Device shipments and support
commitments require separate evidence. Validate the chosen stack and board with an independent master.

See [ownership](architecture.md), [part selection](device-support.md) and the
[PDF index](reference/README.md).
