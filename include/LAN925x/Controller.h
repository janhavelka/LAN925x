/// @file Controller.h
/// One caller-serialized SPI controller and its access state.
#pragma once

#include "LAN925x/StartupRecipe.h"

#include <cstdint>

namespace lan925x {

enum class AccessState : std::uint8_t {
    Closed,     ///< No validated configuration.
    Validating, ///< Exclusive discovery or validation in progress.
    Ready,      ///< Complete startup in the current reset generation.
    Uncertain   ///< Possible device effects or failed bus release. Inspect the result.
};

/// Bind one physical chip. Copies the declarations and port without calling it.
/// The caller owns serialization and keeps the context and callbacks alive.
/// Advance the generation on reset or loss of ownership. Never reuse a generation
/// while a controller, operation or result can still refer to its previous use.
class Controller final {
public:
    Controller(SpiPort port, SpiProfile profile, StartupBoard board) noexcept
        : port_(port), profile_(profile), board_(board) {}
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;
    Controller(Controller&&) = delete;
    Controller& operator=(Controller&&) = delete;

    /// Diagnostic snapshot. Recheck a ready generation with one observation, no CS.
    [[nodiscard]] AccessState state() noexcept;

    /// Close access without I/O. During a call, advance the port generation instead.
    /// Returns false on reentry. Does not retire a transfer or restore the bus.
    [[nodiscard]] bool invalidate() noexcept;

    /// Four-wire compatibility SPI with external EEPROM. Read-only host check,
    /// at most 2 * pollsPerPhase + 1 exchanges. A match cannot open access.
    [[nodiscard]] ProbeResult probeHost(std::int64_t deadlineUs, std::uint16_t pollsPerPhase) noexcept;

private:
    friend struct ControllerTest;
    class Session;

    SpiPort port_;
    SpiProfile profile_;
    StartupBoard board_;
    SpiObservation last_{};
    AccessState state_{AccessState::Closed};
    bool busy_{};
};

} // namespace lan925x
