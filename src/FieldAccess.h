#pragma once

#include "LAN925x/Controller.h"

namespace lan925x::detail {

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

struct FieldRule {
    RegisterInfo field{};
    FieldOwner reader{FieldOwner::Unavailable};
    FieldOwner writer{FieldOwner::Unavailable};
    std::uint32_t passiveMask{};

    // Only the reviewed read grants exist. Match the entire bus access,
    // even if just one bit of the result will be reported.
    [[nodiscard]] bool permits(FieldOwner operation, Direction direction, RegisterPath route,
                               std::size_t width, std::uint32_t mask) const noexcept;
};

[[nodiscard]] FieldRule fieldRule(Device device, SpiPdi pdi, FieldSelector reg,
                                  std::size_t index) noexcept;

// A passive observation may revoke, but can never establish, readiness.
[[nodiscard]] bool contradictsStartup(Device device, const StartupBoard& board,
                                      EscRegister reg, std::uint32_t value) noexcept;

} // namespace lan925x::detail
