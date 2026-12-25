#include "ControllerSession.h"

namespace lan925x {
namespace {
using Code = OperationCode;
using Phase = OperationPhase;
using Reg = SystemRegister;
using detail::CoreReply;
using detail::CoreRequest;

constexpr std::uint32_t busy = 0x80000000u;

CoreReply reject(CoreRequest field, Code code) noexcept {
    CoreReply reply{};
    reply.field = field;
    reply.detail.operation = Operation::CoreRead;
    reply.detail.code = code;
    return reply;
}

// DS00001909A table 12-14, DS00003421B and DS00003422B table 11-17.
// Only registers, never process RAM. The caller selects the field rights.
bool readable(CoreRequest field) noexcept {
    const auto width = field.width;
    return !field.data && (width == 1 || width == 2 || width == 4) &&
           field.address <= 0x1000u - width && field.address % width == 0;
}

std::uint32_t readCommand(CoreRequest field) noexcept {
    return 0xC0000000u | (field.width << 16) | field.address;
}
} // namespace

Controller::Session::Session(Controller& owner, std::int64_t deadlineUs) noexcept
    : owner_(owner), prior_(owner.state_), system_(owner.profile_, owner.port_, deadlineUs),
      recipe_(owner.profile_, owner.board_, 1), standalone_(true) {}

CoreReply Controller::Session::startCore(CoreRequest field, std::uint16_t polls) noexcept {
    if (step_ != Step::Idle || (standalone_ && owner_.busy_)) return reject(field, Code::Busy);
    if (!polls || !readable(field) || owner_.profile_.pdi != SpiPdi::Compatibility)
        return reject(field, Code::InvalidRequest);
    if (standalone_) {
        if (owner_.state_ != AccessState::Ready) return reject(field, Code::NotReady);
        owner_.busy_ = active_ = true;
        system_.resume(owner_.last_);
    } else {
        const auto next = recipe_.next();
        if (!active_ || !validating_ || !next || next->path != RegisterPath::EscCsr ||
            next->address != field.address || next->widthBytes != field.width)
            return reject(field, Code::InvalidRequest);
    }

    step_ = Step::Running;
    field_ = field;
    left_ = polls;
    // One idle check, one launch, at least one poll and one DATA read.
    auto idle = system_.read(Reg::CsrCmd, 0, 2, 1);
    command_ = idle.value;
    if (!command_) return publishCore(idle, Phase::CsrIdle, false);
    if (*command_ & busy) {
        idle.detail.code = Code::Busy;
        return publishCore(idle, Phase::CsrIdle, true);
    }
    auto launch = system_.write(Reg::CsrCmd, readCommand(field), 0, 2);
    if (launch.detail.code == Code::Success) launch.detail.code = Code::Pending;
    return publishCore(launch, Phase::CsrLaunch, launch.detail.attempt.deviceEffectPossible);
}

CoreReply Controller::Session::checkCore() noexcept {
    if (step_ != Step::Pending)
        return reject(field_, step_ == Step::Running ? Code::Busy : Code::InvalidRequest);
    step_ = Step::Running;
    auto poll = system_.read(Reg::CsrCmd, 0, 1);
    if (!poll.value) return publishCore(poll, Phase::CsrWait, true);
    command_ = poll.value;
    // Only BUSY self-clears. A conflicting direction, size or address on
    // any poll breaks ownership, even if a later sample would match.
    if ((*command_ & 0x4007FFFFu) != (readCommand(field_) & ~busy)) {
        poll.detail.code = Code::Invalidated;
        return publishCore(poll, Phase::CsrWait, true);
    }
    if (*command_ & busy) {
        poll.detail.code = --left_ ? Code::Pending : Code::NotReady;
        return publishCore(poll, Phase::CsrWait, true);
    }
    return publishCore(system_.read(Reg::CsrData), Phase::CsrData, false);
}

CoreReply Controller::Session::publishCore(detail::SystemReply reply, Phase phase,
                                           bool outstanding) noexcept {
    auto& d = reply.detail;
    d.operation = Operation::CoreRead;
    d.phase = phase;
    d.open.csrCommandOutstanding = outstanding;
    if (d.space == RegisterPath::System) system_.publish(d);
    CoreReply result{d, field_, std::nullopt, command_};
    if (d.code == Code::Pending) {
        step_ = Step::Pending;
        return result;
    }
    if (d.code == Code::Success) {
        // All four DATA bytes update even for narrow reads. Ignore the rest.
        const auto mask = field_.width == 1 ? 0xFFu : field_.width == 2 ? 0xFFFFu : 0xFFFFFFFFu;
        result.value = *reply.value & mask;
        if (validating_) {
            (void)recipe_.observe(RegisterPath::EscCsr, static_cast<std::uint16_t>(field_.address),
                                  static_cast<std::uint8_t>(field_.width), *result.value);
            step_ = Step::Idle;
            return result;
        }
    }

    // A failed validation cannot continue, even if the host ID matched.
    // On a ready binding only a wholly unstarted refusal preserves access.
    if (validating_) {
        // finish() describes discovery only. Revoke that snapshot too.
        // The core reply carries the failed phase and recovery obligations.
        result_.status = ProbeStatus::Invalidated;
        result_.detail.code = Code::Invalidated;
        result_.value.reset();
    }
    releaseField(d);
    return result;
}

void Controller::Session::releaseField(const OperationResult& d) noexcept {
    if (d.space == RegisterPath::System && !d.attempt.invalidTime) owner_.last_ = system_.last();
    if (d.open.busNotReleased) owner_.state_ = AccessState::Uncertain;
    else if (d.attempt.generationChanged || d.attempt.invalidTime) owner_.state_ = AccessState::Closed;
    else if (d.code != Code::Success && d.deviceEffectPossible) owner_.state_ = AccessState::Uncertain;
    else if (validating_) owner_.state_ = AccessState::Closed;
    step_ = Step::Ended;
    owner_.busy_ = active_ = false;
}

} // namespace lan925x
