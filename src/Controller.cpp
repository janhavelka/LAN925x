#include "ControllerSession.h"

namespace lan925x {

detail::SpiSystem::SpiSystem(Controller& owner, std::int64_t deadlineUs) noexcept
    : SpiSystem(owner.profile_, owner.port_, deadlineUs) {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    parallel_ = owner.parallelBinding() != nullptr;
#endif
}

StartupRecipe Controller::Session::makeRecipe(const Controller& owner, std::uint16_t limit) noexcept {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (const auto* bus = owner.parallelBinding(); bus && owner.profile_.revision) {
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
        if (owner.usesEmulation() && !owner.emulationBound_)
            return StartupRecipe(owner.profile_, owner.board_, 0);
#endif
        return StartupRecipe(bus->profile_, *owner.profile_.revision, owner.board_, limit);
    }
#endif
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    if (owner.usesEmulation()) {
        auto profile = owner.profile_;
        if (owner.emulationBound_) profile.externalEepromDefaults = false;
        else profile.clockHz = 0;
        return StartupRecipe(profile, owner.board_, limit);
    }
#endif
    return StartupRecipe(owner.profile_, owner.board_, limit);
}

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
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    emulationGeneration_.reset();
#endif
    return true;
}

bool Controller::notify(OwnerEvent event) noexcept {
    if (busy_ || (event != OwnerEvent::PowerLoss && event != OwnerEvent::ExternalReset &&
                  event != OwnerEvent::BusLoss)) return false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (event == OwnerEvent::ExternalReset) {
        const auto recordReset = [](ParallelBinding* bus) {
            if (bus && bus->faultGeneration_) bus->externalReset_ = true;
        };
        recordReset(parallelBinding());
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
        if (emulationBound_) {
            if (const auto* pair = std::get_if<EmulationParallelPorts>(emulationPorts_)) {
                recordReset(pair->boot);
                recordReset(pair->loaded);
            }
        }
#endif
    }
#endif
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    emulationReloaded_ = false;
#endif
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
    if (usesEmulation()) return {};
    return Session(*this, deadlineUs, pollsPerPhase).finish();
}

Controller::Session::Session(Controller& owner, std::int64_t deadlineUs, std::uint16_t polls) noexcept
    : Session(owner, deadlineUs, StartupLimits{polls, polls, 1}) {
    if (active_) result_ = discovery_.run(owner.profile_, system_, polls);
}

Controller::Session::Session(Controller& owner, std::int64_t deadlineUs, StartupLimits limits) noexcept
    : owner_(owner), prior_(owner.state_), system_(owner, deadlineUs),
      recipe_(makeRecipe(owner, limits.eeprom)), limits_(limits) {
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
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    if (owner.usesEmulation()) {
        if (!owner.emulationGeneration_ || owner.revokedGeneration_ == owner.emulationGeneration_) {
            result_.detail.code = OperationCode::NotReady;
            return;
        }
        // Anchor before BYTE_TEST and READY to the generation that served the load.
        system_.resume({owner.last_.nowUs, *owner.emulationGeneration_});
    }
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (!detail::beckhoffPortMatches(owner.profile_, owner.port_)) {
        result_.status = ProbeStatus::InvalidPort;
        result_.detail.code = OperationCode::InvalidPort;
        return;
    }
    if (detail::beckhoff(owner.profile_.pdi)) {
        if (owner.board_.spiConfiguration != detail::beckhoffConfiguration(*owner.port_.beckhoff)) {
            result_.detail.code = OperationCode::ConfigurationMismatch;
            return;
        }
        system_.verifyBeckhoffPdi();
    }
#endif
    // A later sample must be compared with the first one, never replace it.
    [[maybe_unused]] bool sampled = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (auto* bus = owner.parallelBinding()) {
        system_.bootstrapParallel();
        const auto& port = bus->port_;
        if (!port.observe || !port.latchAddress || !port.readUnit || !port.writeUnit ||
            !port.releaseBus || !port.cycleUs) {
            result_.status = ProbeStatus::InvalidPort;
            result_.detail.code = OperationCode::InvalidPort;
            return;
        }
        if (bus->faultGeneration_) {
            auto generation = *bus->faultGeneration_;
            if (bus->externalReset_) {
                owner.busy_ = true;
                system_.resume(port.observe(port.context));
                owner.busy_ = false;
                generation = system_.last().generation;
                sampled = true;
            }
            if (generation == *bus->faultGeneration_) {
                result_.status = ProbeStatus::Invalidated;
                result_.detail.code = OperationCode::Invalidated;
                result_.detail.open.parallelResetRequired = true;
                return;
            }
            bus->faultGeneration_.reset();
            bus->externalReset_ = false;
        }
    }
#endif

    owner.busy_ = active_ = true;
    owner.state_ = AccessState::Validating;
    if (prior_ == AccessState::Ready) system_.resume(owner.last_);
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    const bool checkMode = owner.profile_.lanes == LaneFormat::Sqi || owner.modeUncertain_;
#else
    constexpr bool checkMode = false;
#endif
    if (owner.revokedGeneration_ || checkMode) {
        // Use the same observation to clear revocation, select the
        // command width and anchor every admission before CS.
        const auto now = sampled ? system_.last() : owner.port_.observe(owner.port_.context);
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (checkMode && now.generation != owner.sqiGeneration_) {
            owner.restoreSpi();
            prior_ = AccessState::Closed;
        }
        if (owner.modeUncertain_) {
            result_.detail.open.writePossiblyCommitted = true;
            prior_ = AccessState::Uncertain;
        } else if (checkMode && prior_ == AccessState::Ready && now.nowUs < owner.last_.nowUs) {
            result_.status = ProbeStatus::ClockError;
            result_.detail.code = OperationCode::ClockError;
            result_.detail.attempt.invalidTime = true;
            owner.state_ = AccessState::Closed;
            owner.busy_ = active_ = false;
            return;
        }
#endif
        if (result_.detail.open.writePossiblyCommitted || owner.revokedGeneration_ == now.generation) {
            result_.status = ProbeStatus::Invalidated;
            result_.detail.code = OperationCode::Invalidated;
            owner.state_ = prior_;
            owner.busy_ = active_ = false;
            return;
        }
        owner.revokedGeneration_.reset();
        owner.abortable_.reset();
        system_.resume(now);
        sampled = true;
    }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (owner.directPending_) {
        // The owner restores CS first. Its rising edge can flush another
        // partial write, so measure a fresh interval before even BYTE_TEST.
        auto& d = result_.detail;
        d.code = OperationCode::Success;
        // The generation that served the emulated load is already the anchor.
        // Only its time is too old for the interval.
        if (owner.usesEmulation()) d.code = system_.checkpoint(d.attempt);
        else if (!sampled) system_.resume(owner.port_.observe(owner.port_.context));
        if (d.code == OperationCode::Success) d.code = system_.waitDirect(d.attempt);
        if (d.code != OperationCode::Success) {
            result_.status = detail::probeFailure(d);
            owner.state_ = prior_;
            owner.busy_ = active_ = false;
            return;
        }
        owner.directPending_ = false;
        sampled = true;
    }
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (owner.configGeneration_) {
        // Anchor discovery before choosing the layout, even on a closed
        // binding. A reset between this sample and CS must stop admission.
        // Preserve an earlier anchor (including any intervening hold checks).
        const auto now = sampled ? system_.last() : owner.port_.observe(owner.port_.context);
        if (now.generation != *owner.configGeneration_) {
            owner.configGeneration_.reset();
            owner.configConfirmed_ = false;
            prior_ = AccessState::Closed;
        } else if (!owner.configConfirmed_) {
            result_.status = ProbeStatus::Invalidated;
            result_.detail.code = OperationCode::Invalidated;
            result_.detail.open.writePossiblyCommitted = true;
            owner.state_ = AccessState::Uncertain;
            owner.busy_ = active_ = false;
            return;
        } else if (prior_ == AccessState::Ready && now.nowUs < owner.last_.nowUs) {
            result_.status = ProbeStatus::ClockError;
            result_.detail.code = OperationCode::ClockError;
            result_.detail.attempt.invalidTime = true;
            owner.state_ = AccessState::Closed;
            owner.busy_ = active_ = false;
            return;
        }
        system_.configured(owner.configConfirmed_);
        system_.resume(now);
    }
#endif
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
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        result_.beckhoffEvents.reset();
#endif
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
    if (d.space == RegisterPath::System || d.space == RegisterPath::EscDirect) checkpoint();
    releaseDiscovery(d);
    return result_;
}

void Controller::Session::releaseDiscovery(const OperationResult& d) noexcept {
    if ((d.space == RegisterPath::System || d.space == RegisterPath::EscDirect) && !d.attempt.invalidTime)
        owner_.last_ = system_.last();
    auto next = prior_;
    if (d.open.busNotReleased
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        || d.open.parallelResetRequired
#endif
    ) next = AccessState::Uncertain;
    else if (d.attempt.generationChanged || (d.attempt.invalidTime && !d.deviceEffectPossible))
        next = AccessState::Closed;
    else if (d.deviceEffectPossible && (!result_.matched() || d.attempt.invalidTime ||
                                        d.attempt.deadlineReached)) next = AccessState::Uncertain;
    else if (validating_) {
        next = recipe_.result().status == StartupStatus::Matched ? AccessState::Ready : AccessState::Closed;
        if (next == AccessState::Ready) {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
            if (auto* bus = owner_.parallelBinding(); bus && bus->direct())
                bus->timingGeneration_ = system_.last().generation;
#endif
            ++owner_.startupEpoch_;
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
            owner_.emulationReloaded_ = false;
#endif
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
            owner_.signal_.prepared = false;
            owner_.signal_.captured = 0;
#endif
            owner_.revokeMappings();
            owner_.deviceEmulation_ = recipe_.result().deviceEmulation.value_or(true);
        }
    } else if (prior_ == AccessState::Ready && discovery_.repolled)
        next = AccessState::Closed;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (owner_.configGeneration_ && !owner_.configConfirmed_) next = AccessState::Uncertain;
#endif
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
