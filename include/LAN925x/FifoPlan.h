/// @file FifoPlan.h
/// Offline sizing for a single fixed-address compatibility FIFO command.
#pragma once

#include "LAN925x/HostProbe.h"

#include <algorithm>

namespace lan925x {

/// Direction from the MCU's perspective.
enum class FifoDirection : std::uint8_t { Read, Write };

/// Extended access also requires LAN925X_ENABLE_UPPER_FIFO_WINDOW on 53/54.
enum class FifoWindow : std::uint8_t { Lower, ExtendedUnverified };

/// Check only the address range for compatibility FIFO access.
[[nodiscard]] bool fitsFifoWindow(Device device, FifoWindow window, std::size_t address,
                                  std::size_t length) noexcept;

/// A slice of a logical image, independent of the FIFO command's wire header.
struct FifoBurst {
    std::size_t words{}; ///< Complete DWORDs clocked, including edge lanes.
    std::size_t wireBytes{}; ///< Total bytes in the required full-duplex session.
    std::size_t firstLane{}; ///< Leading lanes to skip or zero in this burst.
    std::size_t imageOffset{}; ///< Logical byte offset from the original start.
    std::size_t imageBytes{}; ///< Valid bytes in this burst. Ignore or zero trailing lanes.
};

/// Size one possible burst from a fresh availability count. No I/O or authorization.
/// Pass the original byte range and the number of whole FIFO words already moved.
/// An empty result means no legal burst (including no credit or an exhausted image).
/// See DS00001909A pp. 210–213,
/// DS00003421B pp. 278–281 and DS00003422B pp. 299–302.
[[nodiscard]] inline std::optional<FifoBurst> planWindowBurst(
        const SpiProfile& profile, FifoWindow window, FifoDirection direction, std::size_t address,
        std::size_t length, std::size_t wordsDone, std::size_t credits,
        std::size_t maxWireBytes) noexcept {
    const auto readSize = hostReadBytes(profile);
    if (!readSize || profile.pdi != SpiPdi::Compatibility ||
        (direction != FifoDirection::Read && direction != FifoDirection::Write) ||
        !fitsFifoWindow(profile.device, window, address, length) ||
        !credits || credits > 16) return std::nullopt;

    // At most 64 data bytes. A FASTREAD length always fits one byte on 53/54.
    const std::size_t header = direction == FifoDirection::Read ? readSize - 4 : 3;
    const auto leading = address & std::size_t{3};
    const auto total = (leading + length + 3) / 4;
    if (wordsDone >= total || maxWireBytes < header + 4) return std::nullopt;
    const auto words = (std::min)({total - wordsDone, credits, (maxWireBytes - header) / 4});
    const auto offset = wordsDone ? 4 * wordsDone - leading : 0;
    const auto skip = wordsDone ? 0 : leading;
    return FifoBurst{words, header + 4 * words, skip, offset,
                     (std::min)(length - offset, 4 * words - skip)};
}

/// Original sizing interface. Always use the undisputed lower 4 KiB.
[[nodiscard]] inline std::optional<FifoBurst> planFifoBurst(
        const SpiProfile& profile, FifoDirection direction, std::size_t address,
        std::size_t length, std::size_t wordsDone, std::size_t credits,
        std::size_t maxWireBytes) noexcept {
    return planWindowBurst(profile, FifoWindow::Lower, direction, address, length,
                           wordsDone, credits, maxWireBytes);
}

} // namespace lan925x
