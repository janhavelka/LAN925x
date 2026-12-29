/// @file ConfigArea.h
/// Offline ESC configuration only. No EEPROM access or host interface selection.
#pragma once

#if (defined(LAN925X_ENABLE_CONFIG_AREA) && LAN925X_ENABLE_CONFIG_AREA) || \
    (defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION)

#include "LAN925x/Registers.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>

namespace lan925x {

/// EEPROM words 0 through 7 in increasing byte order, low byte first.
using ConfigImage = std::array<std::uint8_t, 16>;

enum class DigitalOutput : std::uint8_t { FrameEnd = 0, Sync0 = 2, Sync1 = 3 };
/// Frame is SOF on LAN9253/54. LAN9252 pp. 198 and 245 disagree on the edge.
enum class DigitalInput : std::uint8_t { Frame, LatchInRising, Sync0, Sync1 };

struct DigitalIoConfig {
    DigitalOutput output{};
    DigitalInput input{};
    bool resetOnNextOutput{}; ///< Otherwise reset immediately on watchdog expiry.
    bool bidirectional{}; ///< Requires zero outputPairs.
    bool outValidWatchdog{}; ///< WD_TRIG replaces the selected output event.
    bool outValidActiveLow{};
    std::uint16_t outputPairs{}; ///< Bit n drives DIGIO[2n+1:2n]. Upper byte only on LAN9254.
};

struct GpioConfig {
    std::uint8_t outputPairs{}; ///< Bit n drives GPIO[2n+1:2n] when routed.
    std::uint8_t openDrainPairs{};
};

struct MicrochipSpiConfig {
    bool eventStatus{}; ///< All three flags must be clear on LAN9252.
    bool waitActiveHigh{};
    bool waitOpenDrain{};
    GpioConfig gpio{};
};

struct BeckhoffSpiConfig {
    bool lateSample{};
    bool selectActiveHigh{};
    std::uint8_t mode{}; ///< 0 through 3.
    GpioConfig gpio{};
};

struct HbiConfig {
    bool qualifyAle{};
    bool directionEnable{}; ///< Otherwise separate read and write strobes.
    bool selectActiveHigh{};
    bool invertRead{}; ///< Active high RD, or high means write on RD_WR.
    bool writeEnableActiveHigh{};
    bool aleActiveHigh{};
    bool waitActiveHigh{}; ///< This and remaining fields require LAN9253/54.
    bool waitOpenDrain{};
    bool byteEnableActiveHigh{}; ///< Unavailable in indexed mode.
    bool nonPostedWrite{};
    bool delayReadAck{};
};

struct SyncPinConfig {
    SyncDrive drive{};
    bool syncOutput{}; ///< Otherwise LATCH input.
    bool mapToAlEvent{};
};

struct ConfigArea {
    bool deviceEmulation{}; ///< AL Status follows AL Control. Recommended for digital I/O.
    bool enhancedLinkAll{};
    std::uint8_t enhancedLinkPorts{}; ///< Bits 0 through 2.
    std::uint8_t unloadedClockBits{}; ///< Preserve 0141[3:2] in place for exact image comparison.
    std::variant<std::monostate, DigitalIoConfig, MicrochipSpiConfig, BeckhoffSpiConfig, HbiConfig> pdiConfig{};
    std::array<SyncPinConfig, 2> sync{};
    std::uint16_t pulseTicks{}; ///< 10 ns units, zero selects status acknowledgement.
    std::uint16_t stationAlias{};
    bool miLinkDetection{};
    bool errLed{}; ///< LAN9253/54 only.
    bool miWriteRegister9{};
    bool stateRunLed{}; ///< LAN9253/54 only.
};

enum class ConfigStatus : std::uint8_t {
    UnsupportedPdi, WrongPdi, WrongLayout, InvalidField, Reserved, BadChecksum, Different, Match
};

struct ConfigCheck {
    ConfigStatus status{ConfigStatus::UnsupportedPdi};
    bool hasHost{}; ///< For a recognized, matching PDI. False for digital I/O.
    std::uint8_t unloadedClockBits{}; ///< Set image bits that cannot program 0141[3:2].
    std::uint8_t expectedCrc{};
    ConfigImage reserved{}; ///< Set bits in reserved fields, including forbidden selectors.
    ConfigImage differences{}; ///< XOR with the encoded expectation for compareConfigArea.
    [[nodiscard]] bool ok() const noexcept { return status == ConfigStatus::Match; }
};

/// CRC-8 over bytes 0..13. Independent of part, layout and image validity.
[[nodiscard]] std::uint8_t configCrc(const ConfigImage& image) noexcept;

/// Declare the expected raw PDI Control code independently of the bytes.
/// Encode and decode leave the output untouched on failure.
[[nodiscard]] ConfigCheck encodeConfigArea(Device device, std::uint8_t pdi,
                                           const ConfigArea& fields, ConfigImage& image) noexcept;
[[nodiscard]] ConfigCheck decodeConfigArea(Device device, std::uint8_t pdi,
                                           const ConfigImage& image, ConfigArea& fields) noexcept;
[[nodiscard]] ConfigCheck compareConfigArea(Device device, std::uint8_t pdi,
                                            const ConfigArea& expected, const ConfigImage& image) noexcept;

/// Physical package pin for one DIGIO signal in PDI 04h, independent of direction.
[[nodiscard]] std::optional<std::uint8_t> digitalPin(Device device, std::size_t signal) noexcept;

} // namespace lan925x

#endif
