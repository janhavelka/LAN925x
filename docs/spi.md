# MCU interface and SPI limits

Design notes for the driver stages. These are engineering test vectors derived
from the specifications. They have not been captured on a board. See the
[reference index](reference/README.md) for all cited editions.

## Choose a host interface before issuing traffic

The PDI is the local process data interface between the MCU and the EtherCAT
controller. Order code, straps, loaded configuration and controller reset state
matter. The application declares the expected part and mode. Never probe an
unfamiliar board by writing alternate mode selections.

| PDI selection | Parts | Meaning |
| --- | --- | --- |
| 0x80 | 52, 53, 54 | Microchip SPI access through the original system register map. |
| 0x82 | 53, 54 | Direct EtherCAT register and process RAM addressing. System registers move. |
| 0x05 | 53, 54 | Beckhoff-style SPI. Requires a separate protocol implementation. |
| 0x04 | 52, 53, 54 | Direct digital I/O. Outside the SPI driver. |

AN3621 table 7 also lists parallel modes. A common map does not make command
frames identical. Apply each part's instruction tables, including on 0x80.

## Cold start and register spaces

For the initial external-EEPROM profile, verify the host interface before the
device ID. Use a single absolute deadline across all polling and transfers.

| Step | SPI 0x80 address | SPI 0x82 address | Acceptance |
| --- | --- | --- | --- |
| 1. BYTE_TEST | 0x0064 | 0x3064 | 32-bit value 0x87654321. SPI payload bytes 21 43 65 87 in hex. |
| 2. HW_CFG | 0x0074 | 0x3074 | READY bit 27 is set. Other bits have independent meanings. |
| 3. ID_REV | 0x0050 | 0x3050 | Bits 31–16 match 0x9252, 0x9253 or 0x9254. Save the low 16-bit revision. |
| 4. ESC capability bytes | Indirect | 0x0004–0x0006 | Compare FMMU count, SM count and RAM size with the expected part. |

After initialization or wake, the SPI interface waits for a rising CS edge.
Allow for an ignored first transaction. Use one register read per CS assertion
when polling BYTE_TEST (52 §10.2.1.1 and 53/54 §9.2.1.1).
Before READY, limit this probe to steps 1–2. Do not write, access the core, or
accept a READY bit from an all-ones floating bus. Validate the part, selected PDI,
EEPROM load and revision policy before permitting process data. Loss of readiness
invalidates cached state. An MCU-emulated EEPROM needs its own startup procedure.

For the first standard READ of BYTE_TEST with default zero dummy bytes, test
these full-duplex MOSI vectors. Assert CS for the complete seven bytes and
ignore the first three received bytes. Validate against a logic analyzer trace
including CS setup, hold and the last transmitted byte.

| Model / PDI | MOSI bytes, hex |
| --- | --- |
| 52 / 0x80 | 03 00 64 00 00 00 00 |
| 53 or 54 / 0x80 | 03 00 64 00 00 00 FF |
| 53 or 54 / 0x82 | 03 30 64 00 00 00 FF |

Sources are DS00001909A §§5, 6, 10 and BYTE_TEST, HW_CFG and ID_REV fields,
DS00003421B and DS00003422B §§5, 6, 9 and system register definitions.
Host byte addresses, internal ESC addresses and EtherCAT logical addresses
are separate. In particular 0x0064 on a direct map is inside the ESC.

## Instructions

| Microchip operation | LAN9252 | LAN9253 and LAN9254 |
| --- | --- | --- |
| SPI READ 0x03 | Up to 30 MHz, two address bytes. | Up to 30 MHz. During data output drive SI low on earlier bytes and high for the final byte. |
| SPI FASTREAD 0x0B | Up to 80 MHz, two address bytes, one dummy byte. | Up to 80 MHz. After address send one or two length bytes, then configured dummy bytes. |
| SPI WRITE 0x02 | Up to 80 MHz with two address bytes. | Up to 80 MHz. Honor configured dummy cycles and prior-write completion. |
| SQI | Four lanes, fast read uses three dummy bytes. | Four lanes, configured length and dummy timing. |

SPI also supports opcodes with dual or quad data phases. For example, 1-1-4
sends command and address serially then transfers four data bits per clock.
SQI uses 4-4-4. Standard READ is unavailable in SQI. For the newer parts a FASTREAD length
of 127 encodes as 7F and 128 as 80 01. The first byte contains the low seven
bits and a continuation bit. Length excludes dummy bytes. The encoding stops
at 16,383, while the actual RAM window and transaction constraints can be
smaller. Use increment addressing only for a legal contiguous region.

For Microchip SPI, keep CS inactive at least 50 ns between commands and check
the 5 ns setup and hold minima plus data timing and board delay. Check §5.2
register-to-register access restrictions independently. At 80 MHz the clock
period is just 12.5 ns. A valid part rating cannot qualify the MCU, cable,
routing, driver or DMA path.

## Indirect access on 0x80

| Host address | Role |
| --- | --- |
| 0x0300 / 0x0304 | ESC control and status register (CSR) data / command |
| 0x0308 / 0x030C | Process RAM read address and length / command and availability |
| 0x0310 / 0x0314 | Process RAM write address and length / command and space |
| 0x0000 / 0x0020 | Read FIFO / write FIFO bases |

Check width, alignment, register side effects and busy state. A process RAM
transfer starts with byte address and byte count. Both FIFOs hold 16 DWORDs
(64 bytes). An aligned 96-byte image needs 24 DWORDs. With 16 credits first,
transfer 16, then read the live count again before the final eight. Counts may
be smaller. A base port has seven additional aliases. Do not run a linear
increment past those aliases into another register. Use a supported fixed
address burst or split it correctly. Keep the requested byte count separate
from whole words clocked for partial edges. Wait for documented completion
before publishing. On timeout, report any possible write effect and perform
bounded recovery before accepting a new operation.

## Direct access on 0x82

LAN9253/54 expose 0x0000–0x0FFF for ESC registers and 0x1000–0x2FFF for
process RAM. Their indirect transport registers no longer apply. LAN9252
has only 0x1000–0x1FFF of internal process RAM, reached through its FIFO.

For direct core transfers, use correctly wired WAIT_ACK or the worst-case
delays for each phase. In §9.3.2.3 the vendor marks timing values preliminary.
For example, the specified intervals include 370 ns for a READ byte, 610 ns
between fast-read DWORDs and 490 ns between full writes in DWORD buffering
mode. At 80 MHz a 32-bit single-lane transfer takes 400 ns, so back-to-back
words alone cannot satisfy the latter two intervals. Include the first read,
last partial word and outstanding write before another transaction. Recheck
the exact waveform for every supported clock and dummy configuration.

A 96-byte single-lane payload at 20 MHz consumes 38.4 µs. A direct, aligned
write with three command/address bytes and zero dummy bytes occupies 39.6 µs
of clocks. A 112-byte image takes 46.0 µs with the same header. Add bus
arbitration, CS intervals, waits, software, final completion and other traffic
before comparing with a 250 µs or 1 ms deadline.

Detailed evidence comes from DS00001909A pp. 102–119 and 210–213,
DS00003421B pp. 141–178 and 279–280, DS00003422B pp. 162–199 and §11,
and AN3621 tables 1 and 7.
