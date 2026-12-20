#include "LAN925x/Capabilities.h"

namespace lan925x {
namespace {

// Microchip DS00003614B, product selection table, and AN3621, table 7.
constexpr Capabilities lan9252{4096, 4, 3, 2, false, false};
constexpr Capabilities lan9253{8192, 8, 8, 2, true, true};
constexpr Capabilities lan9254{8192, 8, 8, 2, true, true};

} // namespace

const Capabilities* capabilities(Device device) noexcept {
    switch (device) {
    case Device::Lan9252: return &lan9252;
    case Device::Lan9253: return &lan9253;
    case Device::Lan9254: return &lan9254;
    default: return nullptr;
    }
}

} // namespace lan925x
