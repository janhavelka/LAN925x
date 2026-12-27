#if defined(LAN925X_ENABLE_CLOCK_CONTROLS) && LAN925X_ENABLE_CLOCK_CONTROLS
#include "ClockAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using E = EscRegister;
constexpr auto op = Operation::ClockWrite;

// PDI rights and value limits, DS00001909A pp.278-281,
// DS00003421B pp.349-352, DS00003422B pp.371-374.
struct Setting {
    E reg;
    unsigned width;
    std::uint64_t minimum, maximum;
};

Setting select(ClockSetting setting) noexcept {
    switch (setting) {
    // Only the low DWORD feeds the comparison with LATCH0 rising time.
    case ClockSetting::CompareLatch0: return {E::DcSystemTime,8,0,UINT32_MAX};
    case ClockSetting::TimeOffset: return {E::DcTimeOffset,8,0,UINT64_MAX};
    case ClockSetting::TimeDelay: return {E::DcTimeDelay,4,0,UINT32_MAX};
    case ClockSetting::SpeedStart: return {E::DcSpeedStart,2,0x80,0x3FFF};
    case ClockSetting::TimeFilter: return {E::DcTimeFilter,1,0,15};
    case ClockSetting::SpeedFilter: return {E::DcSpeedFilter,1,0,15};
    }
    return {};
}
} // namespace

Controller::ClockControls::~ClockControls() {
    if (session_) session_->~Session();
}

ClockWriteResult Controller::ClockControls::start(ClockSetting setting, std::uint64_t value,
    bool networkLeavesToHost, std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return detail::refuseClock(op, Code::Busy);
    const auto target = select(setting);
    const auto& p = owner_.profile_;
    if (!networkLeavesToHost || !polls || !target.width || value < target.minimum ||
        value > target.maximum || p.pdi != SpiPdi::Compatibility ||
        (p.device != Device::Lan9253 && p.device != Device::Lan9254))
        return detail::refuseClock(op, Code::InvalidRequest);
    const auto rule = detail::fieldRule(p.device,p.pdi,target.reg,0);
    const auto& f = rule.field;
    if (rule.writer != detail::FieldOwner::ClockControl || f.writeEffect != WriteEffect::ClockControl ||
        f.path != RegisterPath::EscCsr || f.widthBytes != target.width ||
        f.address % target.width || f.address > 0x1000u - target.width)
        return detail::refuseClock(op, Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return detail::refuseClock(op, Code::NotReady);

    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(ClockControls));
    session_ = ::new (storage_) Session(owner_,deadlineUs);
    session_->beginGroup();
    result_ = {};
    result_.detail.operation = op;
    result_.generation = owner_.last_.generation;
    address_ = static_cast<std::uint16_t>(f.address);
    value_ = value;
    width_ = setting == ClockSetting::CompareLatch0 ? 4u : target.width;
    polls_ = polls;
    upper_ = false;
    return check();
}

ClockWriteResult Controller::ClockControls::check() noexcept {
    if (running_) return detail::refuseClock(op, Code::Busy);
    if (!session_) return detail::refuseClock(op, Code::InvalidRequest);
    running_ = true;
    const bool more = width_ == 8 && !upper_;
    const auto value = static_cast<std::uint32_t>(value_ >> (upper_ ? 32 : 0));
    const auto reply = session_->advanceGroup({address_,width_ == 8 ? 4u : width_,value},
                                               polls_,0,more,result_.lastCommand);
    detail::recordClock(result_,reply,upper_);
    auto& d = result_.detail;
    if (d.code == Code::Success && more) {
        upper_ = true;
        address_ += 4;
        d.code = Code::Pending;
    }
    detail::retainClockWrite(result_);
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

} // namespace lan925x
#endif
