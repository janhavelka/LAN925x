#include "ControllerSession.h"

namespace lan925x {

AccessState Controller::state() noexcept {
    if (busy_) return AccessState::Validating;
    if (state_ != AccessState::Ready) return state_;
    busy_ = true;
    const auto now = port_.observe(port_.context);
    if (now.generation != last_.generation || now.nowUs < last_.nowUs)
        state_ = AccessState::Closed;
    last_ = now;
    busy_ = false;
    return state_;
}

bool Controller::invalidate() noexcept {
    if (busy_) return false;
    state_ = AccessState::Closed;
    return true;
}

bool Controller::notify(OwnerEvent event) noexcept {
    if (busy_ || (event != OwnerEvent::PowerLoss && event != OwnerEvent::ExternalReset &&
                  event != OwnerEvent::BusLoss)) return false;
    if (state_ == AccessState::Ready) revokedGeneration_ = last_.generation;
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    if (powerHold_ != PowerHold::None && event != OwnerEvent::BusLoss) {
        revokedGeneration_ = last_.generation;
        powerHold_ = PowerHold::None;
    }
#endif
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (event != OwnerEvent::BusLoss) resetSignalQuality(3);
#endif
    return invalidate();
}

ProbeResult Controller::probeHost(std::int64_t deadlineUs, std::uint16_t pollsPerPhase) noexcept {
    return Session(*this, deadlineUs, pollsPerPhase).finish();
}

Controller::Session::Session(Controller& owner, std::int64_t deadlineUs, std::uint16_t polls) noexcept
    : Session(owner, deadlineUs, StartupLimits{polls, polls, 1}) {
    if (active_) result_ = discovery_.run(owner.profile_, system_, polls);
}

Controller::Session::Session(Controller& owner, std::int64_t deadlineUs, StartupLimits limits) noexcept
    : owner_(owner), prior_(owner.state_), system_(owner.profile_, owner.port_, deadlineUs),
      recipe_(owner.profile_, owner.board_, limits.eeprom), limits_(limits) {
    result_.detail.operation = Operation::HostProbe;
    if (owner.busy_) {
        result_.status = ProbeStatus::Busy;
        result_.detail.code = OperationCode::Busy;
        return;
    }
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
    if (owner.powerHold_ != PowerHold::None) {
        result_.status = ProbeStatus::NotReady;
        result_.detail.code = OperationCode::NotReady;
        return;
    }
#endif
    if (!limits.host || !limits.csr || recipe_.result().status != StartupStatus::Pending) return;

    owner.busy_ = active_ = true;
    owner.state_ = AccessState::Validating;
    if (prior_ == AccessState::Ready) system_.resume(owner.last_);
    if (owner.revokedGeneration_) {
        const auto now = owner.port_.observe(owner.port_.context);
        if (now.generation == *owner.revokedGeneration_) {
            result_.status = ProbeStatus::Invalidated;
            result_.detail.code = OperationCode::Invalidated;
            owner.state_ = prior_;
            owner.busy_ = active_ = false;
            return;
        }
        owner.revokedGeneration_.reset();
        owner.abortable_.reset();
        system_.resume(now);
    }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (owner.directPending_) {
        // The owner restores CS first. Its rising edge can flush another
        // partial write, so measure a fresh interval before even BYTE_TEST.
        system_.resume(owner.port_.observe(owner.port_.context));
        auto& d = result_.detail;
        d.code = system_.waitDirect(d.attempt);
        if (d.code != OperationCode::Success) {
            result_.status = detail::probeFailure(d);
            owner.state_ = prior_;
            owner.busy_ = active_ = false;
            return;
        }
        owner.directPending_ = false;
    }
#endif
}

Controller::Session::~Session() {
    // Abandoning a session can never publish readiness.
    if (active_) {
        owner_.state_ = AccessState::Uncertain;
        owner_.busy_ = false;
    }
}

StartupRecipe* Controller::Session::validation() noexcept {
    if (!active_ || step_ != Step::Idle || !result_.matched()) return nullptr;
    step_ = Step::Running;
    checkpoint();
    step_ = Step::Idle;
    validating_ = result_.matched();
    return validating_ ? &recipe_ : nullptr;
}

void Controller::Session::checkpoint() noexcept {
    auto& d = result_.detail;
    system_.publish(d);
    if (d.attempt.generationChanged || d.attempt.invalidTime || d.attempt.deadlineReached) {
        result_.status = detail::probeFailure(d);
        result_.value.reset();
    }
}

ProbeResult Controller::Session::finish() noexcept {
    if (step_ == Step::Running || step_ == Step::Pending || step_ == Step::WriteReady) {
        ProbeResult blocked{};
        blocked.status = ProbeStatus::Busy;
        blocked.detail.code = OperationCode::Busy;
        return blocked;
    }
    if (!active_) return result_;
    step_ = Step::Running;
    auto& d = result_.detail;
    // A selected register means port preflight passed and the generation
    // has been sampled. Retain the first failed stage and all later faults.
    if (d.space == RegisterPath::System) checkpoint();
    releaseDiscovery(d);
    return result_;
}

void Controller::Session::releaseDiscovery(const OperationResult& d) noexcept {
    if ((d.space == RegisterPath::System || d.space == RegisterPath::EscDirect) && !d.attempt.invalidTime)
        owner_.last_ = system_.last();
    auto next = prior_;
    if (d.open.busNotReleased) next = AccessState::Uncertain;
    else if (d.attempt.generationChanged || (d.attempt.invalidTime && !d.deviceEffectPossible))
        next = AccessState::Closed;
    else if (d.deviceEffectPossible && (!result_.matched() || d.attempt.invalidTime ||
                                        d.attempt.deadlineReached)) next = AccessState::Uncertain;
    else if (validating_) {
        next = recipe_.result().status == StartupStatus::Matched ? AccessState::Ready : AccessState::Closed;
        if (next == AccessState::Ready) {
            ++owner_.startupEpoch_;
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
            owner_.signal_.prepared = false;
            owner_.signal_.captured = 0;
#endif
            owner_.revokeMappings();
            owner_.deviceEmulation_ = recipe_.result().deviceEmulation.value_or(true);
        }
    } else if (prior_ == AccessState::Ready && discovery_.repolled)
        next = AccessState::Closed;
    owner_.state_ = next;
    owner_.busy_ = active_ = false;
    step_ = Step::Ended;
}

OperationResult Controller::Session::beginHost(Operation op, bool valid) noexcept {
    OperationResult d{};
    d.operation = op;
    if (owner_.busy_) d.code = OperationCode::Busy;
    else if (!valid) d.code = OperationCode::InvalidRequest;
    else if (owner_.state_ != AccessState::Ready) d.code = OperationCode::NotReady;
    // Host controls still require the compatibility binding.
    else if (owner_.profile_.pdi != SpiPdi::Compatibility) d.code = OperationCode::InvalidRequest;
    else {
        beginGroup();
        d.code = OperationCode::Success;
    }
    return d;
}

detail::SystemReply Controller::Session::readCheckedWord(SystemRegister reg,
                                                          std::uint16_t laterReads,
                                                          std::uint16_t laterWrites) noexcept {
    auto r = system_.read(reg, 0, laterReads, laterWrites);
    // Use only for words where all ones is suspect. FREE_RUN spans the full DWORD.
    if (r.value == 0xFFFFFFFFu) {
        r.detail.code = OperationCode::FloatingBus;
        r.value.reset();
    }
    return r;
}

OperationResult Controller::Session::finishHost(Operation op, OperationResult d, bool write, bool blocked) noexcept {
    d.operation = op;
    d.phase = write ? OperationPhase::SystemWrite : OperationPhase::SystemRead;
    if (d.space == RegisterPath::System) system_.publish(d);
    if (write && d.code != OperationCode::Success && d.attempt.deviceEffectPossible)
        d.open.writePossiblyCommitted = true;
    // A successful guard read with a live source requires no transport recovery.
    releaseField(d);
    if (blocked && d.code == OperationCode::Success) d.code = OperationCode::Busy;
    return d;
}

} // namespace lan925x
