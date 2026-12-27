#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
#include "LAN925x/Controller.h"

namespace lan925x {
namespace {
using Code = OperationCode;
using DeviceNumber = MmdDevice;

// Tables 11-14 and 10-15 and the individual access columns. Even the
// named PCS control/status and vendor ID words are entirely reserved.
bool observable(MmdSelector s, bool eee) noexcept {
    const bool present = s.index == 5 || s.index == 6;
    switch (s.device) {
    case DeviceNumber::Pcs: return present || (eee && s.index == 20);
    case DeviceNumber::AutoNegotiation: return present || (eee && (s.index == 60 || s.index == 61));
    case DeviceNumber::Vendor1: return present || s.index == 8;
    }
    return false;
}

constexpr std::uint32_t common = 0xFC0B; // NLP and crossover, without PHYEEEEN
} // namespace

bool Controller::Mii::validExtended(Operation op, MmdSelector s, std::uint32_t mask,
                                     std::uint32_t value) const noexcept {
    const auto part = owner_.profile_.device;
    const bool eee = part == Device::Lan9253 || part == Device::Lan9254;
    if (!eee && part != Device::Lan9252) return false;
    switch (op) {
    case Operation::MmdRead: return observable(s,eee);
    case Operation::MmdConsume: return eee && s.device == DeviceNumber::Pcs && s.index == 22;
    case Operation::EdpdRead: return true;
    case Operation::EdpdWrite:
        return mask && !(mask & ~common) && !(value & ~mask) &&
               !((value & 0x8000) && (mask & 8) && !(value & 8));
#if defined(LAN925X_ENABLE_PHY_EEE_WRITE) && LAN925X_ENABLE_PHY_EEE_WRITE
    case Operation::EeeEnable: return eee && mask == 4 && (value == 4 || !value);
    case Operation::EeeAdvertisement:
        return eee && s.device == DeviceNumber::AutoNegotiation && s.index == 60 &&
               (value == 2 || !value);
#endif
    default: return false;
    }
}

MiiResult Controller::Mii::startMmdRead(MiiPhy phy, MmdSelector s, std::int64_t deadline,
                                         std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::MmdRead,phy,14,0,0,deadline,limit,csr,s);
}

MiiResult Controller::Mii::startConsumeWakeErrors(MiiPhy phy, std::int64_t deadline,
                                                   std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::MmdConsume,phy,14,0,0,deadline,limit,csr,{DeviceNumber::Pcs,22});
}

MiiResult Controller::Mii::startEdpdRead(MiiPhy phy, std::int64_t deadline,
                                          std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::EdpdRead,phy,16,0,0,deadline,limit,csr);
}

MiiResult Controller::Mii::startEdpdUpdate(MiiPhy phy, std::uint32_t mask, std::uint32_t value,
                                            std::int64_t deadline, std::uint16_t limit,
                                            std::uint16_t csr) noexcept {
    return start(Operation::EdpdWrite,phy,16,mask,value,deadline,limit,csr);
}

OperationCode Controller::Mii::observeExtended(std::uint16_t data) noexcept {
    word_ = data;
    if (!mask_) return Code::Success;
    if (data == 0xFFFF) return Code::FloatingBus;
    // pp.159-160/221-222/242-243. Write zeros to reserved bits.
    const auto allowed = owner_.profile_.device == Device::Lan9252 ? common : common | 4u;
    word_ = static_cast<std::uint16_t>((data & allowed & ~std::uint32_t{mask_}) | value_);
    if ((word_ & 0x8008) == 0x8000) return Code::ConfigurationMismatch;
    return Code::Success;
}

} // namespace lan925x
#endif
