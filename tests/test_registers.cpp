#include "LAN925x/Registers.h"
#include "FieldAccess.h"

#include <cstdio>
#include <limits>

namespace {
using namespace lan925x;
using S = SystemRegister;
using E = EscRegister;
using P = PhyRegister;
using R = ReadEffect;
using W = WriteEffect;

constexpr auto compat = SpiPdi::Compatibility;
constexpr auto direct = SpiPdi::Direct;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
constexpr bool hasBeckhoff = true;
#else
constexpr bool hasBeckhoff = false;
#endif
constexpr auto maxSize = (std::numeric_limits<std::size_t>::max)();
constexpr Device devices[] = {Device::Lan9252, Device::Lan9253, Device::Lan9254};
int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

void checkProfiles() {
    const RegisterInfo empty{};
    check(empty.path == RegisterPath::Invalid && empty.widthBytes == 0 &&
              empty.readEffect == R::Unavailable && empty.writeEffect == W::Unavailable,
          "default metadata cannot describe an access");
    for (unsigned model = 0; model <= 255; ++model) {
        const auto device = static_cast<Device>(model);
        for (unsigned mode = 0; mode <= 255; ++mode) {
            const auto pdi = static_cast<SpiPdi>(mode);
            const bool larger = device == Device::Lan9253 || device == Device::Lan9254;
            const bool supported = (mode == 0x80 && (larger || device == Device::Lan9252)) ||
                                   ((mode == 0x82 || (mode == 0x05 && hasBeckhoff)) && larger);
            check(registerInfo(device, pdi, S::ByteTest).has_value() == supported &&
                      registerInfo(device, pdi, E::PdiControl).has_value() == supported &&
                      registerInfo(device, pdi, P::BasicStatus, 0).has_value() == supported,
                  "device and PDI must be recognized together on all routes");
        }
    }
}

// Each fixture specifies the first address and optionally an indexed range.
template <typename Selector>
struct Expected {
    Selector reg;
    unsigned base;
    unsigned bytes;
    R read = R::Observe;
    W write = W::Unavailable;
    unsigned count = 1;
    unsigned stride = 0;
};

template <typename Selector, std::size_t N>
void verify(Device device, SpiPdi pdi, RegisterPath path, const Expected<Selector> (&fields)[N]) {
    for (const auto& f : fields) {
        for (unsigned i = 0; i < f.count; ++i) {
            const auto info = registerInfo(device, pdi, f.reg, i);
            const auto address = f.base + i * f.stride;
            if (!info || info->path != path || info->address != address || info->index != i ||
                info->widthBytes != f.bytes || info->readEffect != f.read ||
                info->writeEffect != f.write) {
                std::fprintf(stderr, "FAIL: path %u address 0x%04X index %u device %u PDI 0x%02X\n",
                             static_cast<unsigned>(path), address, i, static_cast<unsigned>(device),
                             static_cast<unsigned>(pdi));
                ++failures;
            }
        }
        check(!registerInfo(device, pdi, f.reg, f.count), "reject index at end of range");
        check(!registerInfo(device, pdi, f.reg, maxSize), "reject oversized index before scaling");
    }
}

void checkHost(Device device, SpiPdi pdi) {
    const bool upper = pdi == direct;
    const Expected<S> shared[] = {
        {S::ByteTest, upper ? 0x3064u : 0x0064u, 4},
        {S::HwCfg, upper ? 0x3074u : 0x0074u, 4, R::Observe,
         device == Device::Lan9252 ? W::Unavailable : W::Fields},
        {S::IdRev, upper ? 0x3050u : 0x0050u, 4},
        {S::ResetCtl, upper ? 0x31F8u : 0x01F8u, 4, R::Observe, W::Reset},
        {S::PmtCtrl, upper ? 0x3084u : 0x0084u, 4, R::Observe, W::Command},
        {S::IrqCfg, upper ? 0x3054u : 0x0054u, 4, R::Observe, W::Fields},
        {S::IntSts, upper ? 0x3058u : 0x0058u, 4, R::Observe, W::ClearOnOne},
        {S::IntEn, upper ? 0x305Cu : 0x005Cu, 4, R::Observe, W::Fields},
        {S::FreeRun, upper ? 0x309Cu : 0x009Cu, 4},
        {S::GptCfg, upper ? 0x308Cu : 0x008Cu, 4, R::Observe, W::Fields},
        {S::GptCnt, upper ? 0x3090u : 0x0090u, 4}
    };
    verify(device, pdi, RegisterPath::System, shared);
    const Expected<S> indirect[] = {
        {S::CsrCmd, 0x0304, 4, R::Observe, W::Command},
        {S::CsrData, 0x0300, 4, R::Observe, W::Stage},
        {S::PramReadCmd, 0x030C, 4, R::Observe, W::Command},
        {S::PramReadAddrLen, 0x0308, 4, R::Observe, W::Stage},
        {S::PramWriteCmd, 0x0314, 4, R::Observe, W::Command},
        {S::PramWriteAddrLen, 0x0310, 4, R::Observe, W::Stage},
        {S::PramReadData, 0x0000, 4, R::FifoPop, W::Unavailable, 8, 4},
        {S::PramWriteData, 0x0020, 4, R::Unavailable, W::FifoPush, 8, 4}
    };
    if (upper) {
        for (const auto& f : indirect) {
            for (unsigned i = 0; i < f.count; ++i) {
                check(!registerInfo(device, pdi, f.reg, i), "no relocated indirect ports");
            }
        }
    } else {
        verify(device, pdi, RegisterPath::System, indirect);
    }
}

void checkCore(Device device, SpiPdi pdi) {
    const auto path = pdi == compat ? RegisterPath::EscCsr : RegisterPath::EscDirect;
    const bool small = device == Device::Lan9252;
    const auto sm = small ? 4u : 8u;
    const auto fmmu = small ? 3u : 8u;
    const auto clock = small ? W::Unavailable : W::ClockControl;
    const Expected<E> core[] = {
        // Offsets 0 and 0x030C also exist on the compatibility host map.
        {E::Type, 0x0000, 1}, {E::ProcessingErrorCount, 0x030C, 1},
        {E::Revision, 0x0001, 1}, {E::Build, 0x0002, 2}, {E::Features, 0x0008, 2},
        {E::ProductId, 0x0E00, 8}, {E::VendorId, 0x0E08, 8},
        {E::FmmuCount, 0x0004, 1}, {E::SyncManagerCount, 0x0005, 1},
        {E::RamSize, 0x0006, 1}, {E::PortDescriptor, 0x0007, 1},
        {E::StationAddress, 0x0010, 2}, {E::StationAlias, 0x0012, 2, R::Observe, W::Fields},
        {E::WriteRegisterEnable, 0x0020, 1}, {E::WriteRegisterProtection, 0x0021, 1},
        {E::EscWriteEnable, 0x0030, 1}, {E::EscWriteProtection, 0x0031, 1},
        {E::EcatReset, 0x0040, 1}, {E::PhysicalReadWriteOffset, 0x0108, 2},
        {E::DigitalOutputData, 0x0F00, device == Device::Lan9254 ? 4u : 2u},
        {E::GeneralPurposeOutput, 0x0F10, 2, R::Observe, W::Fields},
        {E::GeneralPurposeInput, 0x0F18, 2},
        {E::UserRam, 0x0F80, 1, R::Observe, W::Fields, 128, 1},
        {E::PdiReset, 0x0041, 1, R::Observe, W::Reset},
        {E::PdiControl, 0x0140, 1}, {E::ExtendedPdiConfiguration, 0x0152, 2},
        {E::SyncLatchConfiguration, 0x0151, 1}, {E::EscConfiguration, 0x0141, 1},
        {E::AsicConfiguration, 0x0142, 2}, {E::DlStatus, 0x0110, 2}, {E::DlControl, 0x0100, 4},
        {E::AlControl, 0x0120, 2, R::Acknowledge, W::ClearOnWrite},
        {E::AlStatus, 0x0130, 2, R::Observe, W::Fields},
        {E::AlStatusCode, 0x0134, 2, R::Observe, W::Fields},
        {E::RunLedOverride, 0x0138, 1, R::Observe, W::Fields},
        {E::AlEventRequest, 0x0220, 4}, {E::AlEventMask, 0x0204, 4, R::Observe, W::Fields},
        {E::EcatEventRequest, 0x0210, 2}, {E::EcatEventMask, 0x0200, 2},
        {E::PdiErrorCount, 0x030D, 1},
        {E::RxErrorCount, 0x0300, 2, R::Observe, W::Unavailable, 3, 2},
        {E::ForwardedRxErrorCount, 0x0308, 1, R::Observe, W::Unavailable, 3, 1},
        {E::LostLinkCount, 0x0310, 1, R::Observe, W::Unavailable, 3, 1},
        {E::WatchdogDivider, 0x0400, 2}, {E::PdiWatchdogTime, 0x0410, 2},
        {E::ProcessWatchdogTime, 0x0420, 2}, {E::ProcessWatchdogCount, 0x0442, 1},
        {E::PdiWatchdogCount, 0x0443, 1}, {E::ProcessWatchdogStatus, 0x0440, 2, R::Acknowledge},
        {E::EepromConfiguration, 0x0500, 1}, {E::EepromPdiAccess, 0x0501, 1, R::Observe, W::Fields},
        {E::EepromControlStatus, 0x0502, 2, R::Observe, W::Command},
        {E::EepromAddress, 0x0504, 4, R::Observe, W::Stage},
        {E::EepromData, 0x0508, small ? 4u : 8u, R::Observe, W::Stage},
        {E::MiiControlStatus, 0x0510, 2, R::Observe, W::Command},
        {E::MiiEcatAccess, 0x0516, 1}, {E::MiiPdiAccess, 0x0517, 1, R::Observe, W::Fields},
        {E::MiiPhyAddress, 0x0512, 1, R::Observe, W::Stage},
        {E::MiiRegisterAddress, 0x0513, 1, R::Observe, W::Stage},
        {E::MiiData, 0x0514, 2, R::Observe, W::Stage},
        {E::PhyPortStatus, 0x0518, 1, R::Observe, W::ClearOnWrite, 3, 1},
        {E::SmPhysicalStart, 0x0800, 2, R::Observe, W::Unavailable, sm, 8},
        {E::SmLength, 0x0802, 2, R::Observe, W::Unavailable, sm, 8},
        {E::SmControl, 0x0804, 1, R::Observe, W::Unavailable, sm, 8},
        {E::SmStatus, 0x0805, 1, R::Observe, W::Unavailable, sm, 8},
        {E::SmActivate, 0x0806, 1, R::Acknowledge, W::Unavailable, sm, 8},
        {E::SmPdiControl, 0x0807, 1, R::Observe, W::Fields, sm, 8},
        {E::FmmuLogicalStart, 0x0600, 4, R::Observe, W::Unavailable, fmmu, 16},
        {E::FmmuLength, 0x0604, 2, R::Observe, W::Unavailable, fmmu, 16},
        {E::FmmuLogicalStartBit, 0x0606, 1, R::Observe, W::Unavailable, fmmu, 16},
        {E::FmmuLogicalStopBit, 0x0607, 1, R::Observe, W::Unavailable, fmmu, 16},
        {E::FmmuPhysicalStart, 0x0608, 2, R::Observe, W::Unavailable, fmmu, 16},
        {E::FmmuPhysicalStartBit, 0x060A, 1, R::Observe, W::Unavailable, fmmu, 16},
        {E::FmmuType, 0x060B, 1, R::Observe, W::Unavailable, fmmu, 16},
        {E::FmmuActivate, 0x060C, 1, R::Observe, W::Unavailable, fmmu, 16},
        {E::DcSystemTime, 0x0910, 8, R::Snapshot, clock},
        {E::DcReceiveTime, 0x0900, 4, R::Observe, W::Unavailable, 3, 4},
        {E::DcProcessingTime, 0x0918, 8}, {E::DcTimeOffset, 0x0920, 8, R::Observe, clock},
        {E::DcTimeDelay, 0x0928, 4, R::Observe, clock}, {E::DcTimeDifference, 0x092C, 4},
        {E::DcSpeedStart, 0x0930, 2, R::Observe, clock}, {E::DcSpeedDifference, 0x0932, 2},
        {E::DcTimeFilter, 0x0934, 1, R::Observe, clock},
        {E::DcSpeedFilter, 0x0935, 1, R::Observe, clock},
        {E::DcCyclicControl, 0x0980, 1}, {E::DcActivation, 0x0981, 1, R::Observe, W::ClockControl},
        {E::DcActivationStatus, 0x0984, 1}, {E::DcPulseLength, 0x0982, 2},
        {E::DcSyncStatus, 0x098E, 1, R::Acknowledge, W::Unavailable, 2, 1},
        {E::DcStartTime, 0x0990, 8, R::Observe, W::ClockControl}, {E::DcNextSync1, 0x0998, 8},
        {E::DcCycleTime, 0x09A0, 4, R::Observe, W::ClockControl, 2, 4},
        {E::DcLatchControl, 0x09A8, 1, R::Observe, W::Fields, 2, 1},
        {E::DcLatchStatus, 0x09AE, 1, R::Observe, W::Unavailable, 2, 1},
        {E::DcLatchRisingTime, 0x09B0, 8, R::SnapshotAndAcknowledge, W::Unavailable, 2, 16},
        {E::DcLatchFallingTime, 0x09B8, 8, R::SnapshotAndAcknowledge, W::Unavailable, 2, 16},
        {E::DcEcatBufferChangeTime, 0x09F0, 4, R::Snapshot},
        {E::DcPdiBufferStartTime, 0x09F8, 4, R::Snapshot},
        {E::DcPdiBufferChangeTime, 0x09FC, 4, R::Snapshot}
    };
    verify(device, pdi, path, core);
    const Expected<E> extended[] = {
        {E::PdiConfiguration, 0x0150, 1}, {E::PdiErrorCode, 0x030E, 1},
        {E::ErrLedOverride, 0x0139, 1, R::Observe, W::Fields}
    };
    if (small) {
        for (const auto& f : extended) {
            check(!registerInfo(device, pdi, f.reg), "reserved or undocumented LAN9252 SPI field");
        }
    } else {
        verify(device, pdi, path, extended);
    }
}

void checkPhys(Device device, SpiPdi pdi) {
    // Both instances must preserve the same MII number and a distinct instance index.
    const Expected<P> phys[] = {
        {P::BasicControl, 0, 2, R::Observe, W::Reset, 2},
        {P::BasicStatus, 1, 2, R::ClearLatched, W::Unavailable, 2},
        {P::IdMsb, 2, 2, R::Observe, W::Fields, 2},
        {P::IdLsb, 3, 2, R::Observe, W::Fields, 2},
        {P::Advertisement, 4, 2, R::Observe, W::Fields, 2},
        {P::PartnerAbility, 5, 2, R::Observe, W::Unavailable, 2},
        {P::SymbolErrorCount, 26, 2, R::Observe, W::Unavailable, 2},
        {P::InterruptSource, 29, 2, R::ClearLatched, W::Unavailable, 2},
        {P::InterruptMask, 30, 2, R::Observe, W::Fields, 2},
        {P::SpecialStatus, 31, 2, R::Observe, W::Fields, 2}
    };
    verify(device, pdi, RegisterPath::PhyMii, phys);
}

void checkMap(Device device, SpiPdi pdi) {
    checkHost(device, pdi);
    checkCore(device, pdi);
    checkPhys(device, pdi);
    using O = detail::FieldOwner;
    using D = detail::Direction;
    // Include every representable cast, even a new selector absent from
    // the expected layout arrays. Undefined locations have no rights.
    const auto classify = [&](auto reg, std::size_t index) {
        const auto info = registerInfo(device, pdi, reg, index);
        const auto rule = detail::fieldRule(device, pdi, reg, index);
        if (!info) {
            check(rule.reader == O::Unavailable && rule.writer == O::Unavailable &&
                  !rule.passiveMask, "no rule outside the device map");
            return;
        }
        check(rule.reader != O::Unclassified && rule.writer != O::Unclassified &&
              (rule.reader == O::Unavailable) == (info->readEffect == R::Unavailable) &&
              (rule.writer == O::Unavailable) == (info->writeEffect == W::Unavailable ||
                  FieldSelector{reg} == FieldSelector{P::SpecialStatus}), "missing selector class");
        const auto path = info->path;
        const auto width = info->widthBytes;
        const auto mask = rule.passiveMask;
        if (path == RegisterPath::EscCsr || path == RegisterPath::EscDirect) {
            const auto touches = [&](unsigned first, unsigned end) {
                return info->address < end && (info->address >= first || width > first - info->address);
            };
            const bool small = device == Device::Lan9252;
            check(!touches(0x144,0x146) && !touches(small ? 0x630u : 0x680u,0x700) &&
                  !touches(small ? 0x820u : 0x840u,0x880) && !touches(0x90C,0x910) &&
                  info->address < 0x1000 && width <= 0x1000 - info->address,
                  "reserved gaps and process RAM have no SPI core selectors");
        }
        check(rule.permits(O::Passive, D::Read, path, width, mask) == (rule.reader == O::Passive) &&
              !rule.permits(O::Passive, D::Write, path, width, mask) &&
              !rule.permits(O::Passive, D::Read, path, width + 1u, mask) &&
              !rule.permits(O::Passive, D::Read, path, width, mask ^ 1u) &&
              !rule.permits(O::Passive, D::Read, RegisterPath::Invalid, width, mask) &&
              !rule.permits(O::Reset, D::Read, path, width, mask), "exact read grant");
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS)
        if (pdi == direct) {
            const auto other = detail::fieldRule(device, compat, reg, index);
            check(mask == other.passiveMask, "same passive mask on both maps");
        }
        if (info->readEffect != R::Observe)
#else
        if (pdi == direct || info->readEffect != R::Observe)
#endif
            check(!mask && rule.reader != O::Passive, "no passive grant for this map or effect");
    };
    for (unsigned v = 0; v <= 255; ++v) {
        for (unsigned i = 0; i <= 8; ++i) {
            classify(static_cast<S>(v), i);
            classify(static_cast<E>(v), i);
            classify(static_cast<P>(v), i);
        }
    }
    for (unsigned i = 9; i <= 128; ++i) classify(E::UserRam, i);
    const auto owns = [&](FieldSelector reg, O owner) {
        check(detail::fieldRule(device, pdi, reg, 0).reader == owner, "consuming read owner");
    };
    owns(E::AlControl, O::AlControl);
    owns(E::ProcessWatchdogStatus, O::Watchdog);
    owns(E::SmActivate, O::SmActivation);
    owns(E::DcSyncStatus, O::Sync);
    owns(E::DcLatchRisingTime, O::Latch);
    owns(E::DcLatchFallingTime, O::Latch);
    owns(P::InterruptSource, O::PhyStatus);
    owns(P::BasicStatus, O::PhyStatus);
    owns(S::PramReadData, pdi == direct ? O::Unavailable : O::FifoRead);
    owns(S::PramReadCmd, pdi == direct ? O::Unavailable : O::PramEngine);
    check(detail::fieldRule(device, pdi, E::DcSystemTime, 0).writer ==
              (device == Device::Lan9252 ? O::Unavailable : O::ClockControl) &&
          detail::fieldRule(device, pdi, E::GeneralPurposeOutput, 0).writer == O::Pins &&
          detail::fieldRule(device, pdi, E::UserRam, 127).writer == O::UserRam,
          "write hazards remain assigned separately");
    check(!registerInfo(device, pdi, S{}) && !registerInfo(device, pdi, E{}) &&
              !registerInfo(device, pdi, P{}, 0) && !registerInfo(device, pdi, static_cast<S>(255)) &&
              !registerInfo(device, pdi, static_cast<E>(255)) &&
              !registerInfo(device, pdi, static_cast<P>(255), 0),
          "unknown selectors do not yield a location");
}
} // namespace

int main() {
    checkProfiles();
    for (const auto device : devices) {
        checkMap(device, compat);
        if (device != Device::Lan9252) {
            checkMap(device, direct);
        }
    }
    return failures == 0 ? 0 : 1;
}
