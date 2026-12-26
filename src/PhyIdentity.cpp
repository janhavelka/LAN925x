#if defined(LAN925X_ENABLE_PHY_ID_WRITE) && LAN925X_ENABLE_PHY_ID_WRITE
#include "LAN925x/Controller.h"

namespace lan925x {

// DS00001909A pp.148-149, DS00003421B pp.210-211, DS00003422B pp.231-232.
// Both words are entirely writable. Never merge with an observed identifier.
MiiResult Controller::Mii::startWriteIdentity(MiiPhy phy, std::uint32_t number, std::uint32_t value,
                                              std::int64_t deadline, std::uint16_t limit,
                                              std::uint16_t csr) noexcept {
    return start(Operation::PhyIdentityWrite,phy,number,0,value,deadline,limit,csr);
}

} // namespace lan925x
#endif
