/// @file DirectPlan.h
/// Offline sizing and internal wait checks for one direct core or RAM command.
#pragma once

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI

#include "LAN925x/HostProbe.h"

#include <array>

namespace lan925x {

enum class DirectCommand : std::uint8_t { FastRead, Read, ByteWrite, DwordWrite };
enum class DirectAddress : std::uint8_t { Fixed = 0, Increment = 1, Decrement = 2 };

struct DirectDummies {
    std::uint8_t initial{}, withinDword{}, betweenDwords{};
};

struct DirectRequest {
    DirectCommand command{};
    std::size_t address{}; ///< Unencoded ESC offset. System registers use the host path.
    std::size_t length{}; ///< Valid payload bytes only.
    DirectAddress progression{DirectAddress::Increment};
    DirectWait wait{DirectWait::Continuous}; ///< Default inherits the profile. Explicit waits must agree.
    std::optional<DirectDummies> dummies{}; ///< If supplied, must match the selected profile.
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
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    std::uint8_t lengthHigh{}; ///< If nonzero, send immediately after the headerBytes in header.
    DirectDummies counts{}; ///< Initial (also dummyBytes), within and between DWORDs.
    DirectWait wait{}; ///< Selected by the profile.
    std::uint32_t waitUs{}; ///< Two ticks per internal stop, excluding the posted-write hold.
    /// Wire bytes in a zero-based slice, or zero past the end.
    [[nodiscard]] std::size_t segmentBytes(std::size_t index) const noexcept;
#endif
};

#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
/// Wire encoding only. The second byte is absent when zero. A valid
/// length grants neither an address range nor access to any field.
struct DirectLength { std::uint8_t first{}, second{}; };
[[nodiscard]] std::optional<DirectLength> encodeDirectLength(std::size_t bytes) noexcept;

struct DirectCounts {
    DirectDummies read{}, fastRead{1,0,0}, write{};
};
struct DirectConfig {
    DirectCounts counts{};
    std::array<std::uint8_t,40> frame{}; ///< SETCFG opcode and 39 count bytes.
};

/// Offline only. Choose or check continuous counts for the selected
/// instruction pair. A lane profile also sets SQI counts automatically.
/// READ remains serial-only and unavailable above 30 MHz.
[[nodiscard]] std::optional<DirectConfig> planDirectConfig(const SpiProfile& profile,
    std::size_t maxWireBytes, std::optional<DirectCounts> proposed = {}) noexcept;
#endif

/// No I/O or field authorization. Only Ready supplies framing. Timing diagnostics
/// also cover READ and rates outside the 10-12 MHz static FASTREAD/write profile.
[[nodiscard]] DirectPlan planDirect(const SpiProfile& profile, DirectRequest request,
                                    std::size_t maxWireBytes) noexcept;

} // namespace lan925x
#endif
