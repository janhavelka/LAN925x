#if defined(LAN925X_ENABLE_SYNC_START) && LAN925X_ENABLE_SYNC_START
#include "ClockAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using E = EscRegister;
using Owner = detail::FieldOwner;
constexpr auto op = Operation::SyncStartWrite;

// DS00001909A pp.282-285, DS00003421B pp.353-356, DS00003422B pp.375-378.
// Check ownership and activation before each DWORD and after readback.
// Two CSR writes are separate frames. Exclude both extension candidates.
struct Step {
    E reg;
    bool upper{}, write{};
};
constexpr Step control{E::DcCyclicControl}, activation{E::DcActivation};
constexpr Step plan[]{
    control, activation, {E::DcStartTime,false,true},
    control, activation, {E::DcStartTime,true,true},
    control, activation, {E::DcStartTime,false},
    control, activation, {E::DcStartTime,true},
    control, activation
};
constexpr unsigned count = sizeof(plan)/sizeof(plan[0]);

bool allowed(const SpiProfile& p, E reg) noexcept {
    const auto rule = detail::fieldRule(p.device,p.pdi,reg,0);
    const auto& f = rule.field;
    const auto width = reg == E::DcStartTime ? 8u : 1u;
    return f.path == RegisterPath::EscCsr && f.widthBytes == width &&
           f.address % width == 0 && f.address <= 0x1000u - width &&
           rule.reader == Owner::Sync && f.readEffect == ReadEffect::Observe &&
           (reg != E::DcStartTime || (rule.writer == Owner::Sync &&
                                      f.writeEffect == WriteEffect::ClockControl));
}

Code inspect(E reg, std::uint32_t word, std::uint32_t expected) noexcept {
    if (reg == E::DcStartTime) return word == expected ? Code::Success : Code::Invalidated;
    if (word == 0xFF) return Code::FloatingBus;
    const auto forbidden = reg == E::DcCyclicControl ? 1u :
        syncActivation::active | syncActivation::autoActivate | syncActivation::extendStart;
    return (word & forbidden) ? Code::ConfigurationMismatch : Code::Success;
}
} // namespace

Controller::SyncStart::~SyncStart() {
    if (session_) session_->~Session();
}

ClockWriteResult Controller::SyncStart::start(std::uint64_t ns, bool networkLeavesToHost,
    std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return detail::refuseClock(op, Code::Busy);
    const auto& p = owner_.profile_;
    if (!networkLeavesToHost || !polls || p.pdi != SpiPdi::Compatibility ||
        !allowed(p,E::DcCyclicControl) || !allowed(p,E::DcActivation) || !allowed(p,E::DcStartTime))
        return detail::refuseClock(op, Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return detail::refuseClock(op, Code::NotReady);

    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(SyncStart));
    session_ = ::new (storage_) Session(owner_,deadlineUs);
    session_->beginGroup();
    result_ = {};
    result_.detail.operation = op;
    result_.generation = owner_.last_.generation;
    ns_ = ns;
    polls_ = polls;
    step_ = 0;
    return check();
}

ClockWriteResult Controller::SyncStart::check() noexcept {
    if (running_) return detail::refuseClock(op, Code::Busy);
    if (!session_) return detail::refuseClock(op, Code::InvalidRequest);
    running_ = true;
    const auto s = plan[step_];
    const auto& p = owner_.profile_;
    const auto f = detail::fieldRule(p.device,p.pdi,s.reg,0).field;
    const auto word = static_cast<std::uint32_t>(ns_ >> (s.upper ? 32 : 0));
    detail::CoreRequest request{f.address + (s.upper ? 4u : 0u),s.reg == E::DcStartTime ? 4u : 1u};
    if (s.write) request.data = word;
    unsigned writes{};
    for (unsigned i = step_ + 1; i < count; ++i) writes += plan[i].write;
    const auto reply = session_->advanceGroup(request,polls_,count-step_-1-writes,writes,
                                               result_.lastCommand);
    detail::recordClock(result_,reply,s.upper);
    auto& d = result_.detail;
    if (reply.value) d.code = inspect(s.reg,*reply.value,word);
    if (d.code == Code::Success && ++step_ < count) d.code = Code::Pending;
    detail::retainClockWrite(result_);
    if (d.code != Code::Pending) {
        // Only a guard refusal before either write leaves a known configuration.
        auto release = d;
        if (d.code == Code::ConfigurationMismatch && !result_.discardObservations())
            release.code = Code::Success;
        session_->releaseField(release);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

} // namespace lan925x
#endif
