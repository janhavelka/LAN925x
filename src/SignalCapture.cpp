#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
#include "LAN925x/Controller.h"

namespace lan925x {

// DS00003421B p.258 and DS00003422B p.279. Use the self-clearing
// control bit despite the chapter text naming configuration.
MiiResult Controller::Mii::startSignalQualityCapture(MiiPhy phy, std::int64_t deadline,
                                                     std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::SignalQualityCapture,phy,14,0,0x8000,deadline,limit,csr,
                 {MmdDevice::Vendor1,21});
}

} // namespace lan925x
#endif
