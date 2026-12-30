# From an ESC memory budget to a cyclic exchange

This is a worked review of the [640-byte measurement example](../device-support.md).
It specifies neither a product identity nor a device profile. The public
[calculator](../architecture.md#current-api) counts memory. The application
and its stack must agree with the master's actual configuration.

## Label the directions first

Inputs and outputs below are named from the master's point of view.
RxPDO and TxPDO refer to the **SubDevice** receiving and transmitting
process data objects (PDOs). The addresses below are physical ESC bytes.
The master's logical addresses and a CoE object index are separate numbers.

| Block | Producer → consumer | SubDevice CoE example | ESC control direction bits 3–2 |
| --- | --- | --- | --- |
| SM0 mailbox | Master → stack | Request | `01` ECAT writes, PDI reads |
| SM1 mailbox | Stack → master | Response | `00` PDI writes, ECAT reads |
| SM2 cyclic outputs | Master → application | RxPDO assigned through `0x1C12` | `01` ECAT writes, PDI reads |
| SM3 cyclic inputs | Application → master | TxPDO assigned through `0x1C13` | `00` PDI writes, ECAT reads |

**Direction trap.** [ETG.2200 v3.2.3, PDF pp. 30–31](https://www.ethercat.org/download/documents/ETG2200_V3i2i3_G_R_EtherCATImplementationGuide.pdf#page=30)
tables 5–6 put TxPDO next to outputs and RxPDO next to inputs.
[The object dictionary discussion on p. 34](https://www.ethercat.org/download/documents/ETG2200_V3i2i3_G_R_EtherCATImplementationGuide.pdf#page=34)
uses the device perspective. Use the tables for buffer counts. Check the
producer, physical direction and an unmistakable test pattern on each side.
[Beckhoff's CoE example](https://infosys.beckhoff.com/content/1033/el6695/1317558667.html)
shows the assignments above. Fixed mappings and other profiles need their own checks.

## Place a concrete image

Assume a contiguous, aligned layout with no extra gaps. Ranges exclude
the end address. Configure each SyncManager with the start of its first
window and the **single** length. Reserve all physical copies when placing
the following block.

| Block | One accessible window | Length | Physical reservation | Bytes |
| --- | --- | ---: | --- | ---: |
| SM0 | `[0x1000, 0x1080)` | 128 | `[0x1000, 0x1080)` | 128 |
| SM1 | `[0x1080, 0x1100)` | 128 | `[0x1080, 0x1100)` | 128 |
| SM2 | `[0x1100, 0x1110)` | 16 | `[0x1100, 0x1130)` | 48 |
| SM3 | `[0x1130, 0x11A0)` | 112 | `[0x1130, 0x1280)` | 336 |

The physical total is `0x1280 - 0x1000 = 640`. The two cyclic payloads
total 128 bytes per exchange. Writing 336 bytes to publish one measurement
would overrun its accessible window. Hardware selects the backing buffer.
For another layout check internal word alignment, gaps, permitted ranges,
overlap and placement of *every* copy. Include any per-copy padding in the
image size. Count each gap between reservations once.

A fieldbus memory management unit (FMMU) maps a logical region to a physical
region. This example uses one for cyclic outputs, one for cyclic inputs
and optionally one for mailbox status. An additional independent mapping
can exceed LAN9252's three FMMUs even with thousands of RAM bytes free.
Likewise, four used SyncManagers leave no fifth protected block on that chip.
Splitting a PDO field into several objects does not automatically require
more managers. Group fields that can share direction and update timing.

### Cross-check the silicon

Read the three resource bytes starting at `0x0004` after
[profile validation](registers.md#address-spaces-and-readiness). Each FMMU
has a 16-byte block at `0x0600 + 16 × n`. Each manager has an 8-byte block
at `0x0800 + 8 × n`. Use the reported count and declared model before
calculating any offset.

| Pinned data sheet | Counts at 0x0004–6 in hexadecimal | FMMU and SyncManager sections |
| --- | --- | --- |
| [LAN9252 DS00001909A](README.md) p. 228 | `03 04 04` | §§12.14.59–60 |
| [LAN9253 DS00003421B](README.md) p. 298 | `08 08 08` | §§11.16.60–61, pp. 339–347 |
| [LAN9254 DS00003422B](README.md) p. 319 | `08 08 08` | §§11.16.60–61, pp. 361–369 |

On both newer parts the FMMU and SyncManager section titles still say
`[2:0]` and `[3:0]`. The resource registers, text and base tables 11-19
and 11-20 describe eight each. Keep the eight-unit model and reject
unexpected readback. A separate [FIFO limit conflict](registers.md#process-ram-limits)
affects transfers above `0x1FFF`.

## Open and close a buffer exactly once

[Beckhoff ESC technology §§8–8.5](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_esc_datasheet_sec1_technology_v2.5.pdf#page=70)
describes the ordinary transfer sequence and optional variants. Match
the exact ESC, PDI and manager settings before relying on any variant.

1. For a normal protected buffer start at its configured first byte. Finish
   at its last byte. Preserve that order through every [FIFO or direct
   transaction](../spi.md). Extra dummy lanes on a serial link must never
   become adjacent buffer accesses. Do not assume the optional acknowledge
   by write procedure applies.
2. In buffered mode a reader can get the last complete producer image
   while the producer updates another. Intermediate images may be skipped.
   The protection covers one manager. It cannot make two independent
   managers or a separately changing MCU array atomic.
3. In mailbox mode producer and consumer alternate access to one buffer.
   Leave lengths, full/empty handling, retransmission and repeat requests
   to the stack. A one-byte SM is a special watchdog case in the Microchip
   length fields. Use at least two bytes when testing buffered handoff.
4. A compatibility FIFO read may open the buffer at command launch.
   The data sheets specify a 16-DWORD FIFO and the first valid byte lane
   (52 pp. 210–211, 53 p. 279, 54 p. 300). They give no guarantee of an
   immediate fill. Before the host pops a word, at most
   `64 - (startAddress & 3)` payload bytes fit. For example, 64 bytes fit
   at `0x1000` and 63 at `0x1001`. If the whole image fits, the
   [driver](../../src/PramEngine.cpp) treats release before the first pop
   as possible. [Case 69](../prompts/94_case-69-manager-capture.md) checks that
   timing with an independent peer.
5. After a short operation preserve possible effects, including an opened
   buffer, cleared [notification](events-and-clocks.md) or accepted last byte.
   Reject partial input to the application. Resolve the manager state with
   its stack owner before another command. An aborted FIFO cannot retract
   a completed process image.

**Boundary test.** On SM3 the final data byte is `0x119F`. Simulate failures
before the first access, after the first byte, one byte before the end and
after a possibly successful last write. Compare host progress, ESC state and
the next network image independently. Also test a producer faster than the
bus, a stalled producer and a configuration change between chunks.

## Reconcile four descriptions of the device

| Evidence to retain with the consuming firmware | Compare before enabling outputs |
| --- | --- |
| SII (SubDevice Information Interface) image and readback | Startup settings, PDI, vendor ID, product code, revision, serial policy and mailbox offsets. Preserve the full image and a digest. |
| ESI (EtherCAT SubDevice Information) XML selected by the master | Identity match, supported mailbox protocols, SM defaults, PDO bit lengths, allowed configuration and synchronization modes. |
| Application stack and object dictionary | Implemented objects, subindices, types, scaling, permissions, fixed or changeable assignments, padding and actual transfer sizes. |
| Generated master configuration and live register values | SM enable, direction, mode and length, FMMU logical and physical spans, watchdog values, DC settings and expected working counters. |

See [ETG.2200 pp. 14–21, 28–34 and 37–46](https://www.ethercat.org/download/documents/ETG2200_V3i2i3_G_R_EtherCATImplementationGuide.pdf#page=20),
[AN1920 and AN4311](README.md#application-notes) and the [board guide](../hardware.md).
Reading the correct chip ID cannot validate product identity or the device's
application data. Never adopt an evaluation board's vendor or product identity.

## What a master test can prove

For a mailbox-equipped instrument use the [EtherCAT state machine](https://infosys.beckhoff.com/content/1033/el2535/1036980875.html)
to organize captures. Check the application's real output behavior in every
state. A state label alone gives no safety guarantee.

- **Init → Pre-Op.** Verify SII, identity, mailbox setup and one known
  read. Exercise an invalid request and verify its response.
- **Pre-Op → Safe-Op.** Check actual mapping, clock setup and input bytes
  against an independent pattern. Reject a mismatched length or unsupported
  setting and retain the AL status code.
- **Safe-Op → Op.** Require valid initial output data, then track command
  sequence, measurement sequence, acquisition time and delivery gaps. Keep
  firmware update and optional Bootstrap handling outside cyclic operation.
- **Loss and recovery.** Change one fault at a time. Stop acquisition with
  the bus running, interrupt the link, expire a watchdog and reset the ESC.
  Require a new valid generation before accepting another command.

[Beckhoff section I §2.4, table 5](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_esc_datasheet_sec1_technology_v2.5.pdf#page=30)
assigns +1 for a successful read or write command. For a logical read-write
datagram a participating controller can contribute +1 for reading and +2
for writing. Derive the expected working counter per datagram from the
actual mapping. Even one successfully addressed bit can contribute. A
matching count cannot prove full data coverage, fresh acquisition or command
execution. Compare bytes and application timestamps as independent evidence.
See the [master implementations](implementations.md) and [qualification plan](../verification.md).
