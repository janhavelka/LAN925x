# Two-port measurement node

Use an ESP32-S3 host with a LAN9252I/ML evaluation design as the first
compatibility-mode candidate. Evaluate a LAN9253-I/R4X for a compact new
board. Both devices have two integrated 100BASE-TX transceivers.
The ESC handles EtherCAT frames as they pass through. The host can exchange
data entirely over SPI without an Ethernet MAC, RMII or an IP stack.

This is a schematic review guide. No board has been qualified here.
For a module start with the [connector and jumper guide](reference/boards.md).
For a new design match the part, package, revision, straps, fitted EEPROM
and loaded PDI before selecting a [wire protocol](spi.md).

## Connections to reserve

These are **ESC package pin numbers** in SPI with GPIO mode. The MCU board
chooses its own pins. Columns 52, 53 and 54 use the following data sheets
throughout this guide. Page numbers refer to those editions.

- [LAN9252 DS00001909A](https://ww1.microchip.com/downloads/en/DeviceDoc/00001909A.pdf#page=11)
  pp. 11–16, tables 3-1 and 3-2, 64-pin QFN and TQFP-EP.
- [LAN9253 DS00003421B](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9253-Data-Sheet-DS00003421.pdf#page=12)
  pp. 12–15, figure 3-1 and table 3-1, 64-pin QFN.
- [LAN9254 DS00003422B](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9254-Data-Sheet-DS00003422.pdf#page=12)
  pp. 12–15, figure 3-1 and table 3-1, 80-pin TQFP-EP.
  See [pin conflicts](#documentation-conflicts-and-errata) before layout.

| ESC signal | 52 | 53 | 54 | Route and direction in ordinary SPI |
| --- | --- | --- | --- | --- |
| SCS# | 50 | 50 | 63 | Dedicated MCU output. Hold high at boot and low through the complete command. |
| SCK | 19 | 19 | 26 | MCU output. Check idle level and the first edge at the ESC. |
| SI / SIO0 | 17 | 17 | 21 | MCU MOSI to ESC. |
| SO / SIO1 | 13 | 13 | 15 | ESC to MCU MISO. Check release with SCS# high before sharing. |
| SIO2, SIO3 | 12, 35 | 12, 35 | 14, 48 | Quad transfers require four bidirectional lanes. Check emulation straps on 53/54. |
| RST# | 11 | 11 | 11 | Bidirectional open-drain with an internal pull-up. Add an external pull-up when the MCU senses the net. Assert low or release to high impedance. |
| IRQ | 44 | 44 | 57 | ESC to interrupt input. Allow for the default active-low open-drain signal. |
| SYNC0 / LATCH0 | 34 | 34 | 43 | ESC trigger output or external timestamp input. |
| SYNC1 / LATCH1 | 18 | 18 | 22 | Second timing channel, independently selectable. |
| WAIT_ACK / PME | — | 10 | 10 | Optional ESC output. Recheck the old LAN9252 fiber strap at this pad. PME can instead use ERRLED or either SYNC/LATCH pin (53/54 p. 58). LAN9252 has no PME pin and signals wake through IRQ. |
| EESDA, EESCL | 42, 43 | 42, 43 | 55, 56 | Dedicated serial EEPROM bus. Also TMS and TCK. |
| E2PSIZE / RUNLED | 45 | 45 | 58 | Sampled at reset, then used as an indicator. |
| CHIP_MODE1, CHIP_MODE0 | 46, 48 | 46, 48 | 59, 61 | Shared with link indicators. Verify pulls with LEDs fitted. |
| TESTMODE | 41 | 41 | 54 | Tie to VSS for normal operation. |

Budget seven MCU signals for four-wire SPI, IRQ, SYNC0 and controlled reset.
An ADC-to-ESC latch route can bypass the MCU. A second MCU timing input adds
a pin. Prefer separate SPI hosts for a precision ADC and the ESC. If sharing
is necessary, measure worst-case bus occupancy including long DMA transfers.

The ESC samples SI on rising SCK edges and shifts SO on falling edges.
Check mode 0 or 3, MSB first, actual input delay, and setup and hold at the
device. Recheck the waveform on long headers and through isolators. Use
[part-specific timing](spi.md) even with the same PDI value. See 52 p. 102,
53 p. 141, 54 p. 162 and [AN3762 DS00003762B](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ApplicationNotes/ApplicationNotes/AN3762-LAN9253-and-LAN9254-Connectivity-Options-Application-Note-00003762.pdf#page=11)
p. 11, figures 1–2.

## GPIO and indicator pads

Use the SPI columns of tables 3-1 and 3-2 cited above. Each row gives
package pin numbers in logical order. Confirm the fitted package, trace
each net and check continuity with power removed before declaring it to
[the pin operations](architecture.md#gpio-and-leds). Exclude disputed,
grounded or shared nets from the connected masks.

| Signals in order | LAN9252 QFN64 or TQFP64 and LAN9253 QFN64 | LAN9254 TQFP80 |
| --- | --- | --- |
| GPIO 0 through 3 | 36, 39, 40, 49 | 49, 52, 53, 62 |
| GPIO 4 through 7 | 23, 22, 21, 16 | 30, 29, 28, 20 |
| GPIO 8 through 11 | 15, 33, 29, 26 | 19, 41, 36, 33 |
| GPIO 12 through 15 | 27, 28, 30, 31 | 34, 35, 37, 38 |
| LINK0, LINK1, RUN | 48, 46, 45 | 61, 59, 58 |
| LINK2 in three-port mode | 29 | 36 |
| ERR on 53/54 only | 9 on 53 | 9 |

Three-port SPI uses the GPIO pads for MII and LINK2. The two
three-port modes keep the LED numbering. On 54 check GPIO10 on 36,
GPIO0 on 49 and GPIO3 on 62 against the MII checklist conflict.
Verify RUN on 58 independently of the supply checklist conflict.
On 53/54 check pin 9 against VSS, PME selection and the two-port
100FD_B strap. In three-port mode 100FD_B moves to MII_TXD1.
Never enable ERRLED on a grounded pad. An EEPROM load error forces
the ERRLED output enabled only for active-low polarity (HW_CFG bit 4
clear). This can happen before host intervention. See both data sheets
p. 28 and section 11.12.2.
Measure strap levels, pulls, driver polarity, actual voltage and LED
response separately on [bench 72](prompts/94_case-72-services-capture.md).
See 52 pp. 201, 208, 296, 53 pp. 267, 275–276, 368 and
54 pp. 288, 296–297, 390–391.

## Port and strap review

Record the **binary** CHIP_MODE1,0 levels at the pins. These select port
routing. The EEPROM separately selects the process data interface (PDI).

| Levels | 52 | 53 and 54 |
| --- | --- | --- |
| `00` | Ports 0, 1 use PHY A, B | Ports 0, 1 use PHY A, B |
| `01` | Reserved | Same ports. Bit 0 doubles as 100FD_A in two-port mode. |
| `10` | Ports 0, 1, 2 use A, B, MII | A, B, MII |
| `11` | Ports 0, 1, 2 use MII, B, A | MII, B, A |

On 53/54 in two-port mode check 100FD_A and 100FD_B (ERRLED, pin 9)
separately. A high level forces 100 Mb/s full duplex and disables
autonegotiation and Auto-MDIX for that PHY. Check the VDD33 domain of pin 9.
Fit suitable pull-downs where LED loading would defeat the intended low
level. Check straps again with all programmers and expansion boards connected.

Three ports use SPI and replace GPIO with MII signals. A third copper link
needs an external PHY. Check MII clock direction, reset sequencing, link
polarity and a link indication valid for 100 Mb/s full duplex. Label IN
and OUT according to the actual routing. A board with a single connector
cannot pass a line through. Test downstream behavior on reset and power loss.
See 52 pp. 51, 296, 53 pp. 28–32, 368, 54 pp. 28–32, 390–391 and
[Microchip's three-port guidance](https://support.microchip.com/s/article/LAN925x-3-Ports-Connection-with-External-PHY-EtherCAT).

For a three-port external PHY, route the ESC's 25 MHz `MII_CLK25`
output to the PHY reference and the PHY receive clock to the ESC's
`MII_RXCLK` input. Leave the PHY `TX_CLK` unconnected. Check the
connector map and the selected package separately.

| ESC | MII_CLK25 output | MII_RXCLK input | External PHY connection and pin tables |
| --- | --- | --- | --- |
| LAN9252 | 25 | 36 | DS00001909A section 12.9.1.1 p. 203, figure 12-5, tables 3-1, 3-2 and 3-6 |
| LAN9253 | 25 | 36 | DS00003421B section 11.11.1.1 p. 270, figure 11-5, tables 3-1 and 3-5 |
| LAN9254 | 32 | 49 | DS00003422B section 11.11.1.1 p. 291, figure 11-5, tables 3-1 and 3-5 |

On a LAN9252 fiber board record FXLOSEN and each port's FXSDEN strap
and signal-detect or loss-of-signal wiring. Verify the selected input
against the transceiver. Disable MI link detection for any 100BASE-FX
port and check `0510` bit 2 after power-up. Register 18 cannot select
the medium. A third-port fiber PHY needs external logic to detect a
restart from enhanced link detection, reset the PHY and reset or disable
the transceiver. Check that circuit and the selected routes on
[bench 85](prompts/94_case-85-board-options.md). See DS00001909A pp. 18–19,
141–142, 162, 203 fig. 12-5 and 205 §12.9.6.

**Before substituting a LAN9253 for a LAN9252**, compare every net with
[AN3621 DS00003621A](https://ww1.microchip.com/downloads/en/Appnotes/AN3621-LAN9252-to-LAN9253-and-LAN9254-Migration-Guide-00003621A.pdf#page=2)
pp. 2–3, tables 1–2. A copper LAN9252 can ground pins 8–10 (FXLOSEN,
FXSDA, FXSDB). On 53 those pads have clock, PHY/LED and WAIT_ACK/PME
functions. A grounded pin 10 can short an enabled push-pull output.
Check polarity, drive type and mux even when the host ignores WAIT_ACK.
When enabled in indirect mode the indication stays inactive, which does
not guarantee a floating pad. Use the handshake only in the supported
direct mode or budget the specified worst-case waits. See 53 pp. 141, 145,
315 and 54 pp. 162, 166, 336.

## Circuit checklist

Use the [matching hardware and layout checklists](reference/README.md).
For the following checks see LAN9252 **SQFN** schematic checklist Rev B
pp. 2–7, 11–15, 21–25, LAN9253 DS00003644B pp. 3–16, 25, 32–35 and LAN9254
DS00003663C pp. 4–17, 29, 36–39. Verify exposed pad geometry and ground
vias against the exact package drawing.

| Nets in listed order | 52 and 53 | 54 |
| --- | --- | --- |
| OSCI, OSCO, OSCVDD12, OSCVSS | 1, 2, 3, 4 | 1, 2, 3, 4 |
| VDD33, REG_EN | 5, 7 | 5, 7 |
| VDDIO | 14, 20, 32, 37, 47 | 16, 27, 39, 50, 60 |
| VDDCR | 6, 24, 38 | 6, 31, 51 |
| VDD12TX1, VDD12TX2 | 56, 59 | 72, 75 |
| VDD33TXRX1, VDD33TXRX2 | 51, 64 | 67, 80 |
| RBIAS, VDD33BIAS | 57, 58 | 73, 74 |
| A TX+, TX−, RX+, RX− | 53, 52, 55, 54 | 69, 68, 71, 70 |
| B TX+, TX−, RX+, RX− | 62, 63, 60, 61 | 78, 79, 76, 77 |

### Rails and Ethernet

- Check VDDIO (1.62–3.60 V), VDD33 and analog 3.3 V domains (3.0–3.6 V),
  1.2 V domains (1.14–1.26 V) and magnetics supply (2.25–3.6 V). Match
  logic thresholds and pull-ups to both ends. Avoid 5 V drive and injection
  into an unpowered device. Keep VDDIO and the magnetics supply within
  ±10% of the selected levels after startup. Check the extended industrial
  grade restrictions on regulator and magnetics voltage in note 4.
- REG_EN at 3.3 V enables the internal core and oscillator regulators.
  Keep external loads off them. For the regulator at VDDCR pin 6 the data
  sheets specify 1.0 µF with 0.1 Ω ESR, and the checklists also require
  470 pF there. The HW52 Rev B checklist p. 13 allows up to 2.0 Ω. Design
  to the data sheet value. With REG_EN grounded supply VDDCR and OSCVDD12 externally
  at 1.2 V and retain VDD33. See §4.1 on 52 p. 31 and 53/54 p. 39.
- Check bypass at each supply pin, the ferrite feed to the joined
  VDD12TX pins and the separate analog supply filters. Check values for
  each part. For example, the SQFN Rev B checklist p. 13 specifies up to
  0.01 µF at each VDD12TX pin, while DS00003644B p. 3 and DS00003663C
  p. 4 specify up to 0.1 µF. Use a short quiet path for the 12.1 kΩ 1%
  RBIAS resistor to ground.
- As a **typical** two-link D0 traffic example with internal regulator and
  3.3 V magnetics, the device and magnetics draw about 112 + 82 mA on 52
  and 114.86 + 82.48 mA on 53/54. Size the supply and thermal path for
  worst case, converters, LEDs, host and sensors separately. See 52 pp. 307,
  309–310, 53 pp. 381, 383–384 and 54 pp. 403, 405–406.
- Route each copper pair at 100 Ω differential to suitable isolated
  magnetics. Check the 49.9 Ω 1% terminations, supply filters and center
  taps against the chosen magnetics and PHY circuit. Review isolation
  clearances, ESD, chassis/shield termination and coupling to sensor returns.
  Provide separate module power unless an explicit cable power design exists.
  See the SQFN [placement](https://ww1.microchip.com/downloads/en/DeviceDoc/Placement%20Checklist%20for%20LAN9252%20SQFN.pdf#page=2)
  and [routing](https://ww1.microchip.com/downloads/en/DeviceDoc/Routing%20Checklist%20for%20LAN9252%20SQFN.pdf#page=2)
  checklists Rev A pp. 2–4.

### Oscillator and reset

Use a 25 MHz source. Budget ±25 ppm total for EtherCAT including initial
tolerance, load error, temperature and aging. Ethernet's ±50 ppm alone
is insufficient. Check crystal load, startup and drive level. For an
external single-ended clock drive OSCI and leave OSCO open. Check the
specific input mode and voltage limits before connecting a logic source.

On 53/54, pin 8 is a three-level **power-on** strap. Table 3-12 p. 34
selects crystal mode with CLK_25 off below 0.8 V, crystal mode with output
enabled at the middle level (floating near VDD33/2), or Schmitt input with
output enabled above 2.2 V. Account for the subsequent output on that net.
RST# and EtherCAT system reset do not resample these clock choices.

| Event | Design and scope check |
| --- | --- |
| Power cycle | Check the specified rise to operating range within 50 ms and fall to zero within 500 ms. Bring VDDIO from 1 V to 80% of nominal within 15 ms unless using the specified external reset provision. |
| Power-on reset (POR) | Use pulls on straps and ensure valid levels by 15 ms after the rails reach operating levels. Prevent external drivers from overriding them. RST# may be undriven before power is valid. |
| External RST# | Hold low for at least 200 µs. Release only with stable clock and at least 25 ms after all external rails reach operating levels. For chained CLK_25 on 53/54 see note 27 and allow 25 ms per device. |
| Reset after POR | Around RST# release meet at least 200 ns strap setup and 10 ns hold. Outputs can start driving from 3 µs after release. Check connected drivers before releasing reset. |
| EtherCAT system reset | The ESC drives RST# low for at least 80 ms. A shared reset net can also restart the host. Plan for interrupted acquisition and bus ownership during recovery. |

Typical internal reset times (POR about 21 ms, pin reset about 760 µs on
52 or 1.3 ms on 53/54) cannot prove readiness. Follow the [cold-start
sequence](spi.md) with a deadline, separate chip selects and verified
BYTE_TEST, HW_CFG.READY and identity before writes. Confirm that the
application can recover from a host-only reboot as well as a cold reset.

See 52 pp. 39–41, 316–318, 320–321 (tables 18-9 through 18-12),
53 pp. 47–49, 390–392, 394–395 and 54 pp. 47–49, 412–414, 416–417
(tables 17-9 through 17-12).

## EEPROM and initial configuration

Fit a dedicated serial EEPROM for the first board. Keep sensor calibration
storage separate. Size the SII (SubDevice Information Interface) image for
the fitted memory and keep the master-side ESI XML aligned with the actual
firmware and image. Record the EEPROM part number, density strap, write
protection, image revision and verified readback before setting the
[external EEPROM declaration](host-probe.md). Retain independent reset
control. Use 20 MHz as a reference and measure the 40 MHz FASTREAD margin
on the selected route. See [SPI pin timing](spi.md#pin-and-register-timing).

1. Check device addressing, address straps (A2…A0 low where present),
   supply, write protection and page size. E2PSIZE low selects 1–16 Kbit
   devices with one address byte, high selects 32 Kbit–4 Mbit devices
   with two. Check RUNLED loading at reset. Fit external pull-ups on
   EESCL and EESDA. Check the actual bus capacitance and 300 ns rise/fall
   limits at the nominal 148.8 kHz clock. The checklists specify 10 kΩ
   (52 p. 23, 53 p. 32, 54 p. 36). Some [evaluation designs](reference/boards.md)
   use 2 or 2.2 kΩ. Resolve any departure for the actual bus.
2. On 53/54 the sampled EESCL, EESDA and RUNLED levels form
   `EE_EMUL[2:0]`. For a real EEPROM the first two must both be high
   (`110` or `111`). A stuck-low line or connected debugger can select
   emulation. In emulation `000` boots PDI `0x80`, `100` boots `0x82`
   and `101` boots `0x05` with additional SPI straps. WAIT_ACK starts
   disabled. Use worst-case timing, leave CS inactive while applying bus
   changes and wait at least 1.5 µs after the last emulation data write
   before the next access. The host must service later EEPROM requests.
   See [AN4311 DS00004311A](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ApplicationNotes/ApplicationNotes/AN4311-LAN925x-EtherCAT-ESI-EEPROM-Emulation-Application-Note-DS00004311.pdf#page=1)
   pp. 1–3 and tables 13-3 and 13-4 in 53 pp. 369–371 and 54 pp. 391–393.
3. Generate and verify the full image, including identity, port settings,
   PDI and configuration checksum. Preserve a recovery method independent
   of a functioning host PDI. Use a controlled programming procedure with
   readback. For host writes on 53 first verify assignment by the master
   (`0x0500` bit 0), ownership by the MCU (`0x0501` bit 0), busy and
   error status per [Microchip KB 000015076](https://support.microchip.com/s/article/Writing-the-EEPROM-using-the-MCU).
   Keep provisioning out of ordinary driver startup.
4. Cold cycle the board, especially after changing enhanced link settings.
   Check the loaded values, EEPROM status, both links and ESC DL Status
   `0x0110` bit 0 (PDI operational) before process data access.
   HW_CFG.READY, PDI operational and the EtherCAT OP state are separate
   checks. Compare [identity fields and EEPROM status](reference/registers.md#identify-the-silicon-and-the-loaded-image).
   See 52 pp. 238–239, 243, 53 pp. 307–308, 312 and 54 pp. 328–329, 333.

Check [words 0–7 offline](config-area.md) before comparing a readback.
For SPI with GPIO, compare the following **word** offsets in the SII
configuration area with **byte** addresses in the EtherCAT core.

| SII word | Core address | Review on readback |
| --- | --- | --- |
| 0, low byte | `0x0140` | PDI selection. Check `0x80` for the first candidate. |
| 0, high byte | `0x0141` | Enhanced link and device emulation. Bits 3 and 2 of this register are independent of EEPROM. |
| 1, low byte | `0x0150` | In 53/54 Microchip SPI, bits 2, 1, 0 select event/status reporting, WAIT_ACK polarity and driver. LAN9252 defines no SPI fields here. |
| 1, high byte | `0x0151` | SYNC/LATCH selection, drive and event mapping. |
| 2 | `0x0982–0x0983` | SYNC pulse length. |
| 3 | `0x0152–0x0153` | Extended configuration including GPIO direction and driver type. |
| 4 | `0x0012–0x0013` | Configured station alias. |
| 5 | `0x0142–0x0143`, `0x0510` bit 2 | ASIC configuration and MI link detection. Decode for the exact part. |

See 52 pp. 51, 201–202, 295, 53 pp. 26–29, 268–269, 366–367 and
54 pp. 26–29, 289–290, 388–389. For the LAN9252 workflow see
[DS00001920B](https://ww1.microchip.com/downloads/en/Appnotes/AN1910-Application-Note-DS00001920B.pdf#page=3)
pp. 3–5 and 9–15. The initial bytes alone cannot identify or describe a
complete slave to its master.

## Clock and capture

For a measurement route, use SYNC0 to trigger a conversion or feed a timer
capture input, and feed ADC data-ready to LATCH1. Select the corresponding
directions in the image. Hold the trigger inactive during reset and image
load. Check drive type, polarity, pulse width, voltage translation and
contention if an incorrect image selects an output on the ADC line.

| SPI device | If a channel is configured as a SYNC output |
| --- | --- |
| 52 | No alternate input documented for the corresponding LATCH. |
| 53 | The corresponding LATCH is held low internally. Remapping is available in digital I/O mode. |
| 54 | LATCH0 can move to pin 65 when SYNC0 uses pin 43. LATCH1 can move to pin 66 when SYNC1 uses pin 22. Check that the board routes those pads. |

On 53/54 the alternative LATCH functions on pins 10 and 44/57 belong to
**digital I/O mode**. In SPI mode check WAIT_ACK, IRQ and PME sharing.
On 54 the digital I/O functions of pins 65 and 66 are DIGIO30 and DIGIO31.
Compare each table 3-1 with 52 §12.2 p. 197, 53 §11.2 pp. 262–263 and
54 §11.2 pp. 283–284 including table 11-1.

The data sheets specify maximum 15 ns SYNC output jitter and minimum
15 ns spacing between latch events. Absolute synchronization, lossless
capture rate and sample age require separate measurement. Check the
latch mode if another edge can arrive before service. Include trigger
latency, converter filter delay and the time span of the measurement.

For IRQ fit a suitable pull-up to VDDIO in open-drain mode. Polarity
selection applies to push-pull. Recheck the driver and polarity after
digital reset because the settings can persist. Keep the clock debug
function off the IRQ pad. Record the event in the ISR and service it in
the SPI owner. See 52 pp. 57–58, 53/54 pp. 64–65, the
[register reference](reference/registers.md) and
[event and clock handling](reference/events-and-clocks.md). Treat ordinary SPI GPIO
separately from process outputs. GPO lacks watchdog protection and GPI
lacks the process data consistency guarantee (52 p. 24, 53/54 p. 25).

## Documentation conflicts and errata

The following cross-checks concern the cited editions. Resolve discrepancies
with the manufacturer before releasing a board. Review [current product
documents](reference/README.md) for the actual silicon revision.

- **LAN9254 supply and IRQ.** DS00003663C table 2-1 pp. 2–3 assigns
  VDD33BIAS to **74** and IRQ to **57**. The prose on pp. 4 and 8 gives
  58 for VDD33BIAS, but that pin is RUNLED/E2PSIZE. Page 16 gives 44
  for IRQ while p. 39 agrees with the table. Compare DS00003422B
  figure 3-1 and table 3-1 pp. 12–15 with the
  [EV57N07A schematic, DS50003032B p. 34](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9254-DIGIO-Evaluation-Board-UG-50003032.pdf#page=34).
- **LAN9254 PHY B.** Table 3-1 on p. 15 duplicates pin 78. Figure 3-1,
  DS00003663C pp. 10, 12 and the same schematic agree on TXPB = 78 and
  TXNB = 79.
- **LAN9254 MII_LINK.** DS00003663C p. 31 names both 36 and 49 for
  MII_LINK. For three-port SPI, DS00003422B table 3-1 pp. 14–15 assigns
  MII_LINK to **62**, MII_LINKPOL to 36 and MII_RXCLK to 49. Verify all three nets.
- **LAN9253/54 LED polarity.** Figure 11-10 (53 p. 275, 54 p. 296)
  labels the inverse of the sampled pin level as the LEDPOL strap.
  Use table 3-11 pp. 28–32 for the physical level and HW_CFG note 4
  (53 p. 378, 54 p. 400) for the reset value. A high sample clears
  that LED's polarity bit (active low). A low sample sets it (active
  high). Read the current polarity and verify it against the circuit.
- **LAN9253 timing pins.** The digital I/O text in DS00003644B p. 30
  reverses SYNC0 and SYNC1. Its table 2-1 p. 2 and DS00003421B
  figure 3-1 and table 3-1 pp. 12–14 agree on SYNC0 **34** and SYNC1 **18**.
- **LAN9253/54 regulator capacitor.** DS00003644B p. 3 and DS00003663C
  p. 4 give a capacitance unit for ESR in one sentence. See the separate
  capacitance and resistance specifications in §4.1 of each data sheet.
- **LAN9254 OSCI.** [Microchip's Schmitt input correction, KB 000017898](https://support.microchip.com/s/article/KB-LAN9254-Schmitt-Trigger-Input-Mode-Errata)
  sets the high threshold minimum to VDD33 − 0.8 V (2.5 V at 3.3 V)
  for table 17-5 p. 408. Check the separate overdrive specifications.
  Seek confirmation for LAN9253 p. 386 before applying a similar correction.
- **LAN9253/54 signal quality.** Section 10.2.14 (53 pp. 199–202, 54
  pp. 220–223) refers generally to MMD 30. Its preparation sequence names
  PHY register 20 for PHY_TSTCNTL. MMD 30.20 is read-only peak error.
  Table 10-12 omits both test registers. Ask Microchip to confirm the
  following for each revision of both parts. Is PHY_TSTCNTL direct PHY
  register 20 on A and B? Which address space and register number select
  PHY_TSTWRITE for the 0x7200 write on each PHY? Which reset exits test mode?
  Require a declared address, never probe for it. Verify the answer
  before [bench 75](prompts/94_case-75-phy-capture.md).
  The chapter places capture in PHY_DCQ_CFG and restarts worst values
  on read. The [driver](architecture.md#signal-quality) follows the register
  descriptions (53 pp. 255–260, 54 pp. 276–281) and uses PHY_DCQ_CTL
  (30.21 bit 15) for both capture and the start of the next interval.
  Section 10.2.14.4 gives two peak MSE save intervals, 524,288 ns and
  1 ms (53 pp. 201–202, 54 pp. 222–223). Confirm the cadence before
  assigning a duration to a sample. The driver assumes neither interval.
- **Cable diagnostics.** Check [Microchip's LAN9253/54 update, KB 000014918](https://support.microchip.com/s/article/Updates-to-LAN9253-LAN9254-Documentation)
  before relying on cable fault or distance estimates. Characterize with
  the actual PCB, connector, cables and fault locations.

[Board schematics](reference/boards.md) · [Print lab sheet](reference/LAN925x-bring-up.pdf) · [Verification plan](verification.md)
