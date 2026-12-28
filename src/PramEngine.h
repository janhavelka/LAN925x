#pragma once

#include "ControllerSession.h"

namespace lan925x {

namespace detail {
using PramReply = FifoResult;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
struct DirectSpan {
    WireCount wireBytes{};
    std::uint16_t commands{};
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    std::uint16_t waitUs{};
#endif
};
DirectSpan planDirectSpan(const SpiProfile& profile, std::size_t capacity, RamSpan span) noexcept;
#endif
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
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    detail::DirectSpan direct_{};
    detail::PramReply moveDirect() noexcept;
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    detail::PramReply moveParallel() noexcept;
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    detail::WireCount beckhoffReserved_{};
    detail::PramReply moveBeckhoff() noexcept;
#endif
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    detail::PramReply publishDirectUnit(std::size_t bytes) noexcept;
#endif
    void reserve(std::size_t remaining, bool includePoll) noexcept;
    void moveData(std::size_t remaining, std::size_t count) noexcept;
    detail::PramReply publish(OperationPhase phase, bool active) noexcept;
};

} // namespace lan925x
