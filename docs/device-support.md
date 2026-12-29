# Selecting a controller

For a compact new two-port instrument evaluate **LAN9253**. The first
[driver verification path](decisions.md) is LAN9252 in compatibility mode.
It also suits existing SPI designs and fiber links. Choose LAN9254 when its
extra parallel pins solve a board constraint. See the [SPI probe matrix](host-probe.md)
for Microchip and Beckhoff SPI combinations. The optional parallel bus
supports [compatible](architecture.md#compatible-parallel-controller)
and [direct](architecture.md#direct-parallel-controller) addressing.
[EEPROM emulation](architecture.md#eeprom-emulation) has separate boot
requirements on LAN9253/54.

[Compatibility startup](architecture.md#compatibility-startup)
checks external EEPROM and SPI `0x80` observations on all three parts.
Optional [dual, quad and SQI commands](architecture.md#multi-lane-spi)
use a caller-supplied port on these three compatibility maps and
the two direct maps below. The board must support all selected widths.
On LAN9253/54, `LAN925X_ENABLE_DIRECT_SPI` adds
[offline planning](spi.md#direct-timing) and
[direct startup and passive reads](architecture.md#direct-startup)
at 10 to 12 MHz with external EEPROM. The same option enables
[User RAM](architecture.md#user-ram) and [direct RAM transfers](architecture.md#direct-ram-transfers)
across the 8 KiB map. [Grouped direct operations](architecture.md#grouped-direct-operations)
include stack spans, mapping, events, diagnostics, clocks, pins, IRQ,
timers, EEPROM, MII, PHY services, wake, power and reset. The same
service-specific build options apply to both SPI modes.
With [direct rate options](architecture.md#direct-rate-options), LAN9253/54
can also transfer a whole RAM span per command. With continuous clocks and
reset dummy counts, the single-lane FASTREAD limit is 14,754,098 Hz.
Check [multi-lane timing](spi.md#direct-lane-timing) separately. SETCFG, timed pauses or
WAIT_ACK extend the modeled range to 80 MHz subject to the board limit.
WAIT_ACK requires dedicated pin 10 and matching EEPROM settings.
Direct timing remains preliminary.

Compatibility startup opens [passive field reads](reference/register-catalog.md#passive-reads)
and enables [mapping operations](architecture.md#syncmanagers-and-fmmus),
[process RAM window planning](architecture.md#process-ram-windows),
[FIFO reads, writes and explicit recovery](architecture.md#compatibility-fifo-control),
[mailbox and process buffer handoff](architecture.md#buffer-handoff),
[host interrupt controls](architecture.md#host-interrupts),
[host timers](architecture.md#host-timers),
[GPIO and LED operations](architecture.md#gpio-and-leds),
[watchdog diagnostics](architecture.md#watchdog-diagnostics),
[clock observations](architecture.md#clock-observations),
[optional LAN9253/54 clock adjustments and separate bench-unverified SYNC start on all parts](architecture.md#clock-controls),
[SYNC pulses](architecture.md#sync-pulses),
[LATCH capture](architecture.md#latch-capture),
[external EEPROM reads](architecture.md#external-eeprom-read),
[optional EEPROM word writes and reloads](architecture.md#external-eeprom-maintenance),
[MII management](architecture.md#mii-management),
[PHY observations](architecture.md#phy-observations),
[passive diagnostics](architecture.md#passive-diagnostics),
[checked stack accesses](architecture.md#stack-access),
[User RAM](architecture.md#user-ram) and
[stepped resets](architecture.md#resets) on that same binding.
GPIO register values alone cannot verify pin routing. A product still needs
an explicit part, revision, board and EEPROM declaration.

## Hardware limits

The values describe silicon capabilities. A particular pin configuration, EEPROM
image and driver implement a subset. See the [primary source register](reference/README.md)
for DS00003614B, AN3621 and the individual data sheets.

| Resource | LAN9252 | LAN9253 | LAN9254 | Consequence |
| --- | --- | --- | --- | --- |
| Process RAM (DPRAM) | 4 KiB | 8 KiB | 8 KiB | Shared mailbox and cyclic buffers. Extra space can fit larger images. |
| SyncManagers (SM) | 4 | 8 | 8 | Each independent protected block uses one. Many channels can share a block. |
| Fieldbus memory management units (FMMU) | 3 | 8 | 8 | Map regions in the master's logical address space to local memory. |
| Built-in 100BASE-TX PHYs | 2 | 2 | 2 | Two copper connections without discrete Ethernet transceivers. |
| Optional MII port | 1 | 1 | 1 | For a third copper cable add an external PHY and magnetics. |
| 100BASE-FX | Yes | No | No | LAN9252 can drive a suitable external optical transceiver. |
| Distributed clock / primary SYNC or LATCH pins | 64-bit / 2 | 64-bit / 2 | 64-bit / 2 | One route can trigger conversion and another can capture a data-ready edge. |
| Microchip serial PDI | SPI, SQI | SPI, SQI | SPI, SQI | SPI data can use 1, 2 or 4 lanes by opcode. SQI uses four throughout. |
| Normal SPI READ / FASTREAD and WRITE ceilings | 30 / 80 MHz | 30 / 80 MHz | 30 / 80 MHz | These are serial clock limits. [Internal waits still apply](spi.md). |
| EtherCAT register and RAM path | Indirect | Indirect or direct | Indirect or direct | Direct mode removes FIFO setup for a contiguous transfer. |
| Beckhoff SPI PDI 0x05 | No | Yes | Yes | Separate framing from Microchip SPI. |
| Parallel 8/16-bit host bus | Multiplexed or indexed | Multiplexed or indexed | Also demultiplexed | LAN9254 can keep data and address wires separate. |
| Direct digital mode / GPIO with SPI | 16 / 16 | 16 / 16 | 32 / 16 | Digital mode and SPI-plus-GPIO are alternative configurations. |
| External configuration EEPROM | 1 Kbit–4 Mbit | Same | Same | 128 B–512 KiB device range. Match the size strap and actual image. |
| MCU can emulate the EEPROM | No | Yes | Yes | Saves the part if the MCU services startup and subsequent requests reliably. |
| Vendor non-digital-I/O cycle figure | 125 µs | 76.9 µs | 76.9 µs | Selection guide comparison only. Measure the complete path on the board. |
| Package options | QFN64 or TQFP64 | QFN64 | TQFP80 | Matching pin counts do not guarantee PCB interchangeability. |

**Size and access are separate checks.** The 8 KiB figure for LAN9253/54
comes from the resource registers and selection guide. The [compatibility
FIFO instructions disagree with the address registers](reference/registers.md#process-ram-limits).
By default, `0x80` FIFO access stops at `0x1FFF`. On LAN9253/54, testing
`0x2000–0x2FFF` requires both `LAN925X_ENABLE_UPPER_FIFO_WINDOW` and
`FifoWindow::ExtendedUnverified`. Aliasing remains unresolved. Direct
`0x82` access uses the full map and has separate timing limits.

**Example 1 — measurement node.** Assume eight channels sampled at 4 kS/s each,
packed into 24-bit values, one 1 ms bus cycle and four samples per channel per
cycle. Input and output directions below are from the master's perspective.
This is a traffic model. Prove the analog front end can produce those samples.

| Block | One image | Buffer count | Bytes |
| --- | ---: | ---: | ---: |
| SM0 configuration to node | 128 | 1 | 128 |
| SM1 configuration from node | 128 | 1 | 128 |
| SM2 cyclic commands | 16 | 3 | 48 |
| SM3 cyclic measurements and header | 8 × 4 × 3 + 16 = 112 | 3 | 336 |
| **Total** | | | **640** |

With the correct [buffer access sequence](reference/process-data.md),
triple buffering lets a reader take a complete image from one SM. Older
images can be skipped. Use sequence, sample time, count and a gap
indicator when each measurement matters. Two FMMUs can map commands and
measurements, a third can map mailbox availability. A fifth separately protected
block or fourth independent mapping exceeds the LAN9252's respective limit even
when RAM is free. Group compatible fields where their update semantics agree.

For a single 8-bit status use a two-byte process block, for example status
and sequence. The SyncManager length register describes length 1 as a
watchdog-only case. See DS00001909A
§12.14.60.2 and DS00003421B/DS00003422B §11.16.61.2. The budgeting helper
counts bytes even for hypothetical sizes. It does not activate a SyncManager.

**Example 2 — crossing the capacity limit.** Keep both 128-byte mailboxes and
16-byte command block. With no padding the RAM cost is `304 + 3 × inputBytes`.
A 1,264-byte input fills 4,096 bytes exactly. One extra byte costs three bytes,
bringing the total to 4,099. LAN9253 and LAN9254 fit that allocation. Their
arithmetic limit here is 2,629 input bytes. Under the initial `0x80`
policy any block above `0x1FFF` still cannot be transferred. Check configured addresses, gaps,
SyncManager rules, datagram packing, the master's frame plan and timing
separately. A large allocation may span multiple frames.

**Example 3 — I/O and branching.** Eight inputs plus eight outputs fit all
three chips in direct digital mode. Twenty-four inputs plus eight outputs
require LAN9254 in that mode. Direct I/O direction is assigned in pairs.
Provide suitable external industrial signal conditioning. A third cable uses
the MII pin configuration, which displaces other functions. The selection
guide's four-port expansion uses two controllers joined by MII.
Microchip's [six-port example, DS50003263A pp. 9–15](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/SupportingCollateral/6-Port-EtherCAT-Coupler-EVB-LAN9254-DIGIO-50003263.pdf#page=9)
uses four LAN9254 evaluation boards. Count the controllers, links between
them and externally usable ports separately.

**Example 4 — timing.** A design can test a 250 µs sampling period with four
samples per 1 ms exchange. Generate the sample schedule from the synchronized
clock or a locally disciplined timer. Test the master's supported synchronization
modes. A 100 µs cycle is below the LAN9252 guide figure and above the
LAN9253/54 figure. Even on the latter, a 46 µs serial write would consume
almost half that interval before any reads, waits or scheduling. The guide
figures alone do not qualify a cycle. An accurate SYNC pulse alone cannot
establish when a filtered ADC sample was taken. See [clock and signal
constraints](hardware.md) and [timestamp capture](reference/events-and-clocks.md).

## Alternatives outside the software profiles

SM and FMMU counts are in that order. PHY counts refer to integrated copper PHYs.
Every device in this table supports a 64-bit distributed clock.

| Controller | RAM, SM / FMMU | PHYs / max ports | Host option | Example and limit |
| --- | --- | --- | --- | --- |
| [LAN9255](https://www.microchip.com/en-us/product/LAN9255) | 8 KiB, 8 / 8 | 2 / 3 | SPI/SQI, parallel | Integrated Cortex-M4F can run the application. Assess its own firmware and board interconnects before adding a second MCU. |
| [ASIX AX58100](https://www.asix.com.tw/en/product/IndustrialEthernet/EtherCAT/AX58100) | 8 KiB + 1 KiB mirror, 8 / 8 | 2 / 3 | SPI mode 3 up to 30 MHz, parallel | Encoder or PWM node. MII competes for function pins. |
| [ASIX AX58101](https://www.asix.com.tw/en/product/IndustrialEthernet/EtherCAT/AX58101) | 8 KiB, 8 / 8 | 2 / 4 | SPI mode 3 up to 30 MHz, parallel | One upstream and three downstream cables require two external PHYs. The extra interfaces use most GPIO pins. |
| [ADI TMC8462A](https://www.analog.com/media/en/technical-documentation/data-sheets/TMC8462A_datasheet_rev1.1.pdf) | 16 KiB, 8 / 8 | 2 / 2 | SPI up to 30 MHz | Eight high-voltage lines for 24 V I/O. Review 100 mA per line and shared supply/ground limits, p. 193. BGA121. |
| [Beckhoff ET1100](https://www.beckhoff.com/en-en/products/i-o/ethercat-development-products/elxxxx-etxxxx-fbxxxx-hardware/et1100.html) | 8 KiB, 8 / 8 | 0 / 4 | SPI up to 20 MHz, parallel | Industrial development reference. Two copper connections require two external PHYs. BGA128. |
| [Beckhoff ET1150](https://www.beckhoff.com/en-en/products/i-o/ethercat-development-products/elxxxx-etxxxx-fbxxxx-hardware/et1150.html) | 15 KiB, 16 / 16 | 0 / 4 | Up to two PDIs, SPI up to eight lanes | Four sync and four latch signals for a timing module. Budget for external PHYs and verify production availability. |

[AX58100 v1.09](https://www.asix.com.tw/en/support/download/file/1915), pp. 15,
30–31 and 49, shows 8 KiB at 0x1000 and a function mirror at 0x3000–0x33FF.
Use 8 KiB for general-purpose sizing despite the 9 KB product headline.
[AX58101 v1.01](https://www.asix.com.tw/en/support/download/file/2048), pp. 31,
36 and 56, describes port multiplexing and host SPI. The 50 MHz ASIX peripheral
master rating is separate. See also [ET1100 table 68](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_et1100_datasheet_v2i1.pdf#page=83).
