#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
#include "PramEngine.h"
#include "FieldAccess.h"

#include <limits>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using Reg = SystemRegister;
using Phase = OperationPhase;
using Word = std::uint32_t;
constexpr Word gate = Word{1} << 21;
constexpr Word sleepEnable = Word{1} << 28;
constexpr Word selection = 0xE8000000u;

PowerResult refused(Op op, Code code) noexcept {
    PowerResult r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}

bool valid(Device device, SleepRequest request) noexcept {
    if (request.mode > PowerMode::D3) return false;
    if (request.mode == PowerMode::D3)
        return !request.automaticWake && (device == Device::Lan9252 || request.allowClockStop);
    return request.mode != PowerMode::D0 || !request.automaticWake;
}

Word selected(SleepRequest request) noexcept {
    // Use the register tables, not the PM_WAKE label in figure 6-1.
    return (static_cast<Word>(request.mode) << 29) | (request.automaticWake ? 0x08000000u : 0u);
}
} // namespace

Controller::Power::~Power() {
    if (session_) session_->~Session();
}

PowerResult Controller::Power::startSelect(SleepRequest request, std::int64_t deadline) noexcept {
    return start(Op::PowerSelect,request,deadline,1,1);
}

PowerResult Controller::Power::startSleep(SleepRequest request, std::int64_t deadline,
                                          std::uint16_t mi, std::uint16_t csr) noexcept {
    return start(Op::Sleep,request,deadline,mi,csr);
}

PowerResult Controller::Power::startCoreDisable(bool disable, std::int64_t deadline) noexcept {
    return start(disable ? Op::CoreDisable : Op::CoreEnable,{},deadline,1,1);
}

PowerResult Controller::Power::startWake(std::int64_t deadline, std::uint16_t polls) noexcept {
    return start(Op::Wake,{},deadline,polls,1);
}

PowerResult Controller::Power::start(Op op, SleepRequest request, std::int64_t deadline,
                                     std::uint16_t polls, std::uint16_t csr) noexcept {
    if (running_ || step_ != Step::Idle || owner_.busy_) return refused(op,Code::Busy);
    const auto& p = owner_.profile_;
    const auto pm = detail::fieldRule(p.device,p.pdi,Reg::PmtCtrl,0);
    const bool deep = op == Op::Sleep && request.mode == PowerMode::D3;
    const auto maxFrames = 2 * (40ull + polls) * (3ull + csr) + 5;
    if (!polls || !csr || !valid(p.device,request) ||
        pm.writer != detail::FieldOwner::Power || pm.field.writeEffect != WriteEffect::Command ||
        (op == Op::Sleep && request.mode == PowerMode::D0) ||
        (deep && (polls < 2 || maxFrames > owner_.maxPollFrames())))
        return refused(op,Code::InvalidRequest);
    if (op == Op::Wake ? owner_.powerHold_ != PowerHold::Sleep :
        op == Op::CoreEnable ? owner_.powerHold_ != PowerHold::Core :
        owner_.state_ != AccessState::Ready) return refused(op,Code::NotReady);

    result_ = {};
    result_.detail.operation = op;
    request_ = request;
    polls_ = left_ = polls;
    csr_ = csr;
    deadline_ = deadline;
    budget_ = {};
    attempts_ = sent_ = received_ = 0;
    if (deep) {
        mi_.powerBudget_ = &budget_;
        step_ = Step::A;
    } else beginHost();
    if (step_ == Step::Idle) return result_;
    return check();
}

void Controller::Power::beginHost() noexcept {
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Power));
    const bool wake = result_.detail.operation == Op::Wake;
    if (wake) {
        // Chapter 6, pp.46/55/55. Cap the entire poll interval from
        // before the ignored cycle. Keep the caller's shorter deadline.
        owner_.busy_ = true;
        const auto now = owner_.port_.observe(owner_.port_.context);
        if (now.nowUs >= 0 && now.nowUs <= (std::numeric_limits<std::int64_t>::max)()-2000 &&
            deadline_ > now.nowUs+2000) deadline_ = now.nowUs+2000;
        if (now.generation != owner_.last_.generation || now.nowUs < owner_.last_.nowUs) {
            result_.detail.code = now.generation != owner_.last_.generation ? Code::Invalidated : Code::ClockError;
            result_.detail.attempt.generationChanged = now.generation != owner_.last_.generation;
            result_.detail.attempt.invalidTime = now.nowUs < owner_.last_.nowUs;
            result_.detail.attempt.deadlineReached = now.nowUs >= deadline_ || owner_.last_.nowUs >= deadline_;
            owner_.powerHold_ = PowerHold::ResetRequired;
            owner_.busy_ = false;
            return;
        }
        owner_.last_ = now;
    }
    session_ = ::new (storage_) Session(owner_,deadline_);
    session_->beginGroup(&budget_);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    // The ignored wake write and initial reads cannot rely on a live ACK.
    if (wake && session_->system_.parallelDirect()) session_->system_.bootstrapParallel();
#endif
    step_ = wake ? Step::Wake : Step::Control;
}

// One ordinary MII ownership interval per PHY. Carry the minimum wire
// time and aggregate progress across both claims and the host sequence.
void Controller::Power::advancePhy() noexcept {
    auto& d = result_.detail;
    const bool first = step_ == Step::A;
    const auto prior = sent_;
    const auto r = mi_.session_ ? mi_.check() :
        mi_.start(Op::PhyPowerCheck,first ? MiiPhy::A : MiiPhy::B,0,0,0,deadline_,polls_,csr_);
    result_.phy = r;
    d = r.detail;
    d.operation = Op::Sleep;
    d.attempts += attempts_;
    d.sent += prior;
    d.received += received_;
    d.deviceEffectPossible |= attempts_ != 0;
    if (d.code == Code::Pending) return;
    if (d.code != Code::Success) {
        // Mii released this claim using its local progress. Even a
        // pre-CS refusal on B follows a complete claim on A.
        if (attempts_ && owner_.state_ == AccessState::Ready) owner_.state_ = AccessState::Uncertain;
        step_ = Step::Idle;
        return;
    }
    attempts_ = d.attempts;
    sent_ = d.sent;
    received_ = d.received;
    d.code = Code::Pending;
    if (first) {
        step_ = Step::B;
        advancePhy(); // Claim A ended. Start B before giving up exclusivity.
    } else beginHost();
}

void Controller::Power::advanceHost() noexcept {
    auto& s = *session_;
    auto& d = result_.detail;
    const auto op = d.operation;
    const auto current = step_;
    const bool disable = op == Op::CoreDisable;
    const bool enable = op == Op::CoreEnable;
    const bool write = current == Step::First || current == Step::Second;
    // Both compatibility transports expose the indirect engines (table 5-1).
    const bool guard = owner_.profile_.pdi == SpiPdi::Compatibility && (disable || op == Op::Sleep);
    auto& bus = s.system_;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    const auto* parallel = owner_.parallelBinding();
    if (parallel && op == Op::Sleep && parallel->profile_.addressing == ParallelAddressing::Indexed)
        bus.reserve(0, current == Step::First ? 0 : 1); // Reserve the wake pointer until the sleep write.
#endif
    detail::SystemReply reply{};
    Phase phase = Phase::SystemRead;
    switch (current) {
    case Step::Wake: case Step::Signature:
        phase = Phase::ByteTest;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        if (parallel && current == Step::Wake) {
            reply = bus.wakeParallel();
            break;
        }
#endif
        reply = bus.read(Reg::ByteTest,0,current == Step::Wake ? 2 : 1);
        break;
    case Step::Ready:
        phase = Phase::HwCfg;
        reply = s.readCheckedWord(Reg::HwCfg);
        break;
    case Step::Control:
        reply = s.readCheckedWord(Reg::PmtCtrl,
            static_cast<std::uint16_t>((guard ? 3 : 0) + (disable || enable ? 1 : 0)),disable ? 2 : 1);
        break;
    case Step::Csr:
        reply = s.readCheckedWord(Reg::CsrCmd,disable ? 3 : 2,disable ? 2 : 1);
        break;
    case Step::Reader: case Step::Writer:
        phase = Phase::FifoIdle;
        reply = s.readCheckedWord(current == Step::Reader ? Reg::PramReadCmd : Reg::PramWriteCmd,
                                  std::uint16_t(unsigned(disable) + unsigned(current == Step::Reader)),
                                  disable ? 2 : 1);
        break;
    case Step::First: case Step::Second:
        phase = Phase::SystemWrite;
        reply = bus.write(Reg::PmtCtrl,word_,0,disable || enable,disable && current == Step::First);
        break;
    case Step::Verify: reply = s.readCheckedWord(Reg::PmtCtrl); break;
    default: return;
    }
    d = reply.detail;
    d.operation = op;
    d.phase = phase;
    d.attempts += attempts_;
    d.sent += sent_;
    d.received += received_;
    d.deviceEffectPossible |= attempts_ != 0;
    if (d.space == RegisterPath::System) bus.publish(d);
    if (current == Step::Wake && d.attempt.deviceEffectPossible)
        owner_.powerHold_ = PowerHold::ResetRequired;
    if (write && d.attempt.deviceEffectPossible) {
        (current == Step::First ? result_.first : result_.second) =
            d.code == Code::Success ? CoreEffect::Completed : CoreEffect::Possible;
        if (op == Op::Sleep) owner_.powerHold_ = PowerHold::Sleep;
        if (disable) owner_.powerHold_ = PowerHold::Core;
        if (enable) owner_.powerHold_ = PowerHold::ResetRequired;
    }
    bool indexPoll = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    indexPoll = reply.indexPoll && d.code == Code::ByteOrder;
#endif
    if (d.code == Code::Success || indexPoll) {
        const auto v = reply.value.value_or(0);
        const bool first = owner_.profile_.device == Device::Lan9252;
        const Word fields = first ? 0xEC00C000u : 0xEC00C3CEu;
        d.code = Code::Pending;
        switch (current) {
        case Step::Wake: step_ = Step::Signature; break;
        case Step::Signature:
            if (v == 0x87654321) {
                step_ = Step::Ready;
                left_ = polls_;
            } else if (!--left_) d.code = Code::ByteOrder;
            break;
        case Step::Ready:
            if (v & 0x08000000) {
                owner_.powerHold_ = PowerHold::None;
                d.code = Code::Success;
            } else if (!--left_) d.code = Code::NotReady;
            break;
        case Step::Control:
            result_.control = v;
            if (!enable && (v & gate)) {
                owner_.powerHold_ = PowerHold::ResetRequired;
                d.code = Code::NotReady;
            } else if (!(v & 1) || (v & sleepEnable)) d.code = Code::NotReady;
            else if ((v >> 29) > 3 || (!first && ((v >> 7) & 7) > 4) ||
                     (op == Op::Sleep && (v & selection) != selected(request_)))
                d.code = Code::ConfigurationMismatch;
            else {
                word_ = v & fields;
                if (op == Op::PowerSelect) word_ = (word_ & ~selection) | selected(request_);
                if (op == Op::Sleep) word_ |= sleepEnable;
                if (disable) word_ |= gate;
                step_ = guard ? Step::Csr : Step::First;
            }
            break;
        case Step::Csr:
            if (v & 0x80000000u) {
                d.open.csrCommandOutstanding = true;
                d.code = Code::Busy;
            } else step_ = Step::Reader;
            break;
        case Step::Reader: case Step::Writer:
            if (!detail::fifoIdle(v,current == Step::Writer)) {
                d.open.fifoEngineActive = true;
                owner_.revokedGeneration_ = owner_.last_.generation;
                d.code = Code::Busy;
            } else step_ = current == Step::Reader ? Step::Writer : Step::First;
            break;
        case Step::First: case Step::Second:
            if (disable && current == Step::First) step_ = Step::Second;
            else if (enable || disable) step_ = Step::Verify;
            else d.code = Code::Success;
            break;
        case Step::Verify:
            result_.control = v;
            if (!(v & 1) || (v & (fields | gate | sleepEnable)) != word_) d.code = Code::ConfigurationMismatch;
            else {
                if (enable) owner_.powerHold_ = PowerHold::None;
                d.code = Code::Success;
            }
            break;
        default: break;
        }
    }
    // Keep an incomplete pair or unverified clock change visible even
    // if the caller abandons this workspace before the next check.
    if (d.code != Code::Success && result_.first != CoreEffect::None) d.open.writePossiblyCommitted = true;
    if (d.code == Code::Pending) return;
    if (owner_.powerHold_ == PowerHold::Sleep && (d.attempt.invalidTime || d.attempt.generationChanged))
        owner_.powerHold_ = PowerHold::ResetRequired;
    s.releaseField(d);
    if (d.code == Code::Success && op != Op::PowerSelect) owner_.state_ = AccessState::Closed;
    session_->~Session();
    session_ = nullptr;
    step_ = Step::Idle;
}

PowerResult Controller::Power::check() noexcept {
    if (running_) return refused(result_.detail.operation,Code::Busy);
    if (step_ == Step::Idle) return refused(result_.detail.operation,Code::InvalidRequest);
    running_ = true;
    if (step_ == Step::A || step_ == Step::B) advancePhy();
    else advanceHost();
    running_ = false;
    return result_;
}

} // namespace lan925x
#endif
