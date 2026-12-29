#include "ControllerSession.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;

Operation startupOperation(SpiPdi pdi) noexcept {
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    if (detail::directMapped(pdi)) return Operation::DirectStartup;
#else
    (void)pdi;
#endif
    return Operation::CompatibilityStartup;
}

CompatibilityResult outcome(SpiPdi pdi, Code code) noexcept {
    CompatibilityResult result{};
    result.detail.operation = startupOperation(pdi);
    result.detail.code = code;
    return result;
}
} // namespace

Controller::Startup::~Startup() {
    if (session_) session_->~Session();
}

CompatibilityResult Controller::Startup::start(std::int64_t deadlineUs, StartupLimits limits) noexcept {
    if (session_ || owner_.busy_) return outcome(owner_.profile_.pdi, Code::Busy);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Startup));
    session_ = ::new (storage_) Session(owner_, deadlineUs, limits);
    return check();
}

CompatibilityResult Controller::Startup::check() noexcept {
    if (running_) return outcome(owner_.profile_.pdi, Code::Busy);
    if (!session_) return outcome(owner_.profile_.pdi, Code::InvalidRequest);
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
    auto result = outcome(owner_.profile_.pdi, result_.detail.code);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    const bool direct = owner_.profile_.pdi == SpiPdi::Direct
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
                        && !system_.parallelDirect()
#endif
                        ;
    if (direct) result.validation = recipe_.result();
#endif
    if (!active_) {
        // The post-write recovery wait can fail before the first exchange.
        result.detail.attempt = result_.detail.attempt;
        result.detail.open = result_.detail.open;
        return result;
    }
    auto& d = result.detail;
    if (validating_) {
        result.target = recipe_.next();
        if (!result.target) return outcome(owner_.profile_.pdi, Code::InvalidRequest);
    }

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (direct) {
        const auto bytes = recipe_.directBytes(owner_.profile_, owner_.port_.maxBytes, validating_);
        if (!bytes) {
            result.detail.code = Code::FrameTooLarge;
            result.validation.directStatus = DirectStatus::FrameTooLarge;
            releaseDiscovery(result.detail);
            return result;
        }
        auto remaining = *bytes;
        std::uint32_t pauses{};
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        // Every recipe field fits one DWORD. Include the timed bootstrap
        // before WAIT_ACK can be trusted, and a fallback for every read.
        if (owner_.profile_.segments)
            pauses = 2u * (recipe_.minimumReads() - unsigned(validating_));
        const bool mux = owner_.profile_.directWait == DirectWait::WaitAck && !muxChecked_;
        if (owner_.profile_.setConfig && !owner_.configConfirmed_ && !validating_) {
            if (owner_.port_.maxBytes < 40) {
                d.code = Code::FrameTooLarge;
                result.validation.directStatus = DirectStatus::FrameTooLarge;
                releaseDiscovery(d);
                return result;
            }
            if (result_.matched() && !mux) return advanceConfig(remaining,pauses);
            remaining += static_cast<std::uint16_t>(40 + detail::hostLayout(owner_.profile_,true).read);
        }
        if (mux && result_.matched()) {
            system_.reserve(0,0,pauses,remaining);
            return checkWaitMux();
        }
        if (mux) remaining += static_cast<std::uint16_t>(
            detail::hostLayout(owner_.profile_,owner_.configConfirmed_).read);
#endif
        system_.reserve(0, 0, pauses, remaining);
    } else
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (detail::beckhoff(owner_.profile_.pdi)) {
        const auto later = recipe_.minimumReads() - unsigned(validating_);
        system_.reserve(0, 0, 0, static_cast<detail::WireCount>(
            later * detail::beckhoffFrameBytes(0, 2, false)));
    } else
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (system_.parallelDirect()) {
        const auto later = recipe_.minimumReads() - unsigned(validating_);
        system_.reserve(0, 0, 0, static_cast<detail::WireCount>(later * system_.parallelCoreCycles(0, 2)));
    } else
#endif
    {
        // Reserve one idle, launch, completion and DATA per later CSR field.
        const auto later = static_cast<std::uint16_t>(recipe_.minimumReads() - (validating_ ? 1 : 0));
        system_.reserve(static_cast<std::uint16_t>(3 * later), later);
    }
    if (!validating_) {
        result_ = discovery_.advance(owner_.profile_, system_, limits_.host);
        if (result_.detail.space == RegisterPath::System || result_.detail.space == RegisterPath::EscDirect)
            checkpoint();
        d = result_.detail;
        result.hostValue = result_.value;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        if (d.code == Code::Success || d.code == Code::Pending)
            result.beckhoffEvents = result_.beckhoffEvents;
#endif
        if (result_.matched()) {
            validating_ = true;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
            if ((owner_.profile_.setConfig && !owner_.configConfirmed_) ||
                owner_.profile_.directWait == DirectWait::WaitAck) validating_ = false;
#endif
            d.code = Code::Pending;
        } else if (d.code != Code::Pending) {
            releaseDiscovery(d);
        }
    } else {
        const auto reply = step_ == Step::Pending ? checkCore()
            : startCore({result.target->address, result.target->widthBytes}, limits_.csr);
        d = reply.detail;
        result.lastCommand = reply.lastCommand;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        if (d.code == Code::Success) result.beckhoffEvents = reply.beckhoffEvents;
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        // The first mandatory recipe field is the read-only PDI Control
        // byte. A mismatch or a lost sample leaves this generation locked.
        if (owner_.configGeneration_ && !owner_.configConfirmed_) {
            owner_.configConfirmed_ = d.code == Code::Success && d.offset == 0x140 &&
                                      recipe_.result().status == StartupStatus::Pending;
            d.open.writePossiblyCommitted = !owner_.configConfirmed_;
        }
        if (muxChecked_ && d.code == Code::Success && d.offset == 0x150 &&
            recipe_.result().status == StartupStatus::Pending) system_.pinVerified();
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
        if (direct && d.code == Code::Success && d.offset == 0x150 &&
            recipe_.result().status == StartupStatus::Pending)
            system_.sampleInterrupts((*reply.value & 4) != 0);
#endif
        if (d.code == Code::Success) {
            // publishCore has already checked and consumed this sample.
            const auto verdict = recipe_.result().status;
            if (verdict == StartupStatus::Pending) {
                d.code = Code::Pending;
            } else {
                if (verdict == StartupStatus::BusyLimit) d.code = Code::NotReady;
                else if (verdict != StartupStatus::Matched) d.code = Code::ConfigurationMismatch;
                // Check the final read again after evaluating the recipe.
                // A concurrent fault must not erase a mismatch or publish Ready.
                system_.publish(d);
                releaseDiscovery(d);
            }
        }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
        if (d.code == Code::Success || d.code == Code::Pending) {
            result.earlyAlEvents = reply.earlyAlEvents;
            result.earlyStatus = reply.earlyStatus;
        }
#endif
    }
    d.operation = startupOperation(owner_.profile_.pdi);
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (d.code != Code::Success && d.code != Code::Pending) result.beckhoffEvents.reset();
#endif
    result.validation = recipe_.result();
    return result;
}

} // namespace lan925x
