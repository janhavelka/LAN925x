#include "ControllerSession.h"
#include "FieldAccess.h"

#include <iterator>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using E = EscRegister;
using Owner = detail::FieldOwner;

// DS00001909A pp. 238, 257-259, DS00003421B pp. 307, 329-330,
// DS00003422B pp. 328, 351-352. Sample DL before other diagnostics.
constexpr E fields[]{E::DlStatus, E::WatchdogDivider, E::PdiWatchdogTime,
                     E::ProcessWatchdogTime, E::ProcessWatchdogCount, E::PdiWatchdogCount};

bool allowed(const SpiProfile& p, E reg) noexcept {
    const auto rule = detail::fieldRule(p.device, p.pdi, reg, 0);
    const auto& f = rule.field;
    const unsigned width = reg == E::ProcessWatchdogCount || reg == E::PdiWatchdogCount ? 1 : 2;
    if (p.pdi != SpiPdi::Compatibility || f.path != RegisterPath::EscCsr ||
        f.widthBytes != width || f.address % width || f.address > 0x1000u - width) return false;
    if (reg == E::DlStatus)
        return rule.permits(Owner::Passive, detail::Direction::Read, f.path, width, rule.passiveMask);
    const auto effect = reg == E::ProcessWatchdogStatus ? ReadEffect::Acknowledge : ReadEffect::Observe;
    return rule.reader == Owner::Watchdog && f.readEffect == effect;
}

WatchdogResult refused(Op op, Code code) noexcept {
    WatchdogResult r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}
} // namespace

Controller::Watchdogs::~Watchdogs() {
    if (session_) session_->~Session();
}

WatchdogResult Controller::Watchdogs::startSnapshot(std::int64_t deadlineUs,
                                                   std::uint16_t polls) noexcept {
    return start(Op::WatchdogRead, deadlineUs, polls);
}

WatchdogResult Controller::Watchdogs::startConsumeProcessStatus(std::int64_t deadlineUs,
                                                               std::uint16_t polls) noexcept {
    return start(Op::ProcessWatchdogConsume, deadlineUs, polls);
}

WatchdogResult Controller::Watchdogs::start(Op op, std::int64_t deadlineUs,
                                           std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return refused(op, Code::Busy);
    if (!polls) return refused(op, Code::InvalidRequest);
    if (op == Op::WatchdogRead) {
        for (auto reg : fields)
            if (!allowed(owner_.profile_, reg)) return refused(op, Code::InvalidRequest);
    } else if (!allowed(owner_.profile_, E::ProcessWatchdogStatus)) {
        return refused(op, Code::InvalidRequest);
    }
    if (owner_.state_ != AccessState::Ready) return refused(op, Code::NotReady);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Watchdogs));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup();
    result_ = {};
    result_.detail.operation = op;
    sample_ = {};
    index_ = 0;
    polls_ = polls;
    return check();
}

WatchdogResult Controller::Watchdogs::check() noexcept {
    auto& d = result_.detail;
    const auto op = d.operation;
    if (running_) return refused(op, Code::Busy);
    if (!session_) return refused(op, Code::InvalidRequest);
    running_ = true;
    const bool consume = op == Op::ProcessWatchdogConsume;
    result_.target = consume ? E::ProcessWatchdogStatus : fields[index_];
    const auto& p = owner_.profile_;
    const auto rule = detail::fieldRule(p.device, p.pdi, result_.target, 0);
    // The catalog describes a word. Only its low byte holds status.
    const auto width = consume ? 1u : rule.field.widthBytes;
    const auto later = consume ? 0u : static_cast<unsigned>(std::size(fields)) - index_ - 1;
    const auto reply = session_->advanceGroup({rule.field.address, width}, polls_, later, 0);
    d = reply.detail;
    d.operation = op;
    result_.lastCommand = reply.lastCommand;
    if (consume) {
        if (d.phase == OperationPhase::CsrLaunch && d.attempt.deviceEffectPossible)
            result_.statusRead = CoreEffect::Possible;
        if (d.phase == OperationPhase::CsrData) result_.statusRead = CoreEffect::Completed;
        if (d.code == Code::Success)
            result_.processStatus = (*reply.value & 1) ? ProcessWatchdogState::ActiveOrDisabled
                                                       : ProcessWatchdogState::Expired;
    } else if (d.code == Code::Success) {
        const auto word = static_cast<std::uint16_t>(*reply.value);
        switch (result_.target) {
        case E::DlStatus:
            sample_.dlStatus = static_cast<std::uint16_t>(word & rule.passiveMask);
            if (!(word & 1)) d.code = Code::NotReady;
            break;
        case E::WatchdogDivider: sample_.divider = word; break;
        case E::PdiWatchdogTime: sample_.pdiTicks = word; break;
        case E::ProcessWatchdogTime: sample_.processTicks = word; break;
        case E::ProcessWatchdogCount: sample_.processExpiries = static_cast<std::uint8_t>(word); break;
        case E::PdiWatchdogCount: sample_.pdiExpiries = static_cast<std::uint8_t>(word); break;
        default: d.code = Code::InvalidRequest; break;
        }
        if (d.code == Code::Success) {
            if (++index_ < std::size(fields)) d.code = Code::Pending;
            else result_.snapshot = sample_;
        }
    }
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

} // namespace lan925x
