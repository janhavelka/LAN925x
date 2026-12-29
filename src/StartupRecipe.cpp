#include "LAN925x/StartupRecipe.h"
#include "FieldAccess.h"

#include <iterator>

namespace lan925x {
namespace {
using E = EscRegister;
using S = StartupStatus;

// PDI Control first. Interpret 0150 only once the SPI mode is known.
// Product ID is a logical 64-bit register. Read only the two required pairs.
constexpr E order[]{
    E::PdiControl, E::EscConfiguration, E::PdiConfiguration,
    E::ExtendedPdiConfiguration,
    E::DlStatus, E::EepromControlStatus,
    E::Type, E::Revision, E::Build, E::FmmuCount, E::SyncManagerCount, E::RamSize,
    E::ProductId, E::ProductId
};

bool skip(Device device, bool parallel, E field) noexcept {
    return !parallel && (field == E::ExtendedPdiConfiguration ||
                         (field == E::PdiConfiguration && device == Device::Lan9252));
}

std::optional<StartupRead> checkFor(Device device, SpiPdi pdi, const StartupBoard& board,
                                    E reg, bool straps = false) noexcept {
    const auto info = registerInfo(device, pdi, reg);
    if (!info || info->readEffect != ReadEffect::Observe)
        return std::nullopt;
    const auto* part = capabilities(device);
    const bool first = device == Device::Lan9252;
    const bool large = board.addressBytes == 2;
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    const bool emulation = board.emulationSelector.has_value();
#else
    constexpr bool emulation = false;
#endif
    StartupRead read{info->path, info->address, info->widthBytes,
                     static_cast<std::uint16_t>(info->widthBytes == 1 ? 0xFF : 0xFFFF), 0};
    switch (reg) {
    case E::PdiControl: read.expected = static_cast<std::uint8_t>(pdi); break;
    case E::EscConfiguration: read.mask = 0; break;
    case E::PdiConfiguration:
        read.mask = detail::beckhoff(pdi) ? 0x33 : 7;
        read.expected = *board.spiConfiguration;
        break;
    case E::DlStatus: read.mask = read.expected = 1; break;
    case E::EepromControlStatus:
        read.mask = emulation ? 0xB820 : 0x98A0;
        read.expected = emulation ? 0x20 : large ? 0x80 : 0;
        break;
    case E::Type: read.expected = 0xC0; break;
    case E::Revision: read.expected = first ? 2 : 3; break;
    case E::Build: break; // Both build bytes must be zero.
    case E::FmmuCount: read.expected = part->fmmus; break;
    case E::SyncManagerCount: read.expected = part->syncManagers; break;
    case E::RamSize: read.expected = part->processRamBytes / 1024; break;
    case E::ProductId:
        read.widthBytes = 2;
        if (straps) {
            // DS00001909A note 40, DS00003421B/3422B note 44. On 53/54
            // EESCL and EESDA must sample high. EE_EMUL0 shares E2PSIZE.
            read.address += 4;
            unsigned emulationStraps = 4;
            read.mask = emulation ? 0xEF : first ? 0x07 : 0xEB;
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
            if (emulation) {
                const unsigned selector = *board.emulationSelector;
                emulationStraps |= (selector << 5) | ((selector & 1u) << 3);
                if (selector == 2) {
                    read.mask |= 0x10;
                    if (board.emulationAleHigh) emulationStraps |= 0x10;
                }
            }
#endif
            const auto size = emulation ? emulationStraps : first ? (large ? 4 : 0) : (large ? 0xE8 : 0xC0);
            read.expected = static_cast<std::uint16_t>(size | *board.chipMode);
        } else {
            read.expected = *board.siliconRevision;
        }
        break;
    default: return std::nullopt;
    }
    return read;
}
} // namespace

bool detail::contradictsStartup(Device device, const StartupBoard& board,
                                EscRegister reg, std::uint32_t value, bool productStraps,
                                SpiPdi pdi) noexcept {
    // The recipe checks chip mode through Product ID. A later descriptor
    // must agree with those straps (pp. 229/299/320), even on a single read.
    if (reg == E::PortDescriptor) return value != ((*board.chipMode & 2) ? 0x3Fu : 0x1Fu);
    // Product ID has one startup check in each aligned DWORD.
    const auto read = checkFor(device, pdi, board, reg, productStraps);
    return read && (value & read->mask) != read->expected;
}

std::string_view pdiName(Device device, std::uint8_t value) noexcept {
    // PDI Control, DS00001909A p. 242, DS00003421B p. 311, DS00003422B p. 332.
    constexpr std::string_view unknown = "undocumented";
    if (!capabilities(device)) return unknown;
    const bool first = device == Device::Lan9252;
    switch (value) {
    case 0x00: return "unloaded";
    case 0x04: return "digital I/O";
    case 0x05: return first ? unknown : "Beckhoff SPI";
    case 0x80: return "Microchip SPI compatibility";
    case 0x82: return first ? unknown : "Microchip SPI direct";
    default: break;
    }
    constexpr std::string_view parallel[]{
        "HBI multiplexed one-phase 8-bit", "HBI multiplexed one-phase 16-bit",
        "HBI multiplexed two-phase 8-bit", "HBI multiplexed two-phase 16-bit",
        "HBI indexed 8-bit", "HBI indexed 16-bit",
        "HBI demultiplexed 8-bit", "HBI demultiplexed 16-bit",
        "direct HBI multiplexed one-phase 8-bit", "direct HBI multiplexed one-phase 16-bit",
        "direct HBI multiplexed two-phase 8-bit", "direct HBI multiplexed two-phase 16-bit",
        "direct HBI indexed 8-bit", "direct HBI indexed 16-bit",
        "direct HBI demultiplexed 8-bit", "direct HBI demultiplexed 16-bit"
    };
    if (value < 0x88 || value > 0x97 || (first && value >= 0x90) ||
        (device != Device::Lan9254 && (value & 7) >= 6)) return unknown;
    return parallel[value - 0x88];
}

StartupRecipe::StartupRecipe(const SpiProfile& profile, StartupBoard board,
                             std::uint16_t pollLimit) noexcept
    : device_(profile.device), pdi_(profile.pdi), board_(board), limit_(pollLimit) {
    const bool first = device_ == Device::Lan9252;
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    if (board.emulationSelector) {
        const auto boot = emulationBootPdi(device_, *board.emulationSelector);
        if (profile.externalEepromDefaults || board.addressBytes || !boot ||
            !detail::emulationPdiMatches(boot, static_cast<std::uint8_t>(pdi_))) return;
        auto framing = profile;
        framing.externalEepromDefaults = true;
        auto normal = board;
        normal.emulationSelector.reset();
        normal.addressBytes = 1;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (profile.lanes != LaneFormat::Serial) return;
#endif
        result_ = StartupRecipe(framing, normal, limit_).result();
        return;
    }
#endif
    if (detail::beckhoff(pdi_)) {
        const auto config = board.spiConfiguration.value_or(0xFF);
        if (limit_ && hostReadBytes(profile) && board.siliconRevision && board.chipMode &&
            *board.chipMode <= 3 && (board.addressBytes == 1 || board.addressBytes == 2) &&
            !(config & ~0x33u) && (config & 3u) == profile.mode) result_.status = S::Pending;
        return;
    }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (pdi_ == SpiPdi::Direct) {
        // Validate the post-discovery format. Startup checks actual port capacity.
        const auto firstRead = planDirect(profile, {DirectCommand::FastRead, 0x140, 1}, 40);
        result_.directStatus = firstRead.status;
        if (!firstRead.ready()) return;
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        if (profile.directWait == DirectWait::WaitAck &&
            (board.spiConfiguration.value_or(0) & 3) != static_cast<unsigned>(profile.segments->pin)) {
            result_.directStatus = DirectStatus::UnsupportedWait;
            return;
        }
#endif
    }
#else
    if (pdi_ != SpiPdi::Compatibility) return;
#endif
    if (!limit_ || !hostReadBytes(profile) ||
        !board.siliconRevision || !board.chipMode || *board.chipMode > 3 ||
        (first && *board.chipMode == 1) ||
        (board.addressBytes != 1 && board.addressBytes != 2) ||
        (first ? board.spiConfiguration.has_value() : board.spiConfiguration.value_or(8) > 7)) return;
    result_.status = S::Pending;
}

std::optional<StartupRead> StartupRecipe::next() const noexcept {
    if (result_.status != S::Pending) return std::nullopt;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (const auto field = parallelCheck(order[step_])) return field;
#endif
    return checkFor(device_, pdi_, board_, order[step_], step_ == std::size(order) - 1);
}

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
std::optional<std::uint16_t> StartupRecipe::directBytes(const SpiProfile& profile,
                                                         std::size_t capacity, bool skipCurrent) const noexcept {
    std::size_t total{};
    for (std::size_t i = step_ + unsigned(skipCurrent); i < std::size(order); ++i) {
        if (order[i] == E::ExtendedPdiConfiguration) continue;
        const auto field = checkFor(device_, pdi_, board_, order[i], i + 1 == std::size(order));
        if (!field) return std::nullopt;
        const auto plan = planDirect(profile, {DirectCommand::FastRead, field->address, field->widthBytes},
                                     capacity);
        if (!plan.ready()) return std::nullopt;
        total += plan.wireBytes;
    }
    return static_cast<std::uint16_t>(total); // At most 13 frames of up to 32 bytes.
}
#endif

std::uint8_t StartupRecipe::minimumReads() const noexcept {
    if (result_.status != S::Pending) return 0;
    bool parallel = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    parallel = parallelPdi_ != 0;
#endif
    std::uint8_t remaining{};
    for (std::size_t i = step_; i < std::size(order); ++i)
        if (!skip(device_, parallel, order[i])) ++remaining;
    return remaining;
}

StartupStatus StartupRecipe::observe(RegisterPath path, std::uint16_t address,
                                     std::uint8_t widthBytes, std::uint32_t value) noexcept {
    auto& r = result_;
    if (r.status == S::Matched) return r.status = S::InvalidSample;
    if (r.status != S::Pending) return r.status;
    const auto read = next();
    if (!read) return r.status = S::InvalidDeclaration;
    r.field = *read;
    r.value = value;
    if (path != read->path || address != read->address || widthBytes != read->widthBytes ||
        value > (widthBytes == 1 ? 0xFFu : 0xFFFFu)) return r.status = S::InvalidSample;

    switch (order[step_]) {
    case E::PdiControl: r.pdi = pdiName(device_, static_cast<std::uint8_t>(value)); break;
    case E::EscConfiguration: r.deviceEmulation = (value & 1) != 0; break;
    case E::DlStatus:
        // Decide on a pair. An unfinished load can leave DL bit 0 clear.
        r.dlStatus = static_cast<std::uint16_t>(value);
        ++step_;
        return S::Pending;
    case E::EepromControlStatus:
        r.eepromStatus = static_cast<std::uint16_t>(value);
        ++r.polls;
        if (value & 0x8000) {
            if (r.polls == limit_) return r.status = S::BusyLimit;
            --step_; // Refresh DL Status before the next status word.
            return S::Pending;
        }
        if (!(*r.dlStatus & 1)) {
            r.field = *checkFor(device_, pdi_, board_, E::DlStatus);
            r.value = *r.dlStatus;
            return r.status = S::Mismatch;
        }
        break;
    case E::ProductId:
        if (step_ == std::size(order) - 1) r.straps = static_cast<std::uint16_t>(value);
        break;
    default: break;
    }
    if ((value & read->mask) != read->expected) return r.status = S::Mismatch;
    ++step_;
    if (step_ == std::size(order)) return r.status = S::Matched;
    bool parallel = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    parallel = parallelPdi_ != 0;
#endif
    while (skip(device_, parallel, order[step_])) ++step_;
    return S::Pending;
}

} // namespace lan925x
