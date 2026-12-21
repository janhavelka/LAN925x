/// @file RamBudget.h
/// Checked arithmetic for a packed image and a four-block memory layout.
#pragma once

#include "LAN925x/Capabilities.h"

#include <cstddef>
#include <cstdint>

namespace lan925x {

/// Size one packed image. All data sizes are bytes. A zero factor means an
/// empty payload plus overhead. Return false and clear result on overflow.
[[nodiscard]] bool processImageBytes(std::size_t channels,
                                     std::size_t samplesPerChannel,
                                     std::size_t bytesPerSample,
                                     std::size_t overheadBytes,
                                     std::size_t& result) noexcept;

/// Directions are relative to the MainDevice. Each nonempty block uses one
/// SyncManager. Include headers and per-image padding in each block size.
struct RamRequest {
    std::size_t mailboxOutBytes = 0; ///< One mailbox to the node.
    std::size_t mailboxInBytes = 0;  ///< One mailbox from the node.
    std::size_t outputBytes = 0;     ///< One command image to the node.
    std::size_t inputBytes = 0;      ///< One measurement image from the node.
    std::size_t paddingBytes = 0;    ///< One fixed reservation outside the images.
};

/// Outcome of an offline capacity calculation.
enum class BudgetStatus : std::uint8_t {
    UnknownDevice, ///< No resource profile exists for this selection.
    Overflow,      ///< The total exceeds the range of std::size_t.
    OverCapacity,  ///< The total is representable but exceeds device resources.
    Fits           ///< The counted resources fit the selected device.
};

/// UnknownDevice and Overflow clear all counts. OverCapacity retains the
/// required bytes and manager count but reports no remaining space.
struct RamBudget {
    BudgetStatus status = BudgetStatus::UnknownDevice; ///< Check before using counts.
    std::size_t requiredBytes = 0; ///< All copies and fixed reservations.
    std::size_t remainingBytes = 0; ///< Free bytes on success.
    std::uint8_t syncManagersUsed = 0; ///< Number of nonempty blocks.

    /// True for a successful calculation, including an exact fit.
    [[nodiscard]] constexpr bool fits() const noexcept {
        return status == BudgetStatus::Fits;
    }
};

/// Count single-buffer mailboxes and triple-buffer cyclic data (ETG.2200).
/// Check addressing, legal lengths, FMMU mappings, mailbox protocol rules
/// and timing independently.
[[nodiscard]] RamBudget ramBudget(Device device, const RamRequest& request) noexcept;

} // namespace lan925x
