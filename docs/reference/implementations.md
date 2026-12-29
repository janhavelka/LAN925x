# LAN925x software references and test cases

Reviewed 2026-12-21. The GitHub links pin the source files inspected. These are
source observations and proposed checks. No external firmware was built or
run for this review. Read the [selected data sheet](README.md) for the part
and revision before translating a software example into a wire transaction.
[AN3621 table 7, p. 7](https://ww1.microchip.com/downloads/en/Appnotes/AN3621-LAN9252-to-LAN9253-and-LAN9254-Migration-Guide-00003621A.pdf#page=7)
maps the process data interface (PDI) codes.

For the first sensor path, follow an input image from the
[application](#measurement-applications) through the [stack](#stack-boundaries)
to the [LAN9252 FIFO](#lan9252-indirect-spi). Independently compare what the
[master](#independent-masters) receives. Keep product data definitions, stack
generation and command permissions in firmware.

The [EtherCAT SubDevice Information (ESI) XML](https://www.ethercat.org/en/downloads/downloads_6A46D45EA33C47ECB2BB2686BBA963EC.htm)
describes the device to a configuration tool. The [SubDevice Information
Interface (SII)](https://www.ethercat.org/en/technology.html) exposes data
from the device's EEPROM image. CANopen over EtherCAT (CoE) can expose
the current process data object (PDO) mapping at run time. Compare all
three where available, including direction, byte count and individual
bit offsets. A successful SPI byte test establishes none of these.

## Stack boundaries

| Choice for the firmware | Source to inspect | Integration question |
| --- | --- | --- |
| Beckhoff SSC, ANSI C | [ET9300 product and access conditions](https://www.beckhoff.com/en-gb/products/i-o/ethercat-development-products/etxxxx-software/et9300.html), [application note §§4–6](https://download.beckhoff.com/download/Document/io/ethercat-development-products/an_et9300_v1i10.pdf#page=15), [Microchip AN2655 §5.1](https://ww1.microchip.com/downloads/en/Appnotes/AN2655-LAN9252-SDK-Firmware-API-Guide-DS00002655A.pdf#page=9) | Match hardware hooks to the selected generator version. Keep generated stack code, object dictionary and device description together in the firmware project. |
| SOES, C | [Process images](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/ecat_slv.c#L146-L178), [polling](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/ecat_slv.c#L303-L333), [terms including the exception](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/LICENSE) | The default `RXPDO_update` unpacks after a void `ESC_read`. How will the adapter stop a short read from being consumed as new commands? Test the override path and the stack's fault response. |
| KickCAT, C++ | [ESC contract](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/lib/slave/include/kickcat/AbstractESC.h#L45-L60), [SPI contract](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/lib/slave/include/kickcat/AbstractSPI.h#L14-L29), [CeCILL-C](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/LICENSE) | ESC reads and writes return a byte count or an error. The SPI transfer callback returns void. Retain the native error, phase, confirmed bytes and possible device effects through the adapter. |

A stack may expect a synchronous hardware call. The service that owns the
bus must be able to finish the call within the operation deadline. Waiting
for work queued back to that same service can deadlock. Include hidden
transactions in the budget. The [SOES Linux read path](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/hal/linux-lan9252/esc_hw.c#L320-L365)
refreshes the application layer (AL) event value via the control and
status register (CSR) interface after a read, including a process RAM
read. The [ESP32-S3 Zephyr port](https://github.com/ferneediaz/ethercat_proj/blob/afa14354c79a87afa6341cfe6f2716c9dd78167e/firmware/soes/esc_hw.c#L38-L64)
refreshes it on the local-time read. Its [AX58100 transport](https://github.com/ferneediaz/ethercat_proj/blob/afa14354c79a87afa6341cfe6f2716c9dd78167e/firmware/src/ax58100.c#L29-L102)
uses a two-byte address/command header and a wait-state byte. Compare event
freshness and error reporting only. LAN925x needs its own [framing](../spi.md).

**Reproduce an interrupted CSR read.** [Microchip AN1995, DS00001995A
pp. 8–9](https://ww1.microchip.com/downloads/aemDocuments/documents/OTH/ApplicationNotes/ApplicationNotes/00001995A.pdf#page=8)
describes an AL Control read at `0x0120` interrupted by an AL Event read
at `0x0220`. Both reads use the same command and data registers. Even with
perfect CS timing, a second caller can replace the result before the first
caller consumes it. Inject that notification between command and data
in the simulator. The ISR should only signal pending work. Finish the
original read under one owner, record its [acknowledgement](events-and-clocks.md)
and then service the new request. Test the same sequence after a timeout.

## LAN9252 indirect SPI

The [EVB-LAN9252-SAMD51 example](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/docs/readme_drvlan9252.md#L25-L40)
uses PDI `0x80`. DS00001909A p. 209 allows access to process RAM by CSR
and by FIFO. The [bulk path](../architecture.md#compatibility-fifo-control)
uses the 16-DWORD FIFOs. Pages 210–213
describe valid bytes at the edges and pp. 218–222 define the command fields.

| Pinned C or C++ source | Observation | Regression check |
| --- | --- | --- |
| Harmony [CSR access](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/lan9252/src/drv_lan9252.c#L217-L249) and [AL event read](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/lan9252/src/drv_lan9252.c#L145-L163) | `HW_EscRead` splits by alignment. The busy loop in `HW_GetALEventRegister` is compiled out. | Delay busy clearance after the command. Assert that no data is consumed early, including at the fastest permitted bus setting. |
| SOES [Linux HAL](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/hal/linux-lan9252/esc_hw.c#L137-L215) and [kernel driver](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/drivers/linux/lan9252/lan9252.c#L127-L163) | `ESC_read_pram` handles the first unaligned word, allocates a rounded buffer, then ignores the remaining read's return count. The kernel driver supplies FASTREAD framing. | Simulate a short final transfer. Keep the last complete image and mark the failed operation. Use caller-owned storage. |
| SOES [Raspberry Pi](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/hal/raspberrypi-lan9252/esc_hw.c#L130-L182) and [RT-Kernel](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/hal/rt-kernel-lan9252/esc_hw.c#L78-L99) | The Pi code accounts for the first byte offset and waits for up to 16 FIFO entries. RT-Kernel holds CS across a header write and data read. | Test offsets 0–3, counts below the requested burst, zero credits until timeout and a CS drop between calls. |
| KickCAT [read](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/lib/slave/src/ESC/Lan9252.cc#L155-L185) and [write](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/lib/slave/src/ESC/Lan9252.cc#L249-L278) | Both use a strict upper bound on address plus size. The read loop checks elapsed time. The write loop can keep polling with zero space. | At `0x1FFC`, four bytes fit and five cross the end. Validate by subtraction before addition. Bound both directions with elapsed time and a finite work limit. |
| [STM32F446 SOES port](https://github.com/paulktham/SOES-STM32/blob/45da45d261f49faf658d44284414af7d198aa0f8/Core/Src/esc_hw.c#L12-L86) and [project notes](https://github.com/paulktham/SOES-STM32/blob/45da45d261f49faf658d44284414af7d198aa0f8/README.md#L160-L164) | `LAN9252_CSR_WaitReady` counts polls with `HAL_Delay(1)` despite its microsecond parameter name. Transfers pass `HAL_MAX_DELAY`. A timeout can return all ones. | Give every backend call the remaining budget. Report transport failure separately from the contents of a valid register. |

**Proposed test for a 112-byte input**

Start on a DWORD boundary and use a fixed FIFO address.

1. With room for a 67-byte command, script write credits of 16, 0, 5 and 7
   DWORDs. Expect payloads of 64, 20 and 28 bytes. Zero credits means poll
   again within budget.
2. Repeat with a 64-byte adapter limit and one call per command. With a
   three-byte SPI WRITE header, the first command can carry at most 60
   payload bytes in whole DWORDs. Recheck space before the next command.
3. Test stalled completion after the last word as well as starvation
   during transfer. Preserve possible effects of all accepted writes.

See the [three distinct limits](../architecture.md#driver-contract).

For a cross-check on measured latency, compare the [STM32F407 benchmark](https://github.com/kubabuda/ecat_servo/blob/6d523100d500cb54b51d47e53ae64e3c849d2496/examples/SOES_LAN9252/Benchmarks.md)
with [its FASTREAD implementation](https://github.com/kubabuda/ecat_servo/blob/6d523100d500cb54b51d47e53ae64e3c849d2496/examples/SOES_LAN9252/lib/soes/hal/stm32-lan9252/esc_hw.c#L94-L117)
and [example terms](https://github.com/kubabuda/ecat_servo/blob/6d523100d500cb54b51d47e53ae64e3c849d2496/examples/SOES_LAN9252/LICENSE). The author timed a polled
`ecat_slv()` call with SPI at 42 MHz. DS00001909A p. 103 limits ordinary
READ to 30 MHz. Record the actual opcode, image length, stack work and
measurement endpoints before comparing two runs.

## LAN9253 SPI modes

Microchip's C implementations provide two views of the same integration.
[Harmony for the EVB-LAN9253-SAMD51](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/docs/readme_drvlan9253.md#L27-L54)
lists `0x80` indirect, `0x82` direct and `0x05` Beckhoff SPI. Its
[SSC workflow](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/apps/docs/readme_ssctool.md) selects a configuration per
mode. [ESF initialization](https://github.com/MicrochipTech/ethercat-software-framework/blob/769ce5e0c7fc99b68d77dda1413254c73198bfd5/ESF/Source/ESC/LAN925x.c#L63-L203)
branches by PDI and writes interrupt configuration after the byte test.
Keep the [read-only host probe](../spi.md#cold-start-and-register-spaces)
separate from those writes. The [ESF demo notes](https://github.com/MicrochipTech/ethercat-software-framework/blob/769ce5e0c7fc99b68d77dda1413254c73198bfd5/ESF/Demo/ESF_EVB_LAN9253/Readme.txt)
require separately generated stack sources. Review the [ESF](https://github.com/MicrochipTech/ethercat-software-framework/blob/769ce5e0c7fc99b68d77dda1413254c73198bfd5/LICENSE.md)
and [Harmony](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/mplab_harmony_license.md) terms separately.

| Compare in source | Test against DS00003421B |
| --- | --- |
| [Harmony direct READ](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/lan9253/templates/system/drv_lan9253_ecat_util.c.ftl#L1654-L1732) | Inspect the template's dummy-cycle branch and final transmit byte. On pp. 151–152 the last byte drives SI high. Check the first and final bytes on MOSI under a single CS assertion. |
| [Indirect FASTREAD](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/lan9253/templates/system/drv_lan9253_ecat_util.c.ftl#L1120-L1172) and [direct FASTREAD](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/lan9253/templates/system/drv_lan9253_ecat_util.c.ftl#L1796-L1857) | For encoded lengths 127 and 128, expect `7F` and `80 01` respectively, excluding dummy bytes (pp. 142–143). Run that encoder test separately from FIFO rounding and RAM bounds. |
| [ESF dummy clock calculation](https://github.com/MicrochipTech/ethercat-software-framework/blob/769ce5e0c7fc99b68d77dda1413254c73198bfd5/ESF/Source/ESC/ESC_Utils.c#L76-L112) | Harmony's README quotes 50 MHz for FASTREAD. The silicon table on pp. 142–143 allows up to 80 MHz. Prove the initial, inter-word and outstanding-write waits for the selected clock and lane count (pp. 166–178). |
| [Harmony stack read interface](https://github.com/Microchip-MPLAB-Harmony/ethercat/blob/ff34fe37114d5dd85db4a365154e2831cc860abb/driver/lan9253/src/drv_lan9253.c#L509-L528) | A comment carries a `0x1FFF` upper limit. The direct RAM map extends through `0x2FFF` (pp. 40–41, 281). Exercise the upper 4 KiB and reject crossings into the system registers. |

An [STM32 port](https://github.com/Albert-sjc/STM32F4-LAN9253_EtherCAT_Drive/blob/fd7ad0a8467df0dcb202e496c43b1e22967fa15a/EtherCAT/port/stm32g4/stm32_lan9253_interface.c#L116-L146)
uses repeated HAL calls with a per-call timeout. Its [host test](https://github.com/Albert-sjc/STM32F4-LAN9253_EtherCAT_Drive/blob/fd7ad0a8467df0dcb202e496c43b1e22967fa15a/tests/test_stm32_lan9253_interface.c#L23-L55)
checks the supplied timeout. Extend that idea by advancing a fake clock
between chunks and checking the reduced remaining time. Despite the
repository name, its [README and terms](https://github.com/Albert-sjc/STM32F4-LAN9253_EtherCAT_Drive/blob/fd7ad0a8467df0dcb202e496c43b1e22967fa15a/README.md) identify STM32G474
and leave hardware verification open. The port alone cannot establish
the loaded PDI.

## LAN9254 parallel interface

The Paul Scherrer Institute's [VHDL bus implementation](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/blob/4a3617c36efa4b918383171f345bf4df82793888/hdl/Lan9254HbiImpl.vhd#L17-L65)
uses multiplexed 16-bit HBI. It [synchronizes WAIT_ACK](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/blob/4a3617c36efa4b918383171f345bf4df82793888/hdl/Lan9254HbiImpl.vhd#L198-L211).
The [ESC state machine](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/blob/4a3617c36efa4b918383171f345bf4df82793888/hdl/Lan9254ESC.vhd#L120-L149) separates
EEPROM emulation and mailbox handling. Compare the [HBI testbench](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/blob/4a3617c36efa4b918383171f345bf4df82793888/test/Lan9254HbiTb.vhd)
and [HDL terms](https://github.com/paulscherrerinstitute/lan9254-rtl-esc/blob/4a3617c36efa4b918383171f345bf4df82793888/License.txt). The related [Artix-7 event receiver](https://github.com/paulscherrerinstitute/EtherCatEvr/blob/cc7675c5c015a5c443829517b824b3fe12298700/README.md)
describes latching distributed clock time on an external event and carrying
that timestamp in a PDO.

For a sensor, test whether a captured edge still belongs to the published
sample after a missed interrupt or reset. Keep the parallel bus assumptions
on that fixture. DS00003422B §8 and pp. 88–89 describe the single-phase
multiplexed cycles. SPI has separate requirements on pp. 162–199. This
review found no independent LAN9254 SPI trace for `0x80` or `0x82`.

## Measurement applications

- The [ESP32-WROOM Hall sensor](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/README.md#L1-L17) separates acquisition
  on HSPI from EasyCAT on VSPI. Its [C++ adapter](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/src/ecat_port.cpp#L14-L45)
  checks field offsets and sizes at compile time. The [command handler](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/lib/ecat_pdo/ecat_pdo.cpp#L76-L104)
  establishes a baseline when outputs become valid. Compare the [restart
  and replay tests](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/test/test_ecat_pdo/test_ecat_pdo.cpp#L173-L252) with the
  product's command expiry and acknowledgement policy.
- [EasyCAT V2.1 provenance](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/lib/EasyCAT/README.md) and the
  [AB&T distribution](https://www.bausano.net/en/download-2) identify the
  board library separately from the [application license](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/LICENSE).
  This copy [limits custom images to 128 bytes per direction](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/lib/EasyCAT/EasyCAT.h#L220-L231)
  and uses fixed addresses for [outputs](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/lib/EasyCAT/EasyCAT.h#L966-L984)
  and [inputs](https://github.com/dscran/SENM3DX/blob/7348d521e8b2e946ed43e3c4499f426d2f86e0ad/lib/EasyCAT/EasyCAT.h#L1042-L1106). A 112-byte input fits
  that size cap. Compare actual SyncManager addresses with the EEPROM and
  stack before using any layout.
- KickCAT's [Freedom K64F example](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/examples/slave/lan9252/freedom-k64f/nuttx/main.cc#L69-L97)
  opens an accelerometer separately from SPI on NuttX. The [slave loop](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/examples/slave/lan9252/freedom-k64f/nuttx/freedom_slave.cc#L16-L103)
  tracks when output data has been validated. Test acquisition stalls while
  the bus continues to exchange data. [Emulated ESC tests](https://github.com/leducp/KickCAT/blob/3d68c6ed5fac18a09e00d61396bf9b38228a8cb1/unit/src/EmulatedESC-t.cc#L36-L54)
  exercise access without a configured SyncManager. Physical FIFO and timing
  faults need their own tests.

## Independent masters

Use an authorized, isolated fixture. Even an inventory tool may write
configuration and request state changes. Record the master version, mapping,
cycle, expected working counter (WKC) per datagram and observed AL status.
The receiver must check sample continuity and age separately.

| Master reference | Experiment and limits |
| --- | --- |
| SOEM, C. [`slaveinfo`](https://github.com/OpenEtherCATsociety/SOEM/blob/49fc34923b973c17700592319159af22157350c9/samples/slaveinfo/slaveinfo.c#L594-L694), [`simple_ng`](https://github.com/OpenEtherCATsociety/SOEM/blob/49fc34923b973c17700592319159af22157350c9/samples/simple_ng/simple_ng.c#L164-L257), [terms](https://github.com/OpenEtherCATsociety/SOEM/blob/49fc34923b973c17700592319159af22157350c9/LICENSE.md) | `slaveinfo <interface> -map` uses CoE mapping when available and SII otherwise. Compare both the reported regions and bit offsets with the firmware definition. Record WKC and recovery after a controlled interruption. |
| [Espressif SOEM 0.1.0](https://github.com/espressif/idf-extra-components/blob/0906b47822792abb32f9fd91e9f8b268f6ab672d/soem/examples/ecat_io/README.md), [C example](https://github.com/espressif/idf-extra-components/blob/0906b47822792abb32f9fd91e9f8b268f6ab672d/soem/examples/ecat_io/main/ecat_io_example_main.c#L145-L225), [component terms](https://github.com/espressif/idf-extra-components/blob/0906b47822792abb32f9fd91e9f8b268f6ab672d/soem/LICENSE) | ESP32-P4 drives a LAN9252 digital I/O device with a two-byte process image and an expected LRW counter of three. Its explicit SM/FMMU setup, PRE-OP workaround and 10 ms schedule belong to that example. It exercises no MCU-side SPI. |
| EtherCrab, Rust. [Two LAN9252 groups](https://github.com/ethercrab-rs/ethercrab/blob/b0f17d80383005e94343324861e9816d34b02d58/examples/dc-lan9252-groups.rs), [EL3702 oversampling](https://github.com/ethercrab-rs/ethercrab/blob/b0f17d80383005e94343324861e9816d34b02d58/examples/el3702-oversampling.rs#L35-L52), [manifest](https://github.com/ethercrab-rs/ethercrab/blob/b0f17d80383005e94343324861e9816d34b02d58/Cargo.toml#L1-L8) | Compare clock settling and SYNC0 scheduling at 5 ms and 2.5 ms. The separate EL3702 example groups 25 samples per channel. Specify the sensor's own timestamp origin, sequence and gap behavior. |
| [IgH EtherCAT Master 1.6 API](https://docs.etherlab.org/ethercat/1.6/doxygen/group__ApplicationInterface.html) | Cross-check `ecrt_slave_config_pdos` and `ecrt_slave_config_dc` against the ESI. Pass cycle times in nanoseconds. For oversampling, resolve any ESI cycle factor first. Read `ecrt_domain_state` after processing received datagrams. |

Return to [software choices](../ecosystem.md), [ownership](../architecture.md)
and [verification](../verification.md).
