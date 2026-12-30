# LAN925x register access reference

Use this with the [SPI framing and timing guide](../spi.md). The tables
describe silicon. The access restrictions and expected bytes below guide
the [register catalog](register-catalog.md), [host probe](../host-probe.md)
and [core access](../architecture.md#private-core-reads). There are no measured transactions here.

Page numbers refer to Microchip's [LAN9252 DS00001909A](https://ww1.microchip.com/downloads/en/DeviceDoc/00001909A.pdf),
[LAN9253 DS00003421B](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9253-Data-Sheet-DS00003421.pdf)
and [LAN9254 DS00003422B](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9254-Data-Sheet-DS00003422.pdf).
The [source index](README.md) pins the editions. Verify the fitted revision
and errata before enabling a profile.

## Address spaces and readiness

Every offset is a **byte** address. In PDI `0x80` the host addresses system
registers and FIFO ports. The EtherCAT core has a second address space
behind them. On LAN9253/54 in `0x82` the core occupies `0x0000–0x0FFF` and
process RAM occupies `0x1000–0x2FFF` on the host bus. Only listed system
registers are available in the upper window. The indirect ports disappear.
For example, `0x030C` changes from a FIFO command to a core error counter.
Never apply a blanket offset to a register list. EtherCAT logical addresses
belong to the network mapping.

| Host register | 0x80 | 0x82 | Access rule |
| --- | --- | --- | --- |
| BYTE_TEST | `0x0064` | `0x3064` | Poll for `0x87654321` after reset or wake. |
| HW_CFG | `0x0074` | `0x3074` | Read READY with mask `0x08000000`. Reject all ones. |
| ID_REV | `0x0050` | `0x3050` | Compare high half with the declared chip. Check the low half against the revision policy. |
| IRQ_CFG / INT_STS / INT_EN | `0x0054`, `0x0058`, `0x005C` | `0x3054`, `0x3058`, `0x305C` | Use field-specific acknowledgement. |
| RESET_CTL | `0x01F8` | `0x31F8` | Self-clearing reset requests. Keep out of discovery. |

Use [the host probe](../spi.md#cold-start-and-register-spaces) first. Then
use only the approved core reads needed to confirm this reset generation.

| Core field | Offset | Check |
| --- | --- | --- |
| PDI Control | `0x0140` | Compare the byte with the declared PDI. |
| ESC DL Status | `0x0110–0x0111` | Bit 0 must be set for process RAM access. It indicates EEPROM load and PDI operation. Bit 1 is watchdog status. |
| FMMUs, SyncManagers, RAM size in KiB | `0x0004–0x0006` | Expect `03 04 04` for LAN9252 and `08 08 08` for LAN9253/54. These cannot distinguish 53 from 54. |
| Microchip SPI PDI Configuration on 53/54 | `0x0150` | Compare bit 2 for event output and bits 1–0 for WAIT_ACK with the board declaration. |

An operational PDI does not establish a correct product image, valid
SyncManager assignments or the Operational application state. Verify these
in the stack and firmware. Reject stale or inconsistent observations.

| Source | LAN9252 | LAN9253 | LAN9254 |
| --- | --- | --- | --- |
| System map, table 5-1 | p. 34 | p. 42 | p. 42 |
| Core map and indirect ports | §§12.11, 12.13 pp. 208–209, 214 | §§11.13, 11.15 pp. 277, 281, 284 | §§11.13, 11.15 pp. 298, 302, 305 |
| ID, byte test, readiness | §16.1 pp. 302–304 | §15.1 pp. 376–377 | §15.1 pp. 398–399 |
| PDI Control and configuration | §12.14.24 p. 242 | §§11.16.25, 29 pp. 311, 314–315 | §§11.16.25, 29 pp. 332, 335–336 |
| DL Status and AL Control | §§12.14.19–20 pp. 238–239 | §§11.16.19–20 pp. 307–308 | §§11.16.19–20 pp. 328–329 |
| Resource bytes | §§12.14.4–6 p. 228 | §§11.16.4–6 p. 298 | §§11.16.4–6 p. 319 |

## Identify the silicon and the loaded image

These are separate comparisons for a declared profile. No low-half
`ID_REV` value has been qualified on a board. In `0x80` the core checks
need CSR commands, so keep them out of the initial read-only host probe.

| Observation | LAN9252 | LAN9253 | LAN9254 |
| --- | --- | --- | --- |
| Host `ID_REV` high 16 bits | `0x9252` | `0x9253` | `0x9254` |
| Core Type, Revision, Build bytes `0x0000–0x0003` in address order | `C0 02 00 00` | `C0 03 00 00` | `C0 03 00 00` |
| Core Product ID bits 47–32 at `0x0E04–0x0E05` | Low byte contains strap fields | Strap fields including clock and emulation | Strap fields including clock and emulation |
| Source pages for Type, Product ID and host ID | 227, 292, 302 | 297, 363, 376 | 318, 385, 398 |

Type, Revision and Build in that table are documented **ESC core** defaults.
Two chips share them. Host `ID_REV[15:0]` gives a design revision. The
64-bit core Product ID at `0x0E00` combines silicon revision in bits 15–0,
part number in bits 31–16 and sampled straps above. Compare its strap
fields with the board declaration using note 40 on 52 or note 44 on 53/54.
Never compare the full value against a board-independent constant.
Declare the silicon revision here and the `ID_REV` revision separately.
No data sheet says that the two values are equal.
Microchip's controller Vendor ID `0x000004D8` at `0x0E08` is separate
from the finished device identity in [SII and ESI](process-data.md).

### Product ID strap fields

Bits of the 16-bit value at `0x0E04`, from the notes on 52 p. 292, 53
p. 363 and 54 p. 385. Require chip mode, EEPROM size and the emulation
straps. Report the rest.

| Part | Bits, high to low |
| --- | --- |
| 52 | 15–6 zero, 5 MII link polarity, 4–3 TX shift, 2 EEPROM size, 1–0 chip mode |
| 53/54 | 15 zero, 14 XTAL_MODE, 13 CLK_25_EN, 12 100FD_B, 11 MII link polarity, 10–9 TX shift, 8 100FD_A, 7–5 EE_EMUL2–0, 4 ALELO_POL, 3 EEPROM size, 2 set unless EE_EMUL2 and EE_EMUL1 are both high, 1–0 chip mode |

### External EEPROM status

Read the core **16-bit** Control/Status at `0x0502`. Preserve the word and
the current DL Status with any failure. The following masks are diagnostic
reads for an external EEPROM design. Keep provisioning and emulation
commands in their own controlled workflows.

| Mask | Meaning when set | Review action |
| --- | --- | --- |
| `0x8000` | EEPROM interface busy | Bound the wait and retain the outstanding command bits 10–8. |
| `0x4000`, `0x2000` | Missing write enable, missing acknowledgement or invalid command | Describes the last command, which may have come from a master. Report it at startup without failing. Capture it before a new command clears it. |
| `0x1000` | Device information unavailable | Loading may still be in progress or may have failed. Keep the image path closed. |
| `0x0800` | ESC configuration checksum error | Reject the configuration and verify the programmed bytes independently. |
| `0x0080` | Two EEPROM address bytes | Match E2PSIZE and the installed memory. Clear selects one address byte. |
| `0x0040` | Eight supported EEPROM data bytes | The documented default is four on 52 and eight on 53/54. This field does not give the EEPROM capacity. |
| `0x0020` | EEPROM emulation | Reject for an external EEPROM profile. On 53/54 check the sampled emulation straps. |

See 52 pp. 260–263, 53 pp. 331–334 and 54 pp. 353–356. The ownership
registers at `0x0500` and `0x0501` matter for changing the image.
Writing a command can clear errors or acknowledge an emulation request.
Treat a clear loading bit and DL Status bit 0 as necessary checks. Verify
the [expected PDI, configuration and checksum](../hardware.md#eeprom-and-initial-configuration)
as well. Test busy that never ends, checksum failure and a valid image
for the wrong model independently.

For [one PDI read](../architecture.md#external-eeprom-read), leave
`0500` to the network. The notes grant PDI control when either owner
bit is set. Writing `0501` requires `0500[0]` set with force bit 1
clear (52 note 19, 53/54 note 22). Require both owner bits for use.
LAN9252 labels the access bit as no change/reset. The model uses
take on one and release on zero as on LAN9253/54, with readback.

The command field gives conditional PDI write access. The associated
notes describe acknowledging emulated requests while busy (52 note 21,
53/54 note 24). The default read path follows the assignment notes and
writes only `0100h` to the idle control word for READ. It never writes
an error clear. A pending acknowledgement error can inhibit a command
(52 note 22, 53/54 note 25). Treat claim semantics, acceptance and
observable READ busy time as unverified until
[bench 72](../prompts/94_case-72-services-capture.md).

On all three parts [optional maintenance](../architecture.md#external-eeprom-maintenance)
uses `0200h` for WRITE and `0400h` for RELOAD. Command `011` is reserved.
Bit 0 of `0502` is read-only to the PDI. ECAT write enable expires at
the next frame start (52 note 24, 53/54 note 28), including between
the last observation and WRITE. The driver never sets it or echoes
error bits. Only `0508–0509` accept write data. Higher bytes are read-only
through `050B` on 52 and `050F` on 53/54. Check acceptance, enable lifetime
and the effects of manual reload under [bench 76](../prompts/94_case-76-eeprom-capture.md).

### Offline read order

For SPI with external EEPROM, the [offline recipe](../architecture.md#offline-startup-recipe)
accepts these ESC observations in order after host identification.
Use `EscCsr` for compatibility and `EscDirect` for [direct Microchip](../architecture.md#direct-startup)
or [Beckhoff SPI](../architecture.md#beckhoff-spi). All are readable
through the PDI. Each offset denotes a separate read. The PDI read of DL
Status does not consume the network's DL Status event. The EEPROM command
and acknowledgement bits are observed without a write.

| ESC offsets | Bytes each | Required comparison |
| --- | ---: | --- |
| `0140` | 1 | PDI Control exactly `80`, `82` or `05` as declared. Keep the part-specific name on a mismatch. |
| `0141` | 1 | Always read. Report device emulation in bit 0, which controls AL Status handling. |
| `0150` on 53/54 only | 1 | For Microchip SPI compare bits 2–0 for event enable and WAIT_ACK settings. For Beckhoff SPI compare bits 5–4 and 1–0 for sampling, CS polarity and mode. |
| `0110`, `0502` | 2 | Take a fresh pair each poll. Once idle, require DL bit 0 and compare EEPROM mask `98A0` with `0000` or `0080` for one or two address bytes. |
| `0000`, `0001` | 1 | Type `C0`, Revision `02` on 52 or `03` on 53/54. |
| `0002` | 2 | Build `0000`. |
| `0004`, `0005`, `0006` | 1 | Exact FMMU, SyncManager and RAM bytes from the resource table above. |
| `0E00`, `0E04` | 2 | Exact silicon revision, then sampled straps with mask `0007` on 52 or `00EB` on 53/54. |

Busy on the final allowed poll yields `BusyLimit`. Earlier busy samples
defer the pair's checks. An idle fault ends the recipe immediately, even
with polls remaining. The result retains both status words, including
historical command errors. The maximum number of observations is 10 on
52 or 11 on 53/54 plus twice the nonzero poll limit.

On 53/54 the shared RUNLED pin supplies E2PSIZE and EE_EMUL0. One address
byte selects `110`, two select `111` for EE_EMUL. Bit 2 of the strap word
is derived from two of those inputs, so it travels with the reported word
without a separate comparison. See 52 pp. 26, 243, 245–246, 296 and 53/54
pp. 26–29, plus 53 pp. 312, 368–369 and 54 pp. 333, 390–392.

## Reset scopes

Table 6-1 and §6.2 (52 pp. 38–42, 53/54 pp. 46–50) give these effects.
For the RST# pulse see §6.2.1.3 and the ESC Reset PDI sequence
(52 pp. 40 and 235, 53 pp. 48 and 304, 54 pp. 48 and 325).

| Reset | Command | Resets | Straps and EEPROM |
| --- | --- | --- | --- |
| EtherCAT system reset | `52`, `45`, `53` as three byte writes to core `0x0041` | Whole chip, like the RST# pin. Drives RST# low for at least 80 ms. | Both reloaded, except the clock straps XTAL_MODE and CLK_25_EN on 53/54 |
| Digital reset | RESET_CTL bit 0 | EtherCAT core, host interface, system registers, timers and power management. PHYs keep running. | EEPROM only |
| EtherCAT core reset | RESET_CTL bit 6 | Core, its registers and the CSR and process RAM access logic | EEPROM only |
| PHY A or B reset | RESET_CTL bit 1 or 2 | That PHY including its NASR bits | Neither |
| PHY soft reset | PHY Basic Control bit 15 | That PHY except its NASR bits | Neither |

`0x0040` is the network's copy of the system reset and read-only for the
PDI. The third key resets the host interface. Omit the final CSR completion
poll and allow at least 80 ms after the final launch before recovery
traffic. Never replay a key on a lost reply. After BYTE_TEST and READY
recover, advance the generation and repeat startup validation.
A PHY reset ends when its bit clears, after
about 102 µs. The 53/54 table omits the core reset column. The text and
RESET_CTL describe it on all parts. See [stepped resets](../architecture.md#resets)
for the admission checks, host recovery sequence and poll limits.

Wake-on-LAN retention after a PHY reset is disputed. On pp. 179/242/263
the PHY_WUCSR description says the settings survive until power or pin
reset, while note 17 on LAN9252 and note 18 on LAN9253/54 say RESET_CTL
resets NASR bits. Treat the settings as unknown and verify them before
use. [Case 77](../prompts/94_case-77-wake-capture.md) covers physical verification.

## Indirect core registers

Use a single owner from idle check through completion. In `0x80` the
host always exchanges a full little-endian DWORD at `ECAT_CSR_DATA`
(`0x0300`) or `ECAT_CSR_CMD` (`0x0304`). The **core** access size is smaller
when requested. Select the register and allowed direction before encoding.

1. Require CMD bit 31 clear before changing either register. A prior
   operation may still own both. For a write, stage the value in the low
   bits of DATA first.
2. Write CMD once. Set bit 31 to start, bit 30 for a read, bits 18–16 to
   the byte width and bits 15–0 to the core address. Use zero for reserved
   bits. A byte fits any offset, a pair requires an even offset and a DWORD
   requires a multiple of four. Alignment alone cannot authorize an access.
3. Respect [readback timing](../spi.md#pin-and-register-timing) and poll
   CMD until bit 31 clears, with a finite poll count and the original
   deadline. Only then take the low requested bytes from DATA for a read.
   The remaining bytes can change too. An ambiguous timeout leaves the
   command unresolved.

**Worked read.** For PDI Control, the command word is `0xC0010140`.
With standard single-lane READ, zero dummy bytes and one successful
completion poll, expect these MOSI frames, one CS assertion per row.

| Action | LAN9252 | LAN9253/54 |
| --- | --- | --- |
| Check idle | `03 03 04 00 00 00 00` | `03 03 04 00 00 00 FF` |
| Request one byte | `02 03 04 40 01 01 C0` | `02 03 04 40 01 01 C0` |
| Check completion | `03 03 04 00 00 00 00` | `03 03 04 00 00 00 FF` |
| Read DATA | `03 03 00 00 00 00 00` | `03 03 00 00 00 00 FF` |

Check the first DATA payload byte for `80`. For DL Status use `0xC0020110`.
For the resource bytes use `0xC0020004` and `0xC0010006` in separate
operations. Reject width 3.
For a **simulated write** of `0x1234` to an assigned user RAM pair at
`0x0F82`, the two write frames are `02 03 00 34 12 00 00` then
`02 03 04 82 0F 02 80`. Supply the same idle and completion checks.

See DS00001909A pp. 209–210, 217–218, 293, DS00003421B pp. 277–278,
287–288, 364 and DS00003422B pp. 298–299, 308–309, 386. The width tables
are 12-14 on 52 and 11-17 on 53/54.

## Process RAM limits

**LAN9252** has `0x1000–0x1FFF` (DS00001909A pp. 211–212, 219, 221,
294). For **LAN9253 and LAN9254**, each data sheet gives conflicting
limits for the compatibility FIFO.

| Evidence | LAN9253 | LAN9254 | Limit shown |
| --- | --- | --- | --- |
| FIFO read and write procedure notes, §§11.13.1.3–4 | pp. 279–280 | pp. 300–301 | `0x1FFF` |
| FIFO address and length registers, §§11.15.5, 7 | pp. 289, 291 | pp. 310, 312 | `0x2FFF` |
| Direct map, §11.13.2 | p. 281 | p. 302 | `0x2FFF` |
| Process data RAM, §11.16.102 | p. 365 | p. 387 | Header gives 8 KiB through `0x2FFF`. The field description says 4 KiB. |

The resource byte and DS00003614B p. 2 support the [8 KiB capacity
model](../device-support.md). For initial `0x80` testing, restrict transfers
to the common lower window. Leave upper-window FIFO access unverified
pending revision-specific clarification and independent boundary evidence.
An authorized fixture should detect aliasing by checking distinct guarded
locations on both sides of `0x2000`. Keep direct-mode evidence separate.
[Direct transfers](../architecture.md#direct-ram-transfers) use the
`0x3000` exclusive limit from the mapping sections and resource bytes.
No indirect access follows from that choice.

**Range check.** Select an exclusive limit for the verified path first.
Reject zero length for a wire request, addresses below `0x1000` or at or
above the limit, then lengths larger than `limit - address`. Only then
form an end address or narrow fields. Check that the entire request is in
one permitted region. At limit `0x2000`, one byte at `0x1FFF` fits the
window and two do not. At limit `0x3000` the same test starts at `0x2FFF`.

## Indirect FIFO transfers

The following pairs are host addresses for `0x80`. Each port spans eight
addresses four bytes apart, the base plus seven aliases. Each FIFO holds **16 DWORDs**.

| Host operation | Address and length | Command and status | FIFO ports |
| --- | --- | --- | --- |
| Read process RAM | `0x0308` | `0x030C` | `0x0000–0x001C` |
| Write process RAM | `0x0310` | `0x0314` | `0x0020–0x003C` |

1. Require an idle engine. Write byte count in bits 31–16 and starting
   byte address in bits 15–0. Issue `0x80000000` to start. Save the original
   request separately. Hardware advances the address and reduces the count
   as data moves between the core and FIFO.
2. With the command active, wait for availability bit 0 and extract
   `(status >> 8) & 0x1F`.
   It counts readable words or writable slots, including partial edges.
   For example, `0x80001001` permits 16, `0x80000101` permits one.
   Recheck after using the count. Bound zero progress and reject impossible
   counts above 16. A write FIFO can show free space while idle. Treat
   loss of busy with words outstanding as an interrupted transfer.
3. Transfer complete DWORDs. For a validated nonempty range the count is
   `((address & 3) + length + 3) / 4` with integer division. Skip the first
   `address & 3` lanes and any unused tail on reads. Supply deterministic
   filler for unused write lanes. Keep logical byte count separate.
4. Require busy bit 31 to clear. For reads this follows the final FIFO
   drain. For writes it follows the final transfer into the core. Sending
   the last word to the FIFO alone cannot establish completion.

**Unaligned example.** Five bytes `AA BB CC DD EE` at `0x1001` use two
words. With zero write dummies, send `02 03 10 01 10 05 00` and
`02 03 14 00 00 00 80` as separate commands. After checking at least two
write credits, a fixed-address write is `02 00 20 00 AA BB CC DD EE 00 00`.
On a corresponding read accept only lanes 1–3 then 0–1. At `0x1003` a
two-byte request also spans two words.

On failure, preserve known progress and uncertainty about FIFO consumption
and core writes. Bit 30 of the relevant PRAM command requests abort. It
self-clears and resets the FIFO, busy and status for that direction. Recheck
idle under a recovery bound. Abort cannot undo prior core effects. If status
remains uncertain, block new work and return control to the reset owner.

See DS00001909A §§12.11.3–4, 12.13 pp. 210–216, 219–222,
DS00003421B §§11.13.1.3–4, 11.15 pp. 279–281, 284–286, 289–292 and
DS00003422B corresponding pp. 300–302, 305–307, 310–313.

## Side effects and diagnostics

- **A read can consume data.** On 52 a FIFO or clear-on-read field can
  advance as shifting starts, even if CS rises early (§10.2.4 p. 106).
  On 53/54 avoid prefetch past the end with correct read termination
  (§§9.2.5, 9.3.1.1 pp. 151–152, 166 and 172–173, 187 respectively).
  For AL Control at `0x0120–0x0121`, reading either byte from the PDI can
  acknowledge a state request. Keep it out of discovery and register dumps.
- **Status has different clearing rules.** Host INT_STS bit 30 is a
  write-one-to-clear ready event. Bit 0 reflects the EtherCAT interrupt
  source and is read-only. Use HW_CFG bit 27 for current readiness. See
  52 pp. 56, 59–60 and 53/54 pp. 62–63, 66. RESET_CTL bits 6, 2, 1, 0
  target the ESC, PHY B, PHY A and digital logic respectively (§6.2.3.1,
  52 p. 42, 53/54 p. 50). Never replay a timed-out reset by default.
- **Core PDI error diagnostics** are read-only from the PDI. Counter
  `0x030D` saturates at `0xFF`. On 52 the SPI code at `0x030E` is reserved.
  On 53/54 a later error replaces the code. Simultaneous end-of-transfer
  conditions can share one increment. An EtherCAT write to the counter
  clears the code. See 52 pp. 255–256, 53 pp. 176, 326–328 and 54
  pp. 197, 348–350. Preserve the transport result separately.

Use `decodePdiError(device, loadedPdi, raw)` with the observed byte from
`0x0140`. The [snapshot](../architecture.md#passive-diagnostics) pairs
these fields offline in `pdiError()`. No code is available for LAN9252.
For LAN9253/54 the decoder retains the full byte alongside one of the
following interpretations. Decoding a saved byte enables no bus interface.

| Loaded PDI | Meaning of `0x030E` |
| --- | --- |
| Microchip SPI `0x80` and `0x82` | Bits 5–4 encode no termination error, missing final SI high, continuation after SI high or wrong length, in that order. Bit 3 flags an incomplete byte or DWORD. Only in `0x82` do bits 2, 1 and 0 report a command during a pending write, read data unavailable and write overrun. |
| Beckhoff SPI `0x05` | Bits 7–6 carry command bits 2–1. Bits 5, 4 and 3 independently flag a termination error, missing termination and a busy violation on read. Bits 2–0 carry total clocks modulo eight. |
| Direct HBI `0x90–0x95` on 53 or `0x90–0x97` on 54 | Bits 3 and 2 flag write and read addressing errors. Bits 1 and 0 flag write and read busy violations. |
| Other values including `0x88–0x8F` | Raw only (`std::monostate`). Section 11.16.40 gives no compatible HBI layout. |
