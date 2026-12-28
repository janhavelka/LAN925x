/// @file Registers.h
/// Offline register locations and PDI side effects for a declared SPI map.
#pragma once

#include "LAN925x/Capabilities.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace lan925x {

/// Driver and polarity field in either channel of ESC register 0151h.
enum class SyncDrive : std::uint8_t { PushPullLow, OpenDrainLow, PushPullHigh, OpenSourceHigh };

/// SPI map selected by the configured PDI Control byte.
enum class SpiPdi : std::uint8_t {
    Compatibility = 0x80, ///< Host registers, indirect ESC and process RAM ports.
    Direct = 0x82,        ///< LAN9253/54 direct ESC and upper system window.
    Beckhoff = 0x05       ///< LAN9253/54 direct map with Beckhoff framing.
};

/// Interpretation of RegisterInfo::address. Preserve this alongside the number.
enum class RegisterPath : std::uint8_t {
    Invalid,   ///< No location selected.
    System,    ///< Host byte address, including any direct-map relocation.
    EscCsr,    ///< ESC byte offset for the indirect CSR command.
    EscDirect, ///< ESC byte offset on the direct host map.
    PhyMii     ///< MII register number on one integrated PHY.
};

/// Register-local consequences of a read. Transport and ownership rules still apply.
enum class ReadEffect : std::uint8_t {
    Unavailable,            ///< No read described.
    Observe,                ///< No register-local read action identified.
    Acknowledge,            ///< May release a mailbox or acknowledge an event.
    Snapshot,               ///< Reading the first byte latches a timestamp.
    SnapshotAndAcknowledge, ///< Latches a timestamp and can clear an edge event.
    ClearLatched,           ///< Consumes latched status or interrupt flags.
    FifoPop                 ///< Removes a DWORD from the read FIFO.
};

/// PDI write hazards. No category authorizes a write or a read-modify-write.
enum class WriteEffect : std::uint8_t {
    Unavailable,  ///< No PDI write described.
    Fields,       ///< Check individual fields, ownership and device state.
    ClearOnOne,   ///< Selected status bits clear on writing one.
    ClearOnWrite, ///< A write can clear fields, sometimes across related registers.
    Stage,        ///< Stages data or parameters for a separate command.
    Command,      ///< May start, abort or acknowledge an operation.
    Reset,        ///< Can trigger reset or advance a reset sequence.
    ClockControl, ///< Can change DC timing or reset control loop state.
    FifoPush      ///< Adds a DWORD to the write FIFO.
};

/// A logical register, independent of transaction width and current permission.
struct RegisterInfo {
    RegisterPath path{};       ///< Address space and route.
    std::uint16_t address{};   ///< Byte address, except for an MII register number.
    std::uint8_t widthBytes{}; ///< Logical width. Some writes affect only part of it.
    std::uint8_t index{};      ///< Zero-based instance, port, channel or FIFO alias.
    ReadEffect readEffect{};   ///< Local read consequence.
    WriteEffect writeEffect{}; ///< Local write hazard.
};

/// Host selectors. Enum values are identifiers without a wire encoding.
enum class SystemRegister : std::uint8_t {
    ByteTest = 1,      ///< Byte order check.
    HwCfg,             ///< Ready indication and part-specific hardware fields.
    IdRev,             ///< Chip identifier and design revision.
    ResetCtl,          ///< Reset requests.
    PmtCtrl,           ///< Power mode, wake events and ready indication.
    IrqCfg,            ///< IRQ output and deassertion control.
    IntSts,            ///< Interrupt causes, including write-one-to-clear bits.
    IntEn,             ///< Interrupt enables and software interrupt trigger.
    FreeRun,           ///< Free-running 25 MHz counter.
    GptCfg,            ///< Timer enable and preload value. No automatic reload.
    GptCnt,            ///< Current timer count in a full host register.
    CsrCmd,            ///< Compatibility ESC command.
    CsrData,           ///< Compatibility ESC data.
    PramReadAddrLen,   ///< Read address and remaining byte count.
    PramReadCmd,       ///< Read start, abort and FIFO credits.
    PramReadData,      ///< Read FIFO, indexed by alias 0 through 7.
    PramWriteAddrLen,  ///< Write address and remaining byte count.
    PramWriteCmd,      ///< Write start, abort and FIFO credits.
    PramWriteData      ///< Write FIFO, indexed by alias 0 through 7.
};

/// EtherCAT slave controller selectors. Indexed members describe one subfield.
enum class EscRegister : std::uint8_t {
    PdiControl = 1,          ///< Loaded interface selection.
    PdiConfiguration,        ///< SPI event and wait settings on LAN9253/54.
    ExtendedPdiConfiguration, ///< Extended PDI pin configuration.
    SyncLatchConfiguration,  ///< SYNC and LATCH routing.
    EscConfiguration,        ///< Controller configuration and emulation state.
    AsicConfiguration,       ///< Part-specific controller settings.
    Type,                    ///< ESC type.
    Revision,                ///< ESC revision.
    Build,                   ///< ESC build.
    ProductId,               ///< Part, revision and sampled straps.
    VendorId,                ///< Controller vendor identity.
    Features,                ///< Implemented ESC features.
    FmmuCount,               ///< Number of mapping units.
    SyncManagerCount,        ///< Number of SyncManagers.
    RamSize,                 ///< Process RAM capacity in KiB.
    PortDescriptor,          ///< Physical interface types.
    StationAddress,          ///< Configured station address.
    StationAlias,            ///< Configured station alias.
    PdiReset,                ///< ESC reset sequence and progress.
    DlStatus,                ///< Link state, watchdog and PDI readiness.
    DlControl,               ///< Data link configuration.
    AlControl,               ///< State request mailbox.
    AlStatus,                ///< Application state and error indication.
    AlStatusCode,            ///< Application error code.
    RunLedOverride,          ///< RUN LED control.
    ErrLedOverride,          ///< ERR LED control on LAN9253/54.
    AlEventRequest,          ///< Pending application events.
    AlEventMask,             ///< Events routed to the application.
    EcatEventRequest,        ///< EtherCAT-side events.
    EcatEventMask,           ///< EtherCAT-side event selection.
    PdiErrorCount,           ///< PDI access errors.
    PdiErrorCode,            ///< Interface error detail on LAN9253/54.
    ProcessingErrorCount,    ///< EtherCAT processing errors.
    RxErrorCount,            ///< Invalid frames and RX errors by ESC port.
    ForwardedRxErrorCount,   ///< Forwarded errors by ESC port.
    LostLinkCount,           ///< Link losses by ESC port.
    WatchdogDivider,         ///< Common watchdog tick setting.
    PdiWatchdogTime,         ///< PDI timeout in watchdog ticks.
    PdiWatchdogCount,        ///< PDI watchdog expirations.
    ProcessWatchdogTime,     ///< Process data timeout in watchdog ticks.
    ProcessWatchdogCount,    ///< Process data watchdog expirations.
    ProcessWatchdogStatus,   ///< Process data watchdog state and event acknowledgement.
    EepromConfiguration,     ///< EEPROM ownership configuration.
    EepromPdiAccess,         ///< EEPROM interface claim.
    EepromControlStatus,     ///< EEPROM commands and completion state.
    EepromAddress,           ///< EEPROM word address.
    EepromData,              ///< Data window, four or eight bytes by device.
    MiiControlStatus,        ///< MII management commands and status.
    MiiEcatAccess,           ///< EtherCAT claim to MII management.
    MiiPdiAccess,            ///< PDI claim to MII management.
    MiiPhyAddress,           ///< Selected PHY bus address.
    MiiRegisterAddress,      ///< Selected PHY register number.
    MiiData,                 ///< MII data word.
    PhyPortStatus,           ///< MII scan result by ESC port.
    SmPhysicalStart,         ///< First physical byte for a SyncManager.
    SmLength,                ///< SyncManager buffer size.
    SmControl,               ///< SyncManager direction, mode and interrupts.
    SmStatus,                ///< SyncManager buffer and interrupt state.
    SmActivate,              ///< SyncManager enable and repeat request.
    SmPdiControl,            ///< PDI disable and repeat acknowledgement.
    FmmuLogicalStart,        ///< First logical byte of a mapping.
    FmmuLength,              ///< Mapping length.
    FmmuLogicalStartBit,     ///< First mapped logical bit.
    FmmuLogicalStopBit,      ///< Last mapped logical bit.
    FmmuPhysicalStart,       ///< First mapped ESC byte.
    FmmuPhysicalStartBit,    ///< First mapped ESC bit.
    FmmuType,                ///< Mapping direction.
    FmmuActivate,            ///< Mapping enable.
    DcSystemTime,            ///< Local copy of system time.
    DcReceiveTime,           ///< Frame receive time by ESC port.
    DcProcessingTime,        ///< Frame receipt at the processing unit.
    DcTimeOffset,            ///< System time offset.
    DcTimeDelay,             ///< Propagation delay.
    DcTimeDifference,        ///< Synchronization deviation.
    DcSpeedStart,            ///< Speed control bandwidth.
    DcSpeedDifference,       ///< Speed correction.
    DcTimeFilter,            ///< Time difference filter depth.
    DcSpeedFilter,           ///< Speed filter depth.
    DcCyclicControl,         ///< Ownership of SYNC and LATCH units.
    DcActivation,            ///< Cyclic operation and SYNC enables.
    DcActivationStatus,      ///< Cyclic operation state.
    DcPulseLength,           ///< Pulse duration or acknowledge mode.
    DcSyncStatus,            ///< Acknowledgement by SYNC channel.
    DcStartTime,             ///< Cyclic start and next SYNC0 time.
    DcNextSync1,             ///< Next SYNC1 time.
    DcCycleTime,             ///< Cycle interval by SYNC channel.
    DcLatchControl,          ///< Capture mode by LATCH channel.
    DcLatchStatus,           ///< Input state and pending edges by LATCH channel.
    DcLatchRisingTime,       ///< Positive edge timestamp by LATCH channel.
    DcLatchFallingTime,      ///< Negative edge timestamp by LATCH channel.
    DcEcatBufferChangeTime,  ///< Last selected EtherCAT buffer change.
    DcPdiBufferStartTime,    ///< Last selected PDI buffer start.
    DcPdiBufferChangeTime,   ///< Last selected PDI buffer change.
    WriteRegisterEnable,     ///< Network register write enable.
    WriteRegisterProtection, ///< Network register write protection.
    EscWriteEnable,          ///< Network ESC write enable.
    EscWriteProtection,      ///< Network ESC write protection.
    EcatReset,               ///< Network reset sequence progress.
    PhysicalReadWriteOffset, ///< Network read/write address displacement.
    DigitalOutputData,       ///< Network output data, 32 bits only on LAN9254.
    GeneralPurposeOutput,    ///< Output register, independent of pin routing.
    GeneralPurposeInput,     ///< Input register, zero without GPIO routing.
    UserRam                  ///< One byte of User RAM, index 0 through 127.
};

/// Integrated PHY selectors, accessed through the MII management interface.
enum class PhyRegister : std::uint8_t {
    BasicControl = 1, ///< Reset, mode and auto-negotiation controls.
    BasicStatus,      ///< Includes latched link and fault indications.
    IdMsb,            ///< Upper PHY identifier.
    IdLsb,            ///< Lower PHY identifier.
    Advertisement,    ///< Advertised capabilities.
    PartnerAbility,   ///< Link partner capabilities.
    SymbolErrorCount, ///< Wrapping symbol error counter.
    InterruptSource,  ///< Latched causes cleared by reading.
    InterruptMask,    ///< PHY interrupt selection.
    SpecialStatus     ///< Negotiated speed and duplex with reserved fields.
};

/// @cond
namespace detail {

constexpr bool beckhoff(SpiPdi pdi) noexcept {
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    return pdi == SpiPdi::Beckhoff;
#else
    (void)pdi;
    return false;
#endif
}

constexpr bool directMapped(SpiPdi pdi) noexcept {
    return pdi == SpiPdi::Direct || beckhoff(pdi);
}

inline const Capabilities* spiCapabilities(Device device, SpiPdi pdi) noexcept {
    const auto* part = capabilities(device);
    if (part && (pdi == SpiPdi::Compatibility || (directMapped(pdi) && part->directSpi))) {
        return part;
    }
    return nullptr;
}

// All bases, widths, strides and counts come from the closed maps below.
struct RegisterLookup {
    RegisterPath path;
    std::size_t index;
    std::uint8_t count = 1;
    std::uint8_t stride = 0;

    RegisterLookup bank(std::uint8_t instances, std::uint8_t spacing) const noexcept {
        return {path, index, instances, spacing};
    }

    std::optional<RegisterInfo> field(std::uint16_t base, std::uint8_t width,
                                      ReadEffect read = ReadEffect::Observe,
                                      WriteEffect write = WriteEffect::Unavailable) const noexcept {
        if (index >= count) {
            return std::nullopt;
        }
        return RegisterInfo{path, static_cast<std::uint16_t>(base + index * stride),
                            width, static_cast<std::uint8_t>(index), read, write};
    }
};

} // namespace detail
/// @endcond

/// Resolve one host register. Scalars require index zero. Unknown combinations
/// and compatibility ports on a direct map return an empty optional.
[[nodiscard]] inline std::optional<RegisterInfo>
registerInfo(Device device, SpiPdi pdi, SystemRegister reg, std::size_t index = 0) noexcept {
    if (!detail::spiCapabilities(device, pdi)) {
        return std::nullopt;
    }
    using S = SystemRegister;
    using R = ReadEffect;
    using W = WriteEffect;
    const detail::RegisterLookup host{RegisterPath::System, index};
    // Microchip table 5-1 in DS00001909A, DS00003421B and DS00003422B.
    // Only the eleven named shared registers move to the upper window.
    const auto shared = [host, pdi](std::uint16_t address, W write = W::Unavailable) {
        const auto offset = detail::directMapped(pdi) ? 0x3000u : 0u;
        return host.field(static_cast<std::uint16_t>(offset + address), 4, R::Observe, write);
    };
    switch (reg) {
    case S::ByteTest: return shared(0x0064);
    case S::HwCfg: return shared(0x0074, device == Device::Lan9252 ? W::Unavailable : W::Fields);
    case S::IdRev: return shared(0x0050);
    case S::ResetCtl: return shared(0x01F8, W::Reset);
    case S::PmtCtrl: return shared(0x0084, W::Command);
    case S::IrqCfg: return shared(0x0054, W::Fields);
    case S::IntSts: return shared(0x0058, W::ClearOnOne);
    case S::IntEn: return shared(0x005C, W::Fields);
    case S::FreeRun: return shared(0x009C);
    case S::GptCfg: return shared(0x008C, W::Fields);
    case S::GptCnt: return shared(0x0090);
    default: break;
    }
    if (pdi != SpiPdi::Compatibility) {
        return std::nullopt;
    }
    switch (reg) {
    case S::CsrCmd: return host.field(0x0304, 4, R::Observe, W::Command);
    case S::CsrData: return host.field(0x0300, 4, R::Observe, W::Stage);
    case S::PramReadAddrLen: return host.field(0x0308, 4, R::Observe, W::Stage);
    case S::PramReadCmd: return host.field(0x030C, 4, R::Observe, W::Command);
    case S::PramReadData: return host.bank(8, 4).field(0x0000, 4, R::FifoPop);
    case S::PramWriteAddrLen: return host.field(0x0310, 4, R::Observe, W::Stage);
    case S::PramWriteCmd: return host.field(0x0314, 4, R::Observe, W::Command);
    case S::PramWriteData: return host.bank(8, 4).field(0x0020, 4, R::Unavailable, W::FifoPush);
    default: return std::nullopt;
    }
}

/// Resolve a core field. Index selects a SyncManager, FMMU, ESC port or DC
/// channel. Out-of-range indices and undefined SPI fields return an empty optional.
[[nodiscard]] inline std::optional<RegisterInfo>
registerInfo(Device device, SpiPdi pdi, EscRegister reg, std::size_t index = 0) noexcept {
    const auto* part = detail::spiCapabilities(device, pdi);
    if (!part) {
        return std::nullopt;
    }
    using E = EscRegister;
    using R = ReadEffect;
    using W = WriteEffect;
    const detail::RegisterLookup esc{
        detail::directMapped(pdi) ? RegisterPath::EscDirect : RegisterPath::EscCsr, index};
    const auto sm = esc.bank(part->syncManagers, 8);
    const auto fmmu = esc.bank(part->fmmus, 16);
    const auto edge = esc.bank(2, 16);
    const bool is52 = device == Device::Lan9252;
    const auto clock = is52 ? W::Unavailable : W::ClockControl;
    // DS00001909A section 12.14 and DS00003421B/DS00003422B section 11.16.
    // Use the PDI column. Reserve port 3 and fields undefined for this SPI map.
    switch (reg) {
    case E::PdiControl: return esc.field(0x0140, 1);
    case E::PdiConfiguration: return is52 ? std::nullopt : esc.field(0x0150, 1);
    case E::ExtendedPdiConfiguration: return esc.field(0x0152, 2);
    case E::SyncLatchConfiguration: return esc.field(0x0151, 1);
    case E::EscConfiguration: return esc.field(0x0141, 1);
    case E::AsicConfiguration: return esc.field(0x0142, 2);
    case E::Type: return esc.field(0x0000, 1);
    case E::Revision: return esc.field(0x0001, 1);
    case E::Build: return esc.field(0x0002, 2);
    case E::ProductId: return esc.field(0x0E00, 8);
    case E::VendorId: return esc.field(0x0E08, 8);
    case E::Features: return esc.field(0x0008, 2);
    case E::FmmuCount: return esc.field(0x0004, 1);
    case E::SyncManagerCount: return esc.field(0x0005, 1);
    case E::RamSize: return esc.field(0x0006, 1);
    case E::PortDescriptor: return esc.field(0x0007, 1);
    case E::StationAddress: return esc.field(0x0010, 2);
    case E::StationAlias: return esc.field(0x0012, 2, R::Observe, W::Fields);
    case E::WriteRegisterEnable: return esc.field(0x0020, 1);
    case E::WriteRegisterProtection: return esc.field(0x0021, 1);
    case E::EscWriteEnable: return esc.field(0x0030, 1);
    case E::EscWriteProtection: return esc.field(0x0031, 1);
    case E::EcatReset: return esc.field(0x0040, 1);
    case E::PhysicalReadWriteOffset: return esc.field(0x0108, 2);
    case E::PdiReset: return esc.field(0x0041, 1, R::Observe, W::Reset);
    case E::DlStatus: return esc.field(0x0110, 2);
    case E::DlControl: return esc.field(0x0100, 4);
    case E::AlControl: return esc.field(0x0120, 2, R::Acknowledge, W::ClearOnWrite);
    case E::AlStatus: return esc.field(0x0130, 2, R::Observe, W::Fields);
    case E::AlStatusCode: return esc.field(0x0134, 2, R::Observe, W::Fields);
    case E::RunLedOverride: return esc.field(0x0138, 1, R::Observe, W::Fields);
    case E::ErrLedOverride:
        return is52 ? std::nullopt : esc.field(0x0139, 1, R::Observe, W::Fields);
    case E::AlEventRequest: return esc.field(0x0220, 4);
    case E::AlEventMask: return esc.field(0x0204, 4, R::Observe, W::Fields);
    case E::EcatEventRequest: return esc.field(0x0210, 2);
    case E::EcatEventMask: return esc.field(0x0200, 2);
    case E::PdiErrorCount: return esc.field(0x030D, 1);
    case E::PdiErrorCode: return is52 ? std::nullopt : esc.field(0x030E, 1);
    case E::ProcessingErrorCount: return esc.field(0x030C, 1);
    case E::RxErrorCount: return esc.bank(3, 2).field(0x0300, 2);
    case E::ForwardedRxErrorCount: return esc.bank(3, 1).field(0x0308, 1);
    case E::LostLinkCount: return esc.bank(3, 1).field(0x0310, 1);
    case E::WatchdogDivider: return esc.field(0x0400, 2);
    case E::PdiWatchdogTime: return esc.field(0x0410, 2);
    case E::PdiWatchdogCount: return esc.field(0x0443, 1);
    case E::ProcessWatchdogTime: return esc.field(0x0420, 2);
    case E::ProcessWatchdogCount: return esc.field(0x0442, 1);
    case E::ProcessWatchdogStatus: return esc.field(0x0440, 2, R::Acknowledge);
    case E::EepromConfiguration: return esc.field(0x0500, 1);
    case E::EepromPdiAccess: return esc.field(0x0501, 1, R::Observe, W::Fields);
    case E::EepromControlStatus: return esc.field(0x0502, 2, R::Observe, W::Command);
    case E::EepromAddress: return esc.field(0x0504, 4, R::Observe, W::Stage);
    case E::EepromData: return esc.field(0x0508, is52 ? 4 : 8, R::Observe, W::Stage);
    case E::MiiControlStatus: return esc.field(0x0510, 2, R::Observe, W::Command);
    case E::MiiEcatAccess: return esc.field(0x0516, 1);
    case E::MiiPdiAccess: return esc.field(0x0517, 1, R::Observe, W::Fields);
    case E::MiiPhyAddress: return esc.field(0x0512, 1, R::Observe, W::Stage);
    case E::MiiRegisterAddress: return esc.field(0x0513, 1, R::Observe, W::Stage);
    case E::MiiData: return esc.field(0x0514, 2, R::Observe, W::Stage);
    case E::PhyPortStatus: return esc.bank(3, 1).field(0x0518, 1, R::Observe, W::ClearOnWrite);

    case E::SmPhysicalStart: return sm.field(0x0800, 2);
    case E::SmLength: return sm.field(0x0802, 2);
    case E::SmControl: return sm.field(0x0804, 1);
    case E::SmStatus: return sm.field(0x0805, 1);
    case E::SmActivate: return sm.field(0x0806, 1, R::Acknowledge);
    case E::SmPdiControl: return sm.field(0x0807, 1, R::Observe, W::Fields);
    case E::FmmuLogicalStart: return fmmu.field(0x0600, 4);
    case E::FmmuLength: return fmmu.field(0x0604, 2);
    case E::FmmuLogicalStartBit: return fmmu.field(0x0606, 1);
    case E::FmmuLogicalStopBit: return fmmu.field(0x0607, 1);
    case E::FmmuPhysicalStart: return fmmu.field(0x0608, 2);
    case E::FmmuPhysicalStartBit: return fmmu.field(0x060A, 1);
    case E::FmmuType: return fmmu.field(0x060B, 1);
    case E::FmmuActivate: return fmmu.field(0x060C, 1);

    case E::DcSystemTime: return esc.field(0x0910, 8, R::Snapshot, clock);
    case E::DcReceiveTime: return esc.bank(3, 4).field(0x0900, 4);
    case E::DcProcessingTime: return esc.field(0x0918, 8);
    case E::DcTimeOffset: return esc.field(0x0920, 8, R::Observe, clock);
    case E::DcTimeDelay: return esc.field(0x0928, 4, R::Observe, clock);
    case E::DcTimeDifference: return esc.field(0x092C, 4);
    case E::DcSpeedStart: return esc.field(0x0930, 2, R::Observe, clock);
    case E::DcSpeedDifference: return esc.field(0x0932, 2);
    case E::DcTimeFilter: return esc.field(0x0934, 1, R::Observe, clock);
    case E::DcSpeedFilter: return esc.field(0x0935, 1, R::Observe, clock);
    case E::DcCyclicControl: return esc.field(0x0980, 1);
    case E::DcActivation: return esc.field(0x0981, 1, R::Observe, W::ClockControl);
    case E::DcActivationStatus: return esc.field(0x0984, 1);
    case E::DcPulseLength: return esc.field(0x0982, 2);
    case E::DcSyncStatus: return esc.bank(2, 1).field(0x098E, 1, R::Acknowledge);
    case E::DcStartTime: return esc.field(0x0990, 8, R::Observe, W::ClockControl);
    case E::DcNextSync1: return esc.field(0x0998, 8);
    case E::DcCycleTime: return esc.bank(2, 4).field(0x09A0, 4, R::Observe, W::ClockControl);
    case E::DcLatchControl: return esc.bank(2, 1).field(0x09A8, 1, R::Observe, W::Fields);
    case E::DcLatchStatus: return esc.bank(2, 1).field(0x09AE, 1);
    case E::DcLatchRisingTime: return edge.field(0x09B0, 8, R::SnapshotAndAcknowledge);
    case E::DcLatchFallingTime: return edge.field(0x09B8, 8, R::SnapshotAndAcknowledge);
    case E::DcEcatBufferChangeTime: return esc.field(0x09F0, 4, R::Snapshot);
    case E::DcPdiBufferStartTime: return esc.field(0x09F8, 4, R::Snapshot);
    case E::DcPdiBufferChangeTime: return esc.field(0x09FC, 4, R::Snapshot);
    case E::DigitalOutputData: return esc.field(0x0F00, device == Device::Lan9254 ? 4 : 2);
    case E::GeneralPurposeOutput: return esc.field(0x0F10, 2, R::Observe, W::Fields);
    case E::GeneralPurposeInput: return esc.field(0x0F18, 2);
    case E::UserRam: return esc.bank(128, 1).field(0x0F80, 1, R::Observe, W::Fields);
    default: return std::nullopt;
    }
}

/// Resolve an integrated PHY register. Supply 0 for A or 1 for B. The PHY
/// index does not select a bus address or prove that the PDI owns management.
[[nodiscard]] inline std::optional<RegisterInfo>
registerInfo(Device device, SpiPdi pdi, PhyRegister reg, std::size_t index) noexcept {
    const auto* part = detail::spiCapabilities(device, pdi);
    if (!part || index >= part->integratedPhys) {
        return std::nullopt;
    }
    using P = PhyRegister;
    using R = ReadEffect;
    using W = WriteEffect;
    // DS00001909A table 11-11 and DS00003421B/DS00003422B table 10-12.
    const auto phy = [index](std::uint16_t number, R read, W write) {
        return RegisterInfo{RegisterPath::PhyMii, number, 2, static_cast<std::uint8_t>(index),
                            read, write};
    };
    switch (reg) {
    case P::BasicControl: return phy(0, R::Observe, W::Reset);
    case P::BasicStatus: return phy(1, R::ClearLatched, W::Unavailable);
    case P::IdMsb: return phy(2, R::Observe, W::Fields);
    case P::IdLsb: return phy(3, R::Observe, W::Fields);
    case P::Advertisement: return phy(4, R::Observe, W::Fields);
    case P::PartnerAbility: return phy(5, R::Observe, W::Unavailable);
    case P::SymbolErrorCount: return phy(26, R::Observe, W::Unavailable);
    case P::InterruptSource: return phy(29, R::ClearLatched, W::Unavailable);
    case P::InterruptMask: return phy(30, R::Observe, W::Fields);
    case P::SpecialStatus: return phy(31, R::Observe, W::Fields);
    default: return std::nullopt;
    }
}

} // namespace lan925x
