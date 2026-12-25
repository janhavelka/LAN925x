/// @file Controller.h
/// One caller-serialized SPI controller and its access state.
#pragma once

#include "LAN925x/StartupRecipe.h"

#include <cstddef>
#include <cstdint>

namespace lan925x {

enum class AccessState : std::uint8_t {
    Closed,     ///< No validated configuration.
    Validating, ///< Exclusive discovery or validation in progress.
    Ready,      ///< Complete startup in the current reset generation.
    Uncertain   ///< Possible device effects or failed bus release. Inspect the result.
};

/// Nonzero limits for each host polling phase, DL/EEPROM pairs and each CSR command.
struct StartupLimits {
    std::uint16_t host{};
    std::uint16_t eeprom{};
    std::uint16_t csr{};
};

/// Only detail.code == Success opens access. All samples are diagnostic.
struct CompatibilityResult {
    OperationResult detail{}; ///< Last physical phase and cumulative wire counts.
    std::optional<std::uint32_t> hostValue{}; ///< Host sample during discovery.
    std::optional<StartupRead> target{}; ///< Current indirect read, even if DATA was lost.
    std::optional<std::uint32_t> lastCommand{}; ///< Last trustworthy CMD sample for target.
    StartupResult validation{}; ///< Includes the first mismatching field and raw value.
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

    class Startup;
    /// Blocking equivalent of Startup::start followed by check while Pending.
    [[nodiscard]] CompatibilityResult startup(std::int64_t deadlineUs, StartupLimits limits) noexcept;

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

/// Caller-owned work space for a single controller. The controller must outlive it.
/// Keep exclusive ownership across Pending. Destruction while pending leaves
/// the controller uncertain. Retain the result for any recovery obligations.
class Controller::Startup final {
public:
    explicit Startup(Controller& owner) noexcept : owner_(owner) {}
    ~Startup();
    Startup(const Startup&) = delete;
    Startup& operator=(const Startup&) = delete;

    /// One host read at most. Use one exclusive absolute deadline in microseconds.
    [[nodiscard]] CompatibilityResult start(std::int64_t deadlineUs, StartupLimits limits) noexcept;
    /// One host poll or one CSR step (at most two exchanges). No automatic retry.
    [[nodiscard]] CompatibilityResult check() noexcept;

private:
    Controller& owner_;
    // Keep the private bus and session types out of public headers.
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    bool running_{};
};

} // namespace lan925x
