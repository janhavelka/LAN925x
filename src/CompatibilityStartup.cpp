#include "ControllerSession.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;

CompatibilityResult outcome(Code code) noexcept {
    CompatibilityResult result{};
    result.detail.operation = Operation::CompatibilityStartup;
    result.detail.code = code;
    return result;
}
} // namespace

Controller::Startup::~Startup() {
    if (session_) session_->~Session();
}

CompatibilityResult Controller::Startup::start(std::int64_t deadlineUs, StartupLimits limits) noexcept {
    if (session_ || owner_.busy_) return outcome(Code::Busy);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Startup));
    session_ = ::new (storage_) Session(owner_, deadlineUs, limits);
    return check();
}

CompatibilityResult Controller::Startup::check() noexcept {
    if (running_) return outcome(Code::Busy);
    if (!session_) return outcome(Code::InvalidRequest);
    running_ = true;
    auto result = session_->advanceStartup();
    if (result.detail.code != Code::Pending) {
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result;
}

CompatibilityResult Controller::startup(std::int64_t deadlineUs, StartupLimits limits) noexcept {
    Startup operation(*this);
    auto result = operation.start(deadlineUs, limits);
    while (result.detail.code == Code::Pending) result = operation.check();
    return result;
}

CompatibilityResult Controller::Session::advanceStartup() noexcept {
    if (!active_) return outcome(result_.detail.code);
    CompatibilityResult result{};
    auto& d = result.detail;
    if (validating_) {
        result.target = recipe_.next();
        if (!result.target) return outcome(Code::InvalidRequest);
    }

    // Reserve one idle, launch, completion and DATA per later field. The
    // current host or core step budgets its own remaining frames separately.
    const auto later = static_cast<std::uint16_t>(recipe_.minimumReads() - (validating_ ? 1 : 0));
    system_.reserve(static_cast<std::uint16_t>(3 * later), later);
    if (!validating_) {
        result_ = discovery_.advance(owner_.profile_, system_, limits_.host);
        if (result_.detail.space == RegisterPath::System) checkpoint();
        d = result_.detail;
        result.hostValue = result_.value;
        if (result_.matched()) {
            validating_ = true;
            d.code = Code::Pending;
        } else if (d.code != Code::Pending) {
            releaseDiscovery(d);
        }
    } else {
        const auto reply = step_ == Step::Pending ? checkCore()
            : startCore({result.target->address, result.target->widthBytes}, limits_.csr);
        d = reply.detail;
        result.lastCommand = reply.lastCommand;
        if (d.code == Code::Success) {
            // publishCore has already checked and consumed this DATA sample.
            const auto verdict = recipe_.result().status;
            if (verdict == StartupStatus::Pending) {
                d.code = Code::Pending;
            } else {
                if (verdict == StartupStatus::BusyLimit) d.code = Code::NotReady;
                else if (verdict != StartupStatus::Matched) d.code = Code::ConfigurationMismatch;
                // Check the final DATA phase again after evaluating the recipe.
                // A concurrent fault must not erase a mismatch or publish Ready.
                system_.publish(d);
                releaseDiscovery(d);
            }
        }
    }
    d.operation = Operation::CompatibilityStartup;
    result.validation = recipe_.result();
    return result;
}

} // namespace lan925x
