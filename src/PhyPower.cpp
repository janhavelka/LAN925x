#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
#include "LAN925x/Controller.h"

namespace lan925x {

MiiResult Controller::Mii::startPhyPowerDown(MiiPhy phy, bool down, std::int64_t deadline,
                                              std::uint16_t mi, std::uint16_t csr) noexcept {
    return start(Operation::PhyPower,phy,0,0x0800,down ? 0x0800u : 0u,deadline,mi,csr);
}

// Basic Control pp.144-145/206-207/227-228. Avoid replaying reset
// or restart. Preserve speed, auto-negotiation and duplex on both edges.
OperationCode Controller::Mii::preparePhyPower(std::uint16_t control) noexcept {
    if (control == 0xFFFF) return OperationCode::FloatingBus;
    if (control & 0x8200) return OperationCode::Busy;
    if (control & 0x4080) return OperationCode::NotReady; // Loopback or collision test.
    if (!mask_ && !(control & 0x800)) return OperationCode::NotReady;
    word_ = static_cast<std::uint16_t>((control & (mask_ ? 0x3100 : 0x3900)) | value_);
    return OperationCode::Success;
}

} // namespace lan925x
#endif
