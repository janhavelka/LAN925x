# LAN925x projects and regression tests suggested by upstream fixes

For a sensor node, start with the **400-byte process image test** below.
It can expose a repeated prefix even when every SPI transfer succeeds.
Then check the sample timestamp independently at the master.

## GitHub snapshot

On 2026-12-21, [GitHub repository search](https://api.github.com/search/repositories?q=LAN9252+in%3Aname%2Cdescription+fork%3Afalse&sort=stars&order=desc&per_page=100)
returned the following totals and leaders. For each part number the query
used `in:name,description fork:false`, sorted by stars descending. A second
pass added `,readme`. All six responses had `incomplete_results=false`.
Numbers in parentheses are stars at review time. Searches overlap.

| Part | Name or description | Including README |
| --- | --- | --- |
| LAN9252 | 43 matches. [DieBieSlave board](https://github.com/DieBieEngineering/DieBieSlave/tree/6ae162d277c765069ed74279f2327c88e455eb7e) (187), [FolderLevel notes](https://github.com/FolderLevel/EtherCAT/tree/f25de567e167c0dd742018292c34ee508b9ad998) (142), [STM32F103 firmware](https://github.com/Felixchen1024/STM32F103_LAN9252_EtherCAT_Slave/tree/afe720571d58c4ce7511020094f09dcbda2a8a14) (18) | 131 matches. [ecat_servo](https://github.com/kubabuda/ecat_servo/tree/6d523100d500cb54b51d47e53ae64e3c849d2496) (290), [KickCAT](https://github.com/leducp/KickCAT/tree/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1) (209), DieBieSlave (187) |
| LAN9253 | 4 matches. [Weather sensor EVB](https://github.com/gpmanly/ethercat_lan9253_evb/tree/fbd774327e094c3bd71513e3833c58fc15e777b9) (4), three others (0 each) | 16 matches. [Microchip Harmony](https://github.com/Microchip-MPLAB-Harmony/ethercat/tree/ff34fe37114d5dd85db4a365154e2831cc860abb) (21), two tied at 4 |
| LAN9254 | 4 matches. [PSI VHDL controller](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/tree/4a3617c36efa4b918383171f345bf4df82793888) (8), [KiCad prototype](https://github.com/till-s/kicad-lan9254-evr-prototype/tree/416a5e164571877d4950a3fb524145342eb4da8d) (4), two others (1 each) | 7 matches. Same top two |

Stars measure interest across hardware, documentation and software. A README
mention alone gives no assurance of driver support. Separate repository
lookups for the [stacks and masters](implementations.md) gave SOEM (2,173),
SOES (872) and EtherCrab (479).

## Changes verified in upstream history

These are proposed checks based on [Microchip's specifications](README.md).
The review inspected changes and discussions without running external
firmware. The library and examples require none of these projects.

- **LAN9252 process RAM.** [SOES #26](https://github.com/OpenEtherCATsociety/SOES/pull/26)
  [widened offsets](https://github.com/OpenEtherCATsociety/SOES/commit/deb4d3743fbd24190b21fe9b9206f97a82d4692b)
  in the RT-kernel path. Simulate reads and writes of 255, 256, 257 and 400
  bytes at all four byte alignments. Make bytes 256 onward distinct from
  the prefix. The [local sizing regression](../../tests/test_fifo_plan.cpp)
  checks both guard regions and the valid lanes of the first
  and last words against [DS00001909A pp. 210–213](https://ww1.microchip.com/downloads/en/DeviceDoc/00001909A.pdf#page=210).
- **LAN9252 synchronization.** [EtherCrab #210](https://github.com/ethercrab-rs/ethercrab/pull/210)
  [enabled SYNC0](https://github.com/ethercrab-rs/ethercrab/commit/37b688ba17acede49c18c233c15b2c06f2c6d581)
  in master examples. On an authorized fixture, record the configured
  period, enable state, physical edge and corresponding sample time
  separately. Check pin multiplexing and [clock registers](events-and-clocks.md)
  in DS00001909A pp. 197–201 and 278–290.
- **LAN9253 SPI.** Microchip changed [four-byte DMA transfers](https://github.com/MicrochipTech/ethercat-software-framework/commit/54b0bac24e9ae7bceed3e3880d0b8d61f27c00e0)
  and [dummy timing](https://github.com/MicrochipTech/ethercat-software-framework/commit/60079008772946945b4e60c2a889e5a5ba97037a)
  on SAMD51. Compare programmed I/O and DMA captures of legal four-byte
  direct reads. Check chip select continuity, wait intervals and final
  data against [DS00003421B pp. 166–178](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9253-Data-Sheet-DS00003421.pdf#page=166).
- **LAN9253 EEPROM emulation.** [SOES #105](https://github.com/OpenEtherCATsociety/SOES/pull/105#issuecomment-950353225)
  [corrected reload decoding](https://github.com/OpenEtherCATsociety/SOES/commit/311977e47a03f3936e8ae8c27dcb0537e1e1f8c3).
  Decode bits 10–8 of `0x0502` offline. Expect reload for `100` and reject
  reserved `011`. Both [DS00003421B p. 332](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9253-Data-Sheet-DS00003421.pdf#page=332)
  and [DS00003422B p. 354](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/DataSheets/LAN9254-Data-Sheet-DS00003422.pdf#page=354)
  define this field. Never send the reserved command to hardware.
- **LAN9254 application mapping.** PSI corrected [timestamp word order](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/commit/1754b0fc1cc515617dbd321c9b1c934fb5c4acf4)
  and [offsets after optional fields](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/commit/0b353feb4a31a3e0302922303c1ccd5236dece14).
  Test a 64-bit timestamp with unequal halves before and after enabling an
  optional field. Compare [declared offsets](process-data.md) with the
  master's decoded values. This project uses a parallel host bus. The
  application defines timestamp layout. SPI framing needs separate evidence.

## Reports worth testing

These discussions establish symptoms or migration risks. The proposed
tests make no assumption about the root cause.

- [DieBie firmware #1](https://github.com/DieBieEngineering/DieBieSlave-Firmware-Nunchuck/issues/1#issuecomment-465569763)
  reports zeros during a LAN9252 FIFO transfer. Simulate 16, zero, then
  two [available words](registers.md#indirect-fifo-transfers). Require no
  FIFO access at zero and a bounded failure if progress stops. Preserve
  partial progress and withhold the incomplete sample.
- [SOES #147](https://github.com/OpenEtherCATsociety/SOES/issues/147#issuecomment-1504996990)
  raises a LAN9252 to LAN9253 migration risk. Check [FASTREAD framing](../spi.md)
  at 127 and 128 payload bytes. LAN9253 encodes `7F` and `80 01` before
  dummy bytes. LAN9252 omits the length field. Verify the transition
  on a capture before enabling long reads.
- [SOEM #590](https://github.com/OpenEtherCATsociety/SOEM/issues/590#issuecomment-1036506217)
  reports LAN9254 reaching OP without the expected LED response. The
  [closing discussion](https://github.com/OpenEtherCATsociety/SOEM/issues/590#issuecomment-1063875884)
  identifies no confirmed SOEM fix. On the [digital I/O board](https://ww1.microchip.com/downloads/aemDocuments/documents/UNG/ProductDocuments/UserGuides/EVB-LAN9254-DIGIO-Evaluation-Board-UG-50003032.pdf#page=13)
  check the selected interface, process image and physical pin separately
  against DS50003032B pp. 13–15 and 34.
