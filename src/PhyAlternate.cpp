#if defined(LAN925X_ENABLE_PHY_ALTINT) && LAN925X_ENABLE_PHY_ALTINT
#include "LAN925x/Controller.h"

namespace lan925x {

// Alternate interrupt tables 11-3 / 10-3 (pp.130/189/210) conflict
// with the RO flag tables. Keep both paths out of ordinary writes.
MiiResult Controller::Mii::startAlternateInterrupts(MiiPhy phy, bool enable, std::int64_t deadline,
                                                    std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::PhyInterruptMode,phy,17,64,enable ? 64 : 0,deadline,limit,csr);
}

MiiResult Controller::Mii::startInterruptRecheck(MiiPhy phy, std::uint32_t flags, std::int64_t deadline,
                                                std::uint16_t limit, std::uint16_t csr) noexcept {
    if (!flags || (flags & ~0x3FEu)) {
        MiiResult r{};
        r.detail.operation = Operation::PhyInterruptRecheck;
        return r;
    }
    return start(Operation::PhyInterruptRecheck,phy,17,0,flags,deadline,limit,csr);
}

bool Controller::Mii::prepareAlternate(std::uint16_t mode) noexcept {
    // Read 17, never 29. Preserve EDPWRDOWN, omit RO/reserved bits
    // (pp.161/223/244). Require ALTINT before changing the selector.
    if (result_.detail.operation == Operation::PhyInterruptMode) {
        word_ = static_cast<std::uint16_t>((mode & 0x2000u) | value_);
    } else {
        if (!(mode & 64)) return false;
        result_.registerNumber = 29;
        word_ = value_;
    }
    return true;
}

} // namespace lan925x
#endif
