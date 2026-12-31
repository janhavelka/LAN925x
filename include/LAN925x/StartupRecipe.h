/// @file StartupRecipe.h
/// Offline validation of ESC observations after host identification.
#pragma once

#include "LAN925x/HostProbe.h"
#include "LAN925x/DirectPlan.h"
#include "LAN925x/ParallelBus.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace lan925x {

/// Exact board expectations. Zero is a value, never a wildcard.
struct StartupBoard {
    std::optional<std::uint16_t> siliconRevision{}; ///< Product ID, independent of SpiProfile::revision.
    std::optional<std::uint8_t> chipMode{}; ///< Sampled CHIP_MODE[1:0].
    std::optional<std::uint8_t> addressBytes{}; ///< One or two external EEPROM address bytes.
    std::optional<std::uint8_t> spiConfiguration{}; ///< 53/54 0150h. Microchip bits 2:0, Beckhoff bits 5:4 and 1:0.
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    std::optional<std::uint8_t> emulationSelector{}; ///< Declared EE_EMUL[2:0], 0–5.
    bool emulationAleHigh{}; ///< EE_EMUL_ALELO_POL for selector 2 only.
#endif
};

#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
/// Raw bootstrap PDI from Table 13-3, independent of transport build options.
[[nodiscard]] std::uint8_t emulationBootPdi(Device device, std::uint8_t selector) noexcept;
namespace detail {
[[nodiscard]] bool emulationPdiMatches(std::uint8_t boot, std::uint8_t loaded) noexcept;
}
#endif

/// Name even an unsupported mode for diagnostics. Unknown part or encoding gives "undocumented".
[[nodiscard]] std::string_view pdiName(Device device, std::uint8_t value) noexcept;

/// One required observation. Addresses are ESC byte offsets. A zero mask still requires a read.
struct StartupRead {
    RegisterPath path{};
    std::uint16_t address{};
    std::uint8_t widthBytes{};
    std::uint16_t mask{};
    std::uint16_t expected{};
};

enum class StartupStatus : std::uint8_t {
    InvalidDeclaration, Pending, InvalidSample, Mismatch, BusyLimit, Matched
};

struct StartupResult {
    StartupStatus status{StartupStatus::InvalidDeclaration};
    StartupRead field{}; ///< Last check or required field on an invalid sample.
    std::optional<std::uint32_t> value{}; ///< Raw sample for that check.
    std::string_view pdi{}; ///< Empty until PDI Control is present.
    std::optional<bool> deviceEmulation{}; ///< ESC Configuration bit 0, independent of EEPROM emulation.
    std::optional<std::uint16_t> dlStatus{};
    std::optional<std::uint16_t> eepromStatus{}; ///< Latest word including command and historical errors.
    std::optional<std::uint16_t> straps{}; ///< Complete Product ID bits 47:32.
    std::uint16_t polls{}; ///< Number of EEPROM status words consumed.
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    std::optional<DirectStatus> directStatus{}; ///< Direct profile admission, independent of the transcript.
#endif
};

/// One transcript, no port, no access grant. The caller must separately match ID_REV.
/// At most 10 (52) or 11 (53/54) fixed reads on SPI and 12 on parallel HBI,
/// plus two per allowed status poll.
class StartupRecipe {
public:
    StartupRecipe(const SpiProfile& profile, StartupBoard board, std::uint16_t pollLimit) noexcept;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    StartupRecipe(const ParallelProfile& profile, std::uint16_t designRevision,
                  StartupBoard board, std::uint16_t pollLimit) noexcept;
#endif

    /// A step is available only while Pending. Inspect status to distinguish failure from completion.
    [[nodiscard]] std::optional<StartupRead> next() const noexcept;

    /// Fields still required for a match assuming the next EEPROM sample is idle.
    [[nodiscard]] std::uint8_t minimumReads() const noexcept;

    /// Supply exactly one complete, zero-extended little-endian field. Failure is terminal.
    [[nodiscard]] StartupStatus observe(RegisterPath path, std::uint16_t address,
                                        std::uint8_t widthBytes, std::uint32_t value) noexcept;

    [[nodiscard]] const StartupResult& result() const noexcept { return result_; }

private:
    friend class Controller;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    // Reserve all remaining direct frames through an idle EEPROM sample.
    std::optional<std::uint16_t> directBytes(const SpiProfile& profile, std::size_t capacity,
                                              bool skipCurrent) const noexcept;
#endif
    Device device_;
    SpiPdi pdi_;
    StartupBoard board_;
    std::uint16_t limit_;
    std::uint8_t step_{};
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    std::optional<StartupRead> parallelCheck(EscRegister field) const noexcept;
    std::uint8_t parallelPdi_{};
    std::uint8_t parallelConfig_{};
    std::uint8_t parallelExtended_{};
#endif
    StartupResult result_{};
};

} // namespace lan925x
