#pragma once

#include "LAN925x/Controller.h"
#include "SystemAccess.h"

namespace lan925x {

// Keep discovery and the recipe in the same scope. Only the controller and
// its test can name this type. Neither a probe nor a transcript is an input.
class Controller::Session final {
public:
    Session(Controller& owner, std::int64_t deadlineUs, std::uint16_t polls) noexcept;
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    [[nodiscard]] StartupRecipe* validation() noexcept;
    [[nodiscard]] ProbeResult finish() noexcept;

private:
    void checkpoint() noexcept;

    Controller& owner_;
    AccessState prior_;
    detail::SpiSystem system_;
    StartupRecipe recipe_;
    ProbeResult result_{};
    bool active_{};
    bool validating_{};
};

} // namespace lan925x
