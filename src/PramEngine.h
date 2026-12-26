#pragma once

#include "ControllerSession.h"

namespace lan925x {

namespace detail {
struct PramReply {
    OperationResult detail{};
    std::size_t address{}, length{}; // Original span, never a silicon cursor.
    std::optional<std::uint32_t> lastCommand{};
    std::size_t hostWords{}, hostBytes{}; // Confirmed whole words and valid lanes.
    std::size_t coreBytes{}, possibleBytes{}; // Lower and upper bounds on core progress.
    CoreEffect opened{}, closed{}; // Access to first and last manager bytes.
};
} // namespace detail

// Only named transfers and the private test seam can drive this engine.
// One complete DWORD per grant for now. Keep the borrowed storage alive
// through the last check and discard the whole destination on failure.
class Controller::PramEngine final {
public:
    PramEngine(Controller& owner, std::int64_t deadlineUs) noexcept
        : session_(owner, deadlineUs) {}
    [[nodiscard]] detail::PramReply start(std::variant<ScratchWindow, ImageWindow> window,
                                          RamSpan span, std::uint16_t polls) noexcept;
    [[nodiscard]] detail::PramReply check() noexcept;

private:
    Session session_;
    detail::PramReply result_{};
    RamBuffer storage_{};
    std::uint16_t words_{}, polls_{}, left_{};
    bool write_{}, managed_{}, first_{}, last_{}, running_{}, launched_{};
    bool alreadyOpen_{}, dataUncertain_{};
    void reserve(std::size_t remaining, bool includePoll) noexcept;
    void moveWord() noexcept;
    detail::PramReply publish(OperationPhase phase, bool active) noexcept;
};

} // namespace lan925x
