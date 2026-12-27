#if defined(LAN925X_ENABLE_PHY_EEE_WRITE) && LAN925X_ENABLE_PHY_EEE_WRITE
#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
#include "LAN925x/Controller.h"

namespace lan925x {

// LAN9253 pp.222,250 and LAN9254 pp.243,271. EtherCAT does not use EEE.
// Never enable it as a side effect of requesting advertisement.
MiiResult Controller::Mii::startEeeEnable(MiiPhy phy, bool enable, std::int64_t deadline,
                                          std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::EeeEnable,phy,16,4,enable ? 4 : 0,deadline,limit,csr);
}

MiiResult Controller::Mii::startEeeAdvertisement(MiiPhy phy, bool advertise, std::int64_t deadline,
                                                 std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::EeeAdvertisement,phy,14,0,advertise ? 2 : 0,deadline,limit,csr,
                 {MmdDevice::AutoNegotiation,60});
}

} // namespace lan925x
#endif
#endif
