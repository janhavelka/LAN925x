/// @file Capabilities.h
/// Silicon resources for offline planning.
#pragma once

#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES && \
    (!defined(LAN925X_ENABLE_DIRECT_SPI) || !LAN925X_ENABLE_DIRECT_SPI)
#error LAN925X_ENABLE_DIRECT_RATES requires LAN925X_ENABLE_DIRECT_SPI
#endif
#if defined(LAN925X_ENABLE_PHY_EEE_WRITE) && LAN925X_ENABLE_PHY_EEE_WRITE && \
    (!defined(LAN925X_ENABLE_PHY_MMD) || !LAN925X_ENABLE_PHY_MMD)
#error LAN925X_ENABLE_PHY_EEE_WRITE requires LAN925X_ENABLE_PHY_MMD
#endif

#include <cstdint>

/// Portable LAN925x helpers. No hardware access or global bus state.
namespace lan925x {

/// Application-selected part names. These values have no wire encoding.
enum class Device : std::uint8_t {
    Lan9252 = 1, ///< LAN9252
    Lan9253,     ///< LAN9253
    Lan9254      ///< LAN9254
};

/// Silicon limits. The board and loaded configuration determine usable modes.
struct Capabilities {
    std::uint16_t processRamBytes; ///< Total process RAM in bytes.
    std::uint8_t syncManagers;     ///< Independent SyncManagers.
    std::uint8_t fmmus;            ///< Fieldbus memory management units.
    std::uint8_t integratedPhys;   ///< On-chip Ethernet transceivers.
    bool directSpi;                ///< Silicon supports the direct SPI map.
    bool eepromEmulation;          ///< An MCU can emulate the configuration EEPROM.
};

/// Return a read-only static record or nullptr for any unrecognized value.
/// A match gives no evidence about the fitted device, revision or enabled PDI.
[[nodiscard]] const Capabilities* capabilities(Device device) noexcept;

} // namespace lan925x
