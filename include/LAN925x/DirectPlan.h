/// @file DirectPlan.h
/// Offline sizing and internal wait checks for one direct core or RAM command.
#pragma once

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI

#include "LAN925x/HostProbe.h"

#include <array>

namespace lan925x {

enum class DirectCommand : std::uint8_t { FastRead, Read, ByteWrite, DwordWrite };
enum class DirectAddress : std::uint8_t { Fixed = 0, Increment = 1, Decrement = 2 };
enum class DirectWait : std::uint8_t { Continuous, WaitAck, Pause };

struct DirectDummies {
    std::uint8_t initial{}, withinDword{}, betweenDwords{};
};

struct DirectRequest {
    DirectCommand command{};
    std::size_t address{}; ///< Unencoded ESC offset. System registers use the host path.
    std::size_t length{}; ///< Valid payload bytes only.
    DirectAddress progression{DirectAddress::Increment};
    DirectWait wait{DirectWait::Continuous};
    std::optional<DirectDummies> dummies{}; ///< Omit for the instruction's reset counts.
};

enum class DirectStatus : std::uint8_t {
    InvalidProfile, InvalidCommand, InvalidLength, InvalidWindow, UnsupportedWait,
    UnsupportedDummies, InsufficientClocks, OutsideStaticProfile, FrameTooLarge, Ready
};

/// One constraint between sampling edges. Zeroes denote an absent interval.
struct DirectInterval {
    std::uint32_t clocks{}, requiredNs{};
    [[nodiscard]] bool fits(std::uint32_t clockHz) const noexcept;
};

struct DirectPlan {
    DirectStatus status{DirectStatus::InvalidProfile};
    DirectInterval first{}, following{}, finalPartial{}; ///< Last interval is for DWORD writes only.
    std::uint32_t idleNs{}; ///< Minimum CS inactive after success, including pin minimum.
    std::array<std::uint8_t, 4> header{}; ///< Opcode, encoded address and optional length.
    std::size_t headerBytes{}, dummyBytes{}, padBytes{}, wireBytes{};
    [[nodiscard]] bool ready() const noexcept { return status == DirectStatus::Ready; }
};

/// No I/O or field authorization. Only Ready supplies framing. Timing diagnostics
/// also cover READ and rates outside the 10-12 MHz static FASTREAD/write profile.
[[nodiscard]] DirectPlan planDirect(const SpiProfile& profile, DirectRequest request,
                                    std::size_t maxWireBytes) noexcept;

} // namespace lan925x
#endif
