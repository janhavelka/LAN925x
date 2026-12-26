#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
#include "LAN925x/FifoPlan.h"

namespace lan925x::detail {

// Bench-unverified. DS00003421B pp. 289/291 and DS00003422B pp. 310/312
// conflict with the procedure notes on pp. 279/280 and 300/301 respectively.
std::size_t extendedFifoLimit(Device device) noexcept {
    return device == Device::Lan9253 || device == Device::Lan9254 ? 0x3000u : 0u;
}

} // namespace lan925x::detail
#endif
