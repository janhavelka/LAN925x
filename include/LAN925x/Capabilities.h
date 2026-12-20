#pragma once

#include <cstdint>

namespace lan925x {

// Application-selected part names. Values are not wire or register IDs.
enum class Device : std::uint8_t { Lan9252 = 1, Lan9253, Lan9254 };

struct Capabilities {
    std::uint16_t processRamBytes;
    std::uint8_t syncManagers;
    std::uint8_t fmmus;
    std::uint8_t integratedPhys;
    bool directSpi;
    bool eepromEmulation;
};

// Returns a read-only static record or nullptr for any unrecognized value.
// Describes the silicon. Actual PDI, wiring and enabled modes are board-specific.
[[nodiscard]] const Capabilities* capabilities(Device device) noexcept;

} // namespace lan925x
