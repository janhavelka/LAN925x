#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using E = EscRegister;
using Owner = detail::FieldOwner;

// DS00001909A pp. 250-253, DS00003421B pp. 321-324, DS00003422B pp. 343-346.
// The AL mask is writable across all 32 bits, even for unimplemented causes.
E selector(Op op, bool second) noexcept {
    if (op == Op::EcatEventRead) return second ? E::EcatEventRequest : E::EcatEventMask;
    if (op == Op::AlEventRead && second) return E::AlEventRequest;
    return E::AlEventMask;
}

bool allowed(const SpiProfile& p, Op op, bool second) noexcept {
    const auto reg = selector(op, second);
    const auto rule = detail::fieldRule(p.device, p.pdi, reg, 0);
    const auto& f = rule.field;
    const unsigned width = op == Op::EcatEventRead ? 2 : 4;
    if (p.pdi != SpiPdi::Compatibility || f.path != RegisterPath::EscCsr ||
        f.widthBytes != width || f.address % width || f.address > 0x1000u - width) return false;
    if (op == Op::AlEventMaskWrite && !second)
        return reg == E::AlEventMask && rule.writer == Owner::Events &&
               f.writeEffect == WriteEffect::Fields;
    if (reg == E::AlEventRequest)
        return rule.permits(Owner::Passive, detail::Direction::Read, f.path, width, rule.passiveMask);
    return rule.reader == Owner::Events && f.readEffect == ReadEffect::Observe;
}

OperationResult refusal(Op op, Code code) noexcept {
    OperationResult d{};
    d.operation = op;
    d.code = code;
    return d;
}
} // namespace

Controller::EventRegisters::~EventRegisters() {
    if (session_) session_->~Session();
}

EventRegisterResult Controller::EventRegisters::startPoll(std::int64_t deadlineUs,
                                                           std::uint16_t polls) noexcept {
    return start(Op::AlEventRead, deadlineUs, polls);
}

EventRegisterResult Controller::EventRegisters::startNetwork(std::int64_t deadlineUs,
                                                              std::uint16_t polls) noexcept {
    return start(Op::EcatEventRead, deadlineUs, polls);
}

EventRegisterResult Controller::EventRegisters::startMask(std::uint32_t mask, std::int64_t deadlineUs,
                                                           std::uint16_t polls) noexcept {
    return start(Op::AlEventMaskWrite, deadlineUs, polls, mask);
}

EventRegisterResult Controller::EventRegisters::start(Op op, std::int64_t deadlineUs,
                                                       std::uint16_t polls, std::uint32_t mask,
                                                       WireBudget* budget) noexcept {
    if (session_ || owner_.busy_) return {refusal(op, Code::Busy)};
    if (!polls || !allowed(owner_.profile_, op, false) || !allowed(owner_.profile_, op, true))
        return {refusal(op, Code::InvalidRequest)};
    if (owner_.state_ != AccessState::Ready) return {refusal(op, Code::NotReady)};
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(EventRegisters));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup(budget);
    result_ = {};
    result_.detail.operation = op;
    mask_ = mask;
    second_ = false;
    polls_ = polls;
    return check();
}

EventRegisterResult Controller::EventRegisters::check() noexcept {
    auto& d = result_.detail;
    const auto op = d.operation;
    if (running_) return {refusal(op, Code::Busy)};
    if (!session_) return {refusal(op, Code::InvalidRequest)};
    running_ = true;
    const auto& p = owner_.profile_;
    result_.target = selector(op, second_);
    const auto rule = detail::fieldRule(p.device, p.pdi, result_.target, 0);
    detail::CoreRequest field{rule.field.address, rule.field.widthBytes};
    if (op == Op::AlEventMaskWrite && !second_) field.data = mask_;
    const auto reply = session_->advanceGroup(field, polls_, second_ ? 0u : 1u, 0);
    d = reply.detail;
    d.operation = op;
    result_.lastCommand = reply.lastCommand;
    if (field.data) {
        if (d.phase == OperationPhase::CsrLaunch && d.attempt.deviceEffectPossible)
            result_.maskWrite = CoreEffect::Possible;
        if (d.code == Code::Success) result_.maskWrite = CoreEffect::Completed;
    }
    if (d.code == Code::Success) {
        if (!second_) {
            if (reply.value) mask_ = *reply.value;
            second_ = true;
            d.code = Code::Pending;
        } else if (op == Op::AlEventMaskWrite) {
            result_.readback = reply.value;
            if (reply.value != mask_) d.code = Code::ConfigurationMismatch;
        } else if (op == Op::EcatEventRead) {
            result_.network = EcatEvents{static_cast<std::uint16_t>(mask_),
                                         static_cast<std::uint16_t>(*reply.value)};
        } else {
            const auto raw = *reply.value;
            result_.al = AlEvents{mask_, raw, raw & rule.passiveMask};
        }
    }
    // A confirmed CMD alone cannot establish the selected routing.
    if (result_.maskWrite != CoreEffect::None && d.code != Code::Success)
        d.open.writePossiblyCommitted = true;
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

Code Controller::EventPass::admit(std::uint32_t cause) const noexcept {
    if (running_ || owner_.busy_) return Code::Busy;
    if (stage_ != Stage::Select || (cause && !(initial_->causes & cause))) return Code::InvalidRequest;
    if (owner_.startupEpoch_ != epoch_ || owner_.state_ != AccessState::Ready) return Code::Invalidated;
    return Code::Success;
}

OperationResult Controller::EventPass::poll(std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    if (running_ || owner_.busy_) return refusal(Op::AlEventRead, Code::Busy);
    if (stage_ != Stage::Fresh || !polls) return refusal(Op::AlEventRead, Code::InvalidRequest);
    deadline_ = deadlineUs;
    polls_ = polls;
    epoch_ = owner_.startupEpoch_;
    return sample(Stage::Poll);
}

OperationResult Controller::EventPass::recheck() noexcept {
    const auto code = admit(0);
    if (code != Code::Success) return refusal(Op::AlEventRead, code);
    return sample(Stage::Recheck);
}

OperationResult Controller::EventPass::sample(Stage stage) noexcept {
    running_ = true;
    stage_ = stage;
    auto& regs = work_.emplace<EventRegisters>(owner_);
    return observe(regs.start(Op::AlEventRead, deadline_, polls_, 0, &budget_));
}

OperationResult Controller::EventPass::observe(EventRegisterResult r) noexcept {
    if (r.al) (stage_ == Stage::Poll ? initial_ : residual_) = r.al;
    return finish(r.detail);
}

OperationResult Controller::EventPass::consumeControl() noexcept {
    const auto code = admit(1);
    if (code != Code::Success) return refusal(Op::AlControlConsume, code);
    if (control_.control) return refusal(Op::AlControlConsume, Code::InvalidRequest);
    running_ = true;
    stage_ = Stage::Control;
    control_ = work_.emplace<AlDl>(owner_).start(Op::AlControlConsume, deadline_, polls_, 0, 0, &budget_);
    return finish(control_.detail);
}

OperationResult Controller::EventPass::consumeActivations(ActivationBytes previous) noexcept {
    const auto code = admit(0x10);
    if (code != Code::Success) return refusal(Op::ActivationConsume, code);
    if (changes_.consumed) return refusal(Op::ActivationConsume, Code::InvalidRequest);
    running_ = true;
    stage_ = Stage::Activate;
    previous_ = previous;
    const auto count = capabilities(owner_.profile_.device)->syncManagers;
    return record(work_.emplace<Mappings>(owner_).start(Op::ActivationConsume, 0, deadline_,
                                                        polls_, {}, count - 1u, &budget_));
}

OperationResult Controller::EventPass::record(MappingResult r) noexcept {
    const auto bit = static_cast<std::uint8_t>(1u << r.index);
    if (r.activationRead == CoreEffect::Possible) changes_.possible |= bit;
    if (r.activationRead == CoreEffect::Completed) {
        changes_.consumed |= bit;
        changes_.possible &= static_cast<std::uint8_t>(~bit);
    }
    if (r.activation) {
        changes_.captured |= bit;
        changes_.raw[r.index] = r.activation->raw;
        if ((r.activation->raw ^ previous_[r.index]) & 0xC3) changes_.changed |= bit;
    }
    return finish(r.detail);
}

OperationResult Controller::EventPass::readImage(MappingToken token, ManagerSpan expected,
                                                  RamBuffer storage, bool permitted,
                                                  FifoWindow range) noexcept {
    if (expected.manager >= 8 || expected.direction != SmDirection::PdiRead || !permitted)
        return refusal(Op::PramRead, Code::InvalidRequest);
    const auto code = admit(0x100u << expected.manager);
    if (code != Code::Success) return refusal(Op::PramRead, code);
    if (image_.detail.operation != Op::None) return refusal(Op::PramRead, Code::InvalidRequest);
    running_ = true;
    stage_ = Stage::Image;
    auto& buffer = work_.emplace<BufferTransfer>(owner_, token, expected, range);
    image_ = buffer.start(SmMode::Buffered, {expected.start, expected.length, storage},
                          permitted, deadline_, polls_, &budget_);
    return finish(image_.detail);
}

bool Controller::EventPass::discardImage() noexcept {
    if (running_ || stage_ != Stage::Image) return false;
    discarded_ = true;
    return true;
}

OperationResult Controller::EventPass::check() noexcept {
    if (running_) return refusal(Op::None, Code::Busy);
    running_ = true;
    switch (stage_) {
    case Stage::Poll:
    case Stage::Recheck: return observe(std::get<EventRegisters>(work_).check());
    case Stage::Control:
        control_ = std::get<AlDl>(work_).check();
        return finish(control_.detail);
    case Stage::Activate: return record(std::get<Mappings>(work_).check());
    case Stage::Image:
        image_ = std::get<BufferTransfer>(work_).check();
        if (discarded_ && image_.detail.code == Code::Success) {
            // The caller withdrew the image after launch. Retire this same
            // read once. No new access to the first byte, even on failure.
            image_.next.reset();
            image_.detail.code = Code::Invalidated;
            stage_ = Stage::Select;
            running_ = false;
            return image_.detail;
        }
        return finish(image_.detail);
    default:
        running_ = false;
        return refusal(Op::None, Code::InvalidRequest);
    }
}

OperationResult Controller::EventPass::finish(OperationResult d) noexcept {
    if (d.code != Code::Pending)
        stage_ = d.code == Code::Success && stage_ != Stage::Recheck ? Stage::Select : Stage::Done;
    running_ = false;
    return d;
}

} // namespace lan925x
