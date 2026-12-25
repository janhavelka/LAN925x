/// @file Controller.h
/// One caller-serialized SPI controller and its access state.
#pragma once

#include "LAN925x/StartupRecipe.h"

#include <cstddef>
#include <cstdint>
#include <variant>

namespace lan925x {

enum class AccessState : std::uint8_t {
    Closed,     ///< No validated configuration.
    Validating, ///< An exclusive operation is in progress.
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

/// A selector preserves its address space. There is no numeric address form.
using FieldSelector = std::variant<SystemRegister, EscRegister, PhyRegister>;

struct FieldResult {
    OperationResult detail{}; ///< Last physical phase and cumulative progress.
    std::optional<RegisterInfo> target{}; ///< Selected field, distinct from the host port.
    std::optional<std::uint32_t> value{}; ///< Only on success, in place under mask.
    std::uint32_t mask{}; ///< Reviewed bits. Zero for a refused selector.
    std::optional<std::uint32_t> lastCommand{}; ///< Last trustworthy CSR command sample.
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

    class FieldRead;
    /// One passive field after startup. One system exchange or at most polls + 3 for CSR.
    /// A successful sample that contradicts startup closes access and retains its value.
    [[nodiscard]] FieldResult readField(FieldSelector reg, std::int64_t deadlineUs,
                                        std::uint16_t polls, std::size_t index = 0) noexcept;

    class UserRam;
    /// One naturally aligned 1, 2 or 4 byte access at byte index 0..127 after startup.
    /// Initial contents are undefined. At most polls + 3 exchanges per command.
    [[nodiscard]] FieldResult readUserRam(std::size_t index, std::size_t width,
                                          std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    /// Omit mask to replace the whole value. Bits outside the mask must be zero.
    /// A partial mask requires two commands. Exclude network writers throughout.
    [[nodiscard]] FieldResult writeUserRam(std::size_t index, std::size_t width, std::uint32_t value,
                                           std::int64_t deadlineUs, std::uint16_t polls,
                                           std::optional<std::uint32_t> mask = {}) noexcept;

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

/// Keep the controller and exclusive bus ownership alive across Pending.
/// Destruction during Pending leaves access uncertain and the CSR unresolved.
class Controller::FieldRead final {
public:
    explicit FieldRead(Controller& owner) noexcept : owner_(owner) {}
    ~FieldRead();
    FieldRead(const FieldRead&) = delete;
    FieldRead& operator=(const FieldRead&) = delete;

    /// Nonzero poll limit. At most two exchanges here and per check.
    [[nodiscard]] FieldResult start(FieldSelector reg, std::int64_t deadlineUs,
                                    std::uint16_t polls, std::size_t index = 0) noexcept;
    [[nodiscard]] FieldResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    RegisterInfo target_{};
    std::uint32_t mask_{};
    EscRegister core_{};
    bool running_{};
    FieldResult finishStep(FieldResult result) noexcept;
};

/// Stepped User RAM access. Keep the controller and bus exclusive until done.
/// At most three exchanges per call. Abandoning Pending leaves access uncertain.
class Controller::UserRam final {
public:
    explicit UserRam(Controller& owner) noexcept : owner_(owner) {}
    ~UserRam();
    UserRam(const UserRam&) = delete;
    UserRam& operator=(const UserRam&) = delete;

    [[nodiscard]] FieldResult startRead(std::size_t index, std::size_t width,
                                        std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    [[nodiscard]] FieldResult startWrite(std::size_t index, std::size_t width, std::uint32_t value,
                                         std::int64_t deadlineUs, std::uint16_t polls,
                                         std::optional<std::uint32_t> mask = {}) noexcept;
    [[nodiscard]] FieldResult check() noexcept;

private:
    Controller& owner_;
    alignas(std::max_align_t) std::byte storage_[512];
    Session* session_{};
    RegisterInfo target_{};
    std::uint32_t mask_{};
    Operation operation_{};
    bool running_{};
    FieldResult start(std::size_t index, std::size_t width, std::optional<std::uint32_t> value,
                      std::int64_t deadlineUs, std::uint16_t polls,
                      std::optional<std::uint32_t> mask) noexcept;
    FieldResult finishStep(FieldResult result) noexcept;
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
