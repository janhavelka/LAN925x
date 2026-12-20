#pragma once

#include "LAN925x/Capabilities.h"

#include <cstddef>
#include <cstdint>

namespace lan925x {

// Size one packed image. All data sizes are bytes. A zero factor means an
// empty payload plus overhead. On arithmetic overflow return false and zero.
[[nodiscard]] bool processImageBytes(std::size_t channels,
                                     std::size_t samplesPerChannel,
                                     std::size_t bytesPerSample,
                                     std::size_t overheadBytes,
                                     std::size_t& result) noexcept;

// Directions are relative to the MainDevice. Each nonempty block uses one
// SyncManager. Specify each complete mailbox or process image once. Include
// headers and per-image padding in those sizes. paddingBytes adds one fixed
// reservation for address gaps or other RAM outside the buffered images.
struct RamRequest {
    std::size_t mailboxOutBytes = 0;
    std::size_t mailboxInBytes = 0;
    std::size_t outputBytes = 0;
    std::size_t inputBytes = 0;
    std::size_t paddingBytes = 0;
};

enum class BudgetStatus : std::uint8_t {
    UnknownDevice,
    Overflow,
    OverCapacity,
    Fits
};

struct RamBudget {
    BudgetStatus status = BudgetStatus::UnknownDevice;
    std::size_t requiredBytes = 0;
    std::size_t remainingBytes = 0;
    std::uint8_t syncManagersUsed = 0;

    [[nodiscard]] constexpr bool fits() const noexcept {
        return status == BudgetStatus::Fits;
    }
};

// Standard single-buffer mailboxes and triple-buffer cyclic data (ETG.2200).
// UnknownDevice and Overflow clear all counts. OverCapacity retains the
// required bytes and manager count but reports no remaining space.
// A fit only checks this budget. Addressing, legal lengths, FMMU mappings,
// mailbox protocol rules and timing still need independent validation.
[[nodiscard]] RamBudget ramBudget(Device device, const RamRequest& request) noexcept;

} // namespace lan925x
