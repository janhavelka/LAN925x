# Board schematics and connector checks

Use this guide to identify possible fixtures. All routes below come from
published drawings and manuals. Verify continuity and fitted parts on the
actual board before use. None of these boards has a recorded bench result
in this library. For chip pin numbers, straps, power, reset and image
requirements see the [hardware guide](../hardware.md).

## Selecting a fixture

| Design | Useful for | Check first |
| --- | --- | --- |
| [EVB-LAN9252-SPI](https://www.microchip.com/en-us/development-tool/EVB-LAN9252-SPI) | First four-wire candidate with a separate MCU | J4–J7 shunts, header orientation, reset and loaded PDI |
| [EV83U94A](https://www.microchip.com/en-us/development-tool/EV83U94A) | LAN9253 direct or indirect SPI wiring | Default digital I/O setup, J1 baseboard routing, SW2 and EEPROM |
| [EV44C93A](https://www.microchip.com/en-us/development-tool/ev44c93a) and [EV50P30A](https://www.microchip.com/en-us/development-tool/ev50p30a) | On-board SAM D51 host with LAN9252 or LAN9253 | Existing host drives the bus. Population differs between boards. |
| [EV57N07A](https://www.microchip.com/en-us/development-tool/EV57N07A) | LAN9254 power, PHY and digital I/O reference | Digital I/O occupies many SPI pins. |
| [MIKROE-2851](https://www.mikroe.com/ethercat-click) and EasyCAT PRO | Alternative LAN9252 module layouts | Host voltage, reset access, clock routing, exact module and EEPROM |

Read the revision printed on the PCB, then find pin 1 on each connector.
With power removed, check ground, selected supply, link to each ESC pad
and any competing driver. Choose one power source and account for USB,
debugger and expansion-header feeds. Confirm the fitted shunts, resistor
options, jumpers marked DNP (do not populate), level translation and pull
rails. A matching connector or ESI filename alone cannot identify the PDI.

## LAN9252 SPI board

See [DS50002604A pp. 13–15](https://ww1.microchip.com/downloads/en/DeviceDoc/50002604A.pdf#page=13)
and schematic [figures A-1 through A-3, pp. 18–20](https://ww1.microchip.com/downloads/en/DeviceDoc/50002604A.pdf#page=18).
Use the following two connection options separately.

- For flying leads remove the J4–J7 shunts and use the center contacts
  in the table. Confirm TP2 (3.3 V) and TP3 (ground) against the power
  source. Keep a short return alongside SCK.
- For J3 check the four shunts at 2–3 for SPI. Positions 1–2 select the
  HBI path. Figure A-3 numbers J3 through 60. Verify the actual connector
  against that drawing before using its contact numbers.

| Signal | Center contact | J3 contact in figure A-3 | LAN9252 pin |
| --- | --- | --- | --- |
| SCK | J4.2 | 31 | 19 |
| SCS# | J5.2 | 30 | 50 |
| SO to MCU MISO | J6.2 | 33 | 13 |
| SI from MCU MOSI | J7.2 | 32 | 17 |
| IRQ | — | 49 | 44 |
| SYNC0 / LATCH0 | — | 9 | 34 |
| SYNC1 / LATCH1 | — | 11 | 18 |

Trace reset at SW1 and TP1. Check for access to TP4 (IRQ), TP6 (SYNC0)
and TP5 (SYNC1) even if test posts are unpopulated. J1 is IN and J2 OUT.
Figure A-2 shows U2, a 24FC512 with 2 kΩ pull-ups R19/R20. Confirm
E2PSIZE and the programmed image independently.

Figure A-1 on p. 18 shows LAN9252 pins 8, 9 and 10 tied to ground.
Verify continuity on the assembly before substituting a LAN9253. If
those connections are present, check each pad against DS00003421B.

- **8** selects crystal mode with CLK_25 off at power-on (table 3-12 p. 34).
- **9** must have ERRLED disabled (§11.12.1 p. 275).
- **10** carries WAIT_ACK. Leave it disabled at its SPI default (pp. 141,
  145 and 315). An enabled push-pull output could drive against ground.

Keep PME off both 9 and 10 (PME_PIN_SEL and PME_EN, p. 58).

For a different connector family see the
[EVB-LAN9252-HBIPLUS](https://www.microchip.com/en-us/development-tool/EVB-LAN9252-HBIPLUS)
[DS50002333C pp. 11–12, 19–20 and figure B-6 p. 44](https://ww1.microchip.com/downloads/en/DeviceDoc/50002333C.pdf#page=11)
and [SAM E54 PICtail setup DS70005377A p. 4](https://ww1.microchip.com/downloads/aemDocuments/documents/OTH/ProductDocuments/UserGuides/LAN9252-SAME54-EtherCAT-Application-Quick-StartGuide-70005377A.pdf#page=4).
Check switch settings and the correct EEPROM for each host interface.
The [three-port board](https://www.microchip.com/en-us/development-tool/EVB-LAN9252-3PORT)
and [digital I/O fiber setup](https://support.microchip.com/s/article/Setting-up-the-EVB-LAN9252-DIGIO-board-for-Fiber)
are separate designs with different port or PHY straps.

## LAN9253 EL9800 add-on

See [DS50003052B pp. 15–18](https://ww1.microchip.com/downloads/en/DeviceDoc/EVB-LAN9253-ADD-ON-for-Beckhoff-EL9800-UG-50003052.pdf#page=15),
the EEPROM procedure on p. 34 and [figure A-3 p. 40](https://ww1.microchip.com/downloads/en/DeviceDoc/EVB-LAN9253-ADD-ON-for-Beckhoff-EL9800-UG-50003052.pdf#page=40).
The default setup targets digital I/O. For SPI, isolate the baseboard's
drivers and check SW2 in the upper position (1–2 and 4–5). J2 runs from
pin 1 through 6 as follows.

| J2 pin | Signal | Check |
| --- | --- | --- |
| 1 | 3.3 V | Verify the power source and loading. |
| 2 | SCS# | Through SW2 contacts 4–5 to ESC pin 50. Keep high at boot. |
| 3 | SO | To MCU MISO. |
| 4 | SI | From MCU MOSI. |
| 5 | SCK | Through SW2 contacts 1–2 to ESC pin 19. |
| 6 | GND | Common return. |

**Verify the separate baseboard path.** See the
[standalone schematic 03-00120 Rev 1, sheet 3](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/BoardDesignFiles/EVB-LAN9253-ADD-ON_Schematic.PDF#page=3)
for PCB 04-11238 Rev 1. J1 connects the shared baseboard contact J4.37
to WD_TRIG at 1–2 or SCK at 2–3. The 1–2 setting specified for external
SPI in table 2-6 leaves J4.37 off the J2 clock. Check continuity with
power removed. SCS#, SI and SO also reach J4 at 21, 30 and 32. Ensure
the baseboard cannot drive those nets against the external MCU.

The SPI header lacks IRQ and SYNC. Table 2-4 refers to J202 while figure
A-3 shows J4. Trace J4.25 for IRQ, J4.41 for SYNC0 and J4.44 for SYNC1.
Table 2-1 p. 14 lists pin 25 as NC, 30 as SO and 32 as SI. The schematic
routes IRQ to 25, SI to 30 and SO to 32. Confirm each by continuity.
Check access to WAIT_ACK at TP2 (DNP). T1 is IN and T2 OUT. The schematic
shows a 24FC512 and 2.2 kΩ pull-ups. Verify the configured image before
issuing any `0x80`, `0x82` or `0x05` traffic. The last uses a separate
SPI protocol.

## SAM D51 combinations

See the [LAN9252 board manual DS50003012A pp. 13–15](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9252_SAM-D51-Evaluation-Board-Users-Guide-50003012A.pdf#page=13)
and [figure A-2 p. 19](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9252_SAM-D51-Evaluation-Board-Users-Guide-50003012A.pdf#page=19).
SW1 resets the ESC, SW2 the MCU. Check J6 at 1–2 for EEPROM or 2–3 for
JTAG. Trace SYNC0 and SYNC1 through J15 and J16. J3 exposes QSPI nets
also routed to the on-board MCU. Leave a second host disconnected until
the bus and reset ownership are established.

For the LAN9253 version check the assembly options around R43, R44, R45,
R55 and TP11 on the exact revision. Consult [AN4311 DS00004311A p. 2](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ApplicationNotes/ApplicationNotes/AN4311-LAN925x-EtherCAT-ESI-EEPROM-Emulation-Application-Note-DS00004311.pdf#page=2)
for EEPROM emulation and [Microchip's SAM D51 digital I/O note](https://support.microchip.com/s/article/Setting-up-DIGIO-on-EVB-LAN9252-3-SAMD51)
before changing the intended PDI. Emulated storage needs a running host
to service requests.

## LAN9254 digital I/O board

See [DS50003032B pp. 25–29](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9254-DIGIO-Evaluation-Board-UG-50003032.pdf#page=25)
and [figures A-3 through A-5, pp. 34–36](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9254-DIGIO-Evaluation-Board-UG-50003032.pdf#page=34).
This is a 32-channel digital I/O example without an MCU host. J20 and J21
are IN and OUT. Figure A-3 is useful for checking the 80-pin package,
especially VDD33BIAS and PHY B.

- TP5 traces to pin 57. A net labeled IRQ can have the LATCH1 function
  in digital I/O mode. Check the actual SYNC/LATCH configuration.
- J4.9 and J4.11 trace to the primary LATCH0 and LATCH1 pads, ESC pins
  43 and 22. LATCH_IN at contact 19 is a distinct digital I/O control.
  The coaxial paths J9 (LATCH1) and J10 (LATCH0) include unpopulated
  connectors and series resistors. See table 3-5 and figure A-4.
- Pins 65 and 66 serve DIGIO30 and DIGIO31 in this mode. Check external
  loads before considering them for SPI mode alternate latches.
  J1 emulation settings alone cannot establish SPI connectivity.

## Independent LAN9252 examples

These are circuit comparisons. Verify the actual product variant and
firmware before considering interoperability.

- [MIKROE EtherCAT Click schematic v101 p. 1](https://download.mikroe.com/documents/add-on-boards/click/ethercat_click/ethercat-click-schematic-v101.pdf#page=1).
  Trace 3.3 V logic and the local 24FC64F. On mikroBUS the PWM position
  carries SYNC0/LATCH0 and AN carries SYNC1/LATCH1. Check INT for IRQ
  and RST for reset. The host I²C contacts are disconnected from the
  local EEPROM. Check the unpopulated J1 option.
- [AB&T EasyCAT PRO AB&T03B Rev B, 160726 p. 1](https://www.bausano.net/images/arduino-easycat-pro/EASYCAT_PRO_160726.pdf#page=1).
  The JP2 castellated edge shows SYNC0, SYNC1, INT, SCS#, SCK, MOSI and
  MISO at 1–7 respectively, 3.3 V at 8 and ground at 9–10. Check the
  25 MHz oscillator and U3 (24LC32). ESC pin 11 has no host reset route
  in this drawing. Plan recovery accordingly.

Record PCB revision, assembly options, all jumper positions, measured
rails, host isolation, EEPROM image revision, PDI and the exact signal
paths in the [verification record](../verification.md). Use the
[bring-up worksheet](LAN925x-bring-up.pdf) to capture observations.
