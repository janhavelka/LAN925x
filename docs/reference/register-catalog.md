# Planning register access

[`Registers.h`](../../include/LAN925x/Registers.h) resolves a named register
for one declared device and SPI PDI. It covers the host registers,
selected ESC core fields and ten registers per integrated PHY. Lookup uses
the compiled device limits and does no I/O. It cannot identify a chip,
approve a revision, establish ownership or validate live configuration.

```cpp
#include <LAN925x/Registers.h>

bool checkLayout() {
    using namespace lan925x;
    const auto device = Device::Lan9253;
    const auto pdi = SpiPdi::Compatibility;
    const auto cmd = registerInfo(device, pdi, SystemRegister::PramReadCmd);
    const auto errors = registerInfo(device, pdi, EscRegister::ProcessingErrorCount);
    return cmd && errors && cmd->address == 0x030C && errors->address == 0x030C &&
           cmd->path == RegisterPath::System && cmd->widthBytes == 4 &&
           errors->path == RegisterPath::EscCsr && errors->widthBytes == 1;
}
```

In this example, a host write at `0x030C` can start or abort a transfer.
Reading the error counter requires a CSR command aimed at the same numeric
offset. In direct mode the counter is at host byte `0x030C` and the command
selector returns an empty optional. Keep the path with the address.

## What the result means

| Path | Address units and interpretation |
| --- | --- |
| `System` | Host byte address. Only the eleven shared system registers move into the upper window in direct mode. |
| `EscCsr` | Core byte address for a compatibility CSR access. Split a wide field according to the [command and alignment rules](registers.md#indirect-core-registers). |
| `EscDirect` | Core byte address on the LAN9253/54 direct map. |
| `PhyMii` | MII register **number** inside an integrated PHY. Use the ESC management interface and verify access rights. |

`widthBytes` describes the logical field. For example, `DcSystemTime`
spans eight bytes. No eight-byte CSR command follows from that width.
The low byte of a timestamp can latch the rest, so plan the read order and
exclusive access before splitting. A field without a documented snapshot
guarantee can change between reads.

Only `SpiPdi` carries a PDI encoding. The three selector enums use local
identifiers. Unsupported device, PDI, selector and index combinations
produce `std::nullopt`. The catalog excludes reserved `0x0144–0x0145`,
the digital input overlay at `0x1000` (process RAM in SPI mode), raw RAM
addresses, external PHYs and MMD subregisters. With
`LAN925X_ENABLE_BECKHOFF_SPI`, PDI `0x05` shares the direct register map
on LAN9253/54 and uses [Beckhoff framing](../architecture.md#beckhoff-spi).
For the integrated PHYs use the separate
[extended register path](../architecture.md#extended-phy-registers).
It checks the MMD device, decimal index and operation before taking a claim.
[PHY maintenance](../architecture.md#phy-maintenance) owns copper
cable testing, loopback and link configuration. A passive observation
cannot launch a PHY test.
Use [SPI framing](../spi.md) and the [access reference](registers.md) for
startup restrictions, deadlines, alignment, FIFO credits and sequencing.

## Which index to use

Indices start at zero. Scalar fields accept only zero. The PHY overload
requires an explicit index. All indices are checked before offset arithmetic.

| Indexed field | LAN9252 | LAN9253/54 | Interpretation |
| --- | --- | --- | --- |
| `Sm*` | 0–3 | 0–7 | SyncManager block starts at `0x0800 + 8 × index`. |
| `Fmmu*` except `FmmuCount` | 0–2 | 0–7 | Mapping block starts at `0x0600 + 16 × index`. |
| `RxErrorCount`, `ForwardedRxErrorCount`, `LostLinkCount`, `PhyPortStatus`, `DcReceiveTime` | 0–2 | 0–2 | ESC port. Check enabled ports and routing on the board. |
| `DcSyncStatus`, `DcCycleTime`, `DcLatch*` | 0–1 | 0–1 | SYNC or LATCH channel. |
| `PramReadData`, `PramWriteData` | 0–7 | 0–7 | Compatibility DWORD alias. Each set addresses one FIFO. Use the live credit count separately. |
| `PhyRegister` | 0–1 | 0–1 | On-chip PHY A or B. Default MII address for A depends on device mode (0 or 2), B uses 1. |
| `UserRam` | 0–127 | 0–127 | One byte at `0x0F80 + index`. Contents after reset are undefined. [User RAM operations](../architecture.md#user-ram) can combine aligned pairs and groups of four. |

LAN9253/54 sections 11.16.60 and 11.16.61 retain smaller ranges in
headings. The catalog uses the eight concrete base addresses in tables
11-19 and 11-20 together with the resource counts at `0x0004–0x0005`.
The port counter tables include space for port 3 and explicitly mark it
unused. The catalog omits it across all port selectors. No lookup
establishes that a port, a SYNC pin or a LATCH pin is active.

For [managed PHY access](../architecture.md#mii-management), startup
compares the low two strap bits at `0E04` with the declared chip mode.
See Product ID note 40 on 52 p. 292 and note 44 on 53 p. 363 and 54
p. 385. A moves to address 2 only in mode `11`, swapping with the
external interface. The external PHY must use 0 in that mode and 2
in mode `10` (52 pp. 120, 203, 296, 53 pp. 179, 270, 368, 54
pp. 200, 291, 390). The descriptor alone cannot distinguish the routes.

The management tables on 52 pp. 264–267 and 53/54 pp. 335–338 and
357–360 make `0516` read-only to the PDI. At `0517` the PDI may
change bit 0 only with force and ECAT claim clear (notes 33 and 37).
Require `0510` bit 0 high while claimed. The field description says
it is high under PDI control, though notes 28 and 32 describe clearing
at the next frame or end of access. Never set that read-only bit.
Write the command word alone, `0100` or `0200`. Verify BUSY and
self-clearing command bits per notes 26 and 30. On 53/54 the
`0512` table labels reserved bits 6–5 with a three-bit default and
omits bit 7. Use only bits 4–0 and write all upper bits zero.

## Passive reads

After [compatibility startup](../architecture.md#compatibility-startup)
or [direct startup](../architecture.md#direct-startup), read
one field with its typed selector. This example reads SM3 Status without
acknowledging the adjacent Activate byte.

```cpp
using namespace lan925x;
auto result = controller.readField(EscRegister::SmStatus, deadlineUs, 4, 3);
if (result.detail.code == OperationCode::Success) {
    const auto status = *result.value;
    // Interpret the buffer and mailbox bits for the configured manager mode.
}
```

The third argument is a nonzero CSR poll limit. The optional fourth is
the index. For scheduled work, construct `Controller::FieldRead read(controller)`,
call `read.start` with the same arguments and call `read.check()` while
the code is `Pending`. Keep the controller and bus exclusive throughout.
Both forms use one absolute deadline. System and direct core reads take
one exchange. Keep the poll limit positive even on the direct map.
An indirect core read takes at most the poll limit plus three exchanges, with at
most two per step. See [CSR completion and recovery](../architecture.md#private-core-reads).

`target` identifies the requested register. The physical host phase and
offset are in `detail`. Only success supplies a value. Bits stay in their
original positions and bits outside `mask` are zero. A set mask bit can
depend on mode, including SM Status bits 3 and 5–4. A sample neither
revalidates startup nor proves that a pin is routed or driven.

After a successful read, a contradiction of the startup checks closes
the binding. The masked sample remains available for diagnosis. This
includes a changed byte test, host identity, PDI, core identity or resource
count, a port descriptor inconsistent with the verified chip mode,
a clear DL Status bit 0 or a clear HW_CFG READY bit. While READY
is low, even an ID or CSR read is forbidden (52 p. 304, 53 p. 377,
54 p. 399). An all-ones HW_CFG or ID word returns `FloatingBus` with
no value and leaves access uncertain. Check the hardware and repeat
startup before further field reads. Keep reporting resets and reloads
through the [generation](../architecture.md#controller-lifetime).

| Selectors for four-wire SPI `0x80`, `0x82` or `0x05` and external EEPROM | Returned bits |
| --- | --- |
| System `ByteTest`, `IdRev` | Full DWORD |
| System `HwCfg` | `08000000` on 52, `0F80001F` on 53/54 |
| Core `Type`, `Revision`, `Build`, `FmmuCount`, `SyncManagerCount`, `RamSize`, `PdiControl` | Full field |
| `WriteRegisterEnable`, `WriteRegisterProtection`, `EscWriteEnable`, `EscWriteProtection` | Bit 0 only. Network owns the writes. |
| `EcatReset` | Progress bits 1–0 only |
| `PortDescriptor`, `EscConfiguration` | Full byte and bits 6 through 0 respectively |
| `StationAddress`, `StationAlias`, `PhysicalReadWriteOffset`, `AlStatusCode` | Full word |
| `DlControl`, `AlStatus` | DL mask `010F3F03` on 52 or `01073F03` on 53/54. AL mask `001F`. |
| `DlStatus`, `AlEventRequest` | DL mask `3F77`. Event mask `0F7F` on 52 or `FF7F` on 53/54. |
| `ProcessingErrorCount`, `PdiErrorCount` | One byte each |
| `SmPhysicalStart`, `SmLength`, `FmmuLength`, `FmmuPhysicalStart` | Full word |
| `SmControl`, `SmStatus`, `SmPdiControl` | Masks `7F`, `FB` and `03` respectively. [Only the consuming operation reads +6](../architecture.md#syncmanagers-and-fmmus). |
| `FmmuLogicalStart`, `FmmuLogicalStartBit`, `FmmuLogicalStopBit`, `FmmuPhysicalStartBit` | Full logical DWORD and low three bits of each bit selector |
| `FmmuType`, `FmmuActivate` | Masks `03` and `01` respectively |
| `DigitalOutputData`, `GeneralPurposeOutput`, `GeneralPurposeInput` | Full word except 32-bit digital output on 54 |

DL Control bit 19 describes EBUS low jitter on 52 and is reserved
on 53/54. Bit 24 reports station alias enable on all three.
See [link and AL registers](../architecture.md#link-and-al-registers)
for the snapshot, consuming read and writes.

Other selectors return `InvalidRequest` without callbacks on an idle
controller. The [internal rules](../../src/FieldAccess.cpp) reserve CSR,
FIFO, EEPROM, MII, PHY, clock and event operations for their owners.
For example, reading core `ProcessingErrorCount` on `0x80` launches
`02 03 04 0C 03 01 C0`. System `PramReadCmd` at the same offset stays
with the PRAM engine. On `0x82` the counter needs just one FASTREAD,
`0B 43 0C 01 00 00`, and the PRAM command port is absent.
No passive call reads AL Control, SM Activate, watchdog or SYNC
acknowledgements, edge timestamps or PHY interrupts. See the
[event owners](events-and-clocks.md#who-acknowledges-each-al-event).

## Side effects to account for

Read and write effects summarize hazards from the **PDI** perspective.
They never grant permission or supply a safe write mask. `Observe` means
no register-local read action was identified. A PDI transaction can still
restart the PDI watchdog. Reading a PHY can require several ESC writes.

* **Acknowledge only what the owner handles.** Reading `AlControl` can
  release the state request mailbox. Reading `SmActivate`,
  `ProcessWatchdogStatus` or `DcSyncStatus` can clear a pending cause.
  The SYNC status registers are for acknowledge mode. Edge timestamp
  reads can both latch the upper bytes and clear the corresponding event.
* **Preserve diagnostics.** `PhyRegister::BasicStatus` includes latched
  link and fault bits. In primary mode, reading integrated register 1
  can deassert remote fault and link down interrupts. Reading 6 can
  deassert parallel detection fault and page received interrupts.
  Reading `InterruptSource` (29) clears the latched flags. Under ALTINT
  the functional description instead specifies a write to recheck the
  source, despite the read-only register table. Treat reads as potentially
  consuming and do not assume acknowledgement. See 52 pp. 129–130, 170,
  53 pp. 188–189, 230 and 54 pp. 209–210, 251. Reading
  `SymbolErrorCount` preserves its wrapping count. A write to any ESC
  `PhyPortStatus` can clear evidence across the group. Use the
  [named port and interrupt operations](../architecture.md#phy-observations).
  Only the optional ALTINT path issues a conditional recheck after
  confirming register 17 bit 6. The catalog still refuses general
  writes to 29. The PDI column for
  `AlControl` also specifies write-to-clear behavior. Use the documented
  PDI read for the mailbox handshake.
* **Check the individual bits.** `IntSts` mixes write-one-to-clear and
  read-only flags. `IntEn` can generate a software interrupt. `PmtCtrl`
  can change power state and contains write-one-to-clear wake events in
  bits 17 and 16 on all three parts. Clear the PHY source first.
  `HwCfg` contains read-only fields on LAN9252. LAN9253/54 add controls
  for PHY operation alongside READY. A `Fields` label includes registers
  with special reserved-bit patterns. An unrestricted read-modify-write
  is unsafe.
* **Account for live timer changes.** Writing `GptCfg` updates the count.
  Disabling the timer presets the load to FFFFh. Acknowledge an expiry
  separately with INT_STS bit 19. Use the [host timer calls](../architecture.md#host-timers)
  for all three timer registers.
* **Separate staging from commands.** `EepromData` spans four bytes on
  LAN9252 and eight on LAN9253/54. Only the low two bytes are the ordinary
  EEPROM write data. Check command ownership, busy state and emulation
  rules. Likewise, a PHY lookup supplies neither a management claim nor a
  transaction. FIFO pop and push require capacity before each transfer.
* **Check the chip and clock owner.** LAN9252 SPI has no defined fields
  for `PdiConfiguration` or `PdiErrorCode`. Its extended PDI configuration
  does include SPI. `ErrLedOverride` is reserved on that chip. LAN9253/54
  describe PDI control-loop writes including the low 32 bits of system
  time. LAN9252 lists those control-loop fields as PDI read-only.
  `DcStartTime` has a further restriction on the SYNC owner in the
  register note. Resolve ownership before any timing change.

## Primary evidence

Page numbers follow the pinned [Microchip data sheets](README.md).
The access-attribute legend is on page 7 of each edition. The
[host tests](../../tests/test_registers.cpp) check routes, locations,
logical widths, indices and hazard labels. They exercise no physical PDI.

| Evidence | LAN9252 DS00001909A | LAN9253 DS00003421B | LAN9254 DS00003422B |
| --- | --- | --- | --- |
| System table 5-1, identification and readiness | 34, 302–304 | 42, 376–378 | 42, 398–400 |
| Reset, power, interrupts and timers | 42, 47–49, 57–61, 298–300 | 50, 56–59, 64–67, 373–374 | 50, 56–59, 64–67, 395–396 |
| Compatibility ports and core map | 214–226 | 284–296 | 305–317 |
| Identity, data link, application and PDI | 227–249, 292 | 297–320, 363 | 318–342, 385 |
| Events, diagnostics and watchdogs | 250–259 | 321–330 | 343–352 |
| EEPROM and MII management | 260–267 | 331–338 | 353–360 |
| Mapping units and SyncManagers | 268–276 | 339–347 | 361–369 |
| Distributed clocks and edge capture | 276–291 | 347–362 | 369–384 |
| GPIO routing, digital data and User RAM | 201, 292–294 | 267, 363–365 | 288, 385–387 |
| PHY addressing, basic registers and diagnostics | 120, 142–153, 166, 170–174 | 179, 204–215, 227, 230–234 | 200, 225–236, 248, 251–255 |
