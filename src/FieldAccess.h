#pragma once

#include "LAN925x/Controller.h"

namespace lan925x::detail {

[[nodiscard]] bool validAlStatus(std::uint32_t value) noexcept;

// An owner identifies the operation responsible for a field. Assignment
// alone never enables that operation, especially on mixed write registers.
enum class FieldOwner {
    Unclassified, Unavailable, Passive, HardwareConfig, Reset, Power, HostIrq,
    Timer, Csr, PramEngine, FifoRead, FifoWrite, Configuration, Identity,
    Link, AlControl, AlStatus, Pins, Events, Diagnostics, Watchdog, Eeprom,
    Mii, PhyStatus, PhyConfig, Mapping, SmActivation, SmControl, ClockSample,
    ClockControl, Sync, Latch, UserRam
};

enum class Direction { Read, Write };

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
// Unlike the SPI catalog, HBI exposes this byte even on LAN9252
// (DS00001909A p. 246, DS00003421B p. 316, DS00003422B p. 337).
inline constexpr RegisterInfo hbiConfiguration{RegisterPath::EscCsr, 0x150, 1, 0,
                                                ReadEffect::Observe, WriteEffect::Unavailable};
#endif

// registerInfo checks the device and PDI. Gate the resulting route on the build.
constexpr bool corePath(RegisterPath path) noexcept {
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    if (path == RegisterPath::EscDirect) return true;
#endif
    return path == RegisterPath::EscCsr;
}

// Preserve both public size_t and private uint32_t widths until validated.
constexpr std::uint32_t csrMask(std::uintmax_t width) noexcept {
    return width == 1 ? 0xFFu : width == 2 ? 0xFFFFu : width == 4 ? 0xFFFFFFFFu : 0u;
}

struct FieldRule {
    RegisterInfo field{};
    FieldOwner reader{FieldOwner::Unavailable};
    FieldOwner writer{FieldOwner::Unavailable};
    std::uint32_t passiveMask{};

    // Match the entire bus access. Only User RAM permits combining
    // adjacent byte selectors or updating part of the selected bits.
    [[nodiscard]] bool permits(FieldOwner operation, Direction direction, RegisterPath route,
                               std::size_t width, std::uint32_t mask) const noexcept;
};

[[nodiscard]] FieldRule fieldRule(Device device, SpiPdi pdi, FieldSelector reg,
                                  std::size_t index) noexcept;

// A passive observation may revoke, but can never establish, readiness.
[[nodiscard]] bool contradictsStartup(Device device, const StartupBoard& board,
                                      EscRegister reg, std::uint32_t value,
                                      bool productStraps = false,
                                      SpiPdi pdi = SpiPdi::Compatibility) noexcept;

} // namespace lan925x::detail
