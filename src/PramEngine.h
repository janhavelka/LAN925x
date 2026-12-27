#pragma once

#include "ControllerSession.h"

namespace lan925x {

namespace detail {
using PramReply = FifoResult;
bool fifoIdle(std::uint32_t sample, bool write) noexcept;
} // namespace detail

// Only named transfers and the private test seam can drive this engine.
// One burst per grant. Keep the borrowed storage alive
// through the last check and discard the whole destination on failure.
class Controller::PramEngine final {
public:
    PramEngine(Controller& owner, std::int64_t deadlineUs) noexcept
        : session_(owner, deadlineUs) {}
    [[nodiscard]] detail::PramReply start(std::variant<ScratchWindow, ImageWindow> window,
                                          RamSpan span, std::uint16_t polls,
                                          WireBudget* budget = nullptr) noexcept;
    [[nodiscard]] detail::PramReply check() noexcept;

private:
    Session session_;
    detail::PramReply result_{};
    std::optional<ImageWindow> successor_{};
    FifoWindow range_{};
    RamBuffer storage_{};
    std::uint16_t words_{}, polls_{}, left_{};
    std::size_t burstLimit_{}, uncertainWords_{};
    bool write_{}, first_{}, last_{}, running_{}, launched_{}, alreadyOpen_{};
    void reserve(std::size_t remaining, bool includePoll) noexcept;
    void moveData(std::size_t remaining, std::size_t count) noexcept;
    detail::PramReply publish(OperationPhase phase, bool active) noexcept;
};

} // namespace lan925x
