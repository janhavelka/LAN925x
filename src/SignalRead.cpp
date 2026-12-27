#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
#include "LAN925x/Controller.h"

namespace lan925x {

// DS00003421B pp.255-257 and DS00003422B pp.276-278. Each word
// needs its own checked selection. No auto-increment or implicit capture.
MiiResult Controller::Mii::startSignalQualityRead(MiiPhy phy, std::int64_t deadline,
                                                  std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::SignalQualityRead,phy,14,0,0,deadline,limit,csr);
}

void Controller::Mii::selectSignalRead(unsigned field) noexcept {
    result_.read = CoreEffect::None;
    result_.mmd = MmdProgress{{MmdDevice::Vendor1,16u + field}};
}

void Controller::Mii::publishSignalRead() noexcept {
    const auto& w = signalWords_;
    result_.signal->sample = SignalQuality{w[0],w[1],w[2],w[3],w[4]};
}

} // namespace lan925x
#endif
