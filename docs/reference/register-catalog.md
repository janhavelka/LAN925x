# Planning register access

[`Registers.h`](../../include/LAN925x/Registers.h) resolves a named register
for one declared device and Microchip SPI PDI. It covers the host registers,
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
produce `std::nullopt`. The catalog excludes raw RAM addresses, digital
I/O layouts, non-Microchip SPI modes, external PHYs and MMD subregisters.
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

LAN9253/54 sections 11.16.60 and 11.16.61 retain smaller ranges in
headings. The catalog uses the eight concrete base addresses in tables
11-19 and 11-20 together with the resource counts at `0x0004–0x0005`.
The port counter tables include space for port 3 and explicitly mark it
unused. The catalog omits it across all port selectors. No lookup
establishes that a port, a SYNC pin or a LATCH pin is active.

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
  link and fault bits. `InterruptSource` clears on read. Reading
  `SymbolErrorCount` preserves its wrapping count. A write to any ESC
  `PhyPortStatus` can clear evidence across the group. The PDI column for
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
| PHY addressing, basic registers and diagnostics | 120, 142–153, 166, 170–174 | 179, 204–215, 227, 230–234 | 200, 225–236, 248, 251–255 |
