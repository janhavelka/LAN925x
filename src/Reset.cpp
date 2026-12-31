#include "ControllerSession.h"
#include "FieldAccess.h"

#include <initializer_list>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Phase = OperationPhase;
using Scope = ResetScope;
using Reg = SystemRegister;

// DS00001909A pp. 38-42, 235 and DS00003421B/3422B pp. 46-50, 304/325.
// 80 ms between the CS edges. The observed time is a whole microsecond and
// can be almost one behind the final key, so wait for one more.
constexpr std::uint32_t chipHoldUs = 80'001;
constexpr std::uint32_t phyHoldUs = 102;
constexpr std::uint8_t keys[]{0x52, 0x45, 0x53};

std::uint32_t request(Scope scope) noexcept {
    switch (scope) {
    case Scope::Digital: return 1;
    case Scope::PhyA: return 2;
    case Scope::PhyB: return 4;
    case Scope::EtherCatCore: return 0x40;
    default: return 0;
    }
}

bool phy(Scope scope) noexcept {
    return scope == Scope::PhyA || scope == Scope::PhyB;
}

// Chip and digital reset restore the SPI counts before recovery.
std::uint16_t recoveryBytes(const SpiProfile& profile, unsigned reads, unsigned keys = 0) noexcept {
    return static_cast<std::uint16_t>(reads * hostReadBytes(profile) + keys * 4);
}

ResetResult refused(Scope scope, Code code) noexcept {
    ResetResult result{};
    result.detail.operation = Operation::Reset;
    result.detail.code = code;
    result.scope = scope;
    return result;
}
} // namespace

Controller::Reset::~Reset() {
    if (session_) session_->~Session();
}

ResetResult Controller::Reset::start(Scope scope, std::int64_t deadlineUs,
                                     std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return refused(scope, Code::Busy);
    const auto& p = owner_.profile_;
    const bool chip = scope == Scope::Chip;
    const auto reg = chip ? FieldSelector{EscRegister::PdiReset} : FieldSelector{Reg::ResetCtl};
    const auto rule = detail::fieldRule(p.device, p.pdi, reg, 0);
    if (!polls || (!chip && !request(scope)) ||
        rule.writer != detail::FieldOwner::Reset || rule.field.writeEffect != WriteEffect::Reset ||
        (chip ? !detail::corePath(rule.field.path) : rule.field.path != RegisterPath::System) ||
        rule.field.widthBytes != (chip ? 1 : 4)) return refused(scope, Code::InvalidRequest);
    if (chip && !owner_.supportsCoreBytes()) return refused(scope, Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(scope, Code::NotReady);

    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Reset));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->system_.resume(owner_.last_);
    owner_.busy_ = session_->active_ = true;
    if (!phy(scope)) {
        owner_.state_ = AccessState::Closed;
        owner_.revokedGeneration_ = owner_.last_.generation;
    }
    result_ = {};
    result_.scope = scope;
    limit_ = left_ = polls;
    keyIndex_ = 0;
    step_ = Step::Guard;
    if (chip) {
        result_.straps = p.device == Device::Lan9252 ? StrapSampling::All : StrapSampling::ExceptClock;
        session_->field_ = {rule.field.address, 1};
    }
    return check();
}

// A quad I/O SPI read needs one more dummy byte than SQI. Reserve
// that difference before issuing the reset that changes command width.
inline std::uint16_t Controller::Reset::extraResetBytes(unsigned reads) const noexcept {
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (owner_.profile_.lanes == LaneFormat::Sqi && owner_.spiFormat_ == LaneFormat::QuadIo)
        return static_cast<std::uint16_t>(reads);
#else
    (void)reads;
#endif
    return 0;
}

void Controller::Reset::guard() noexcept {
    // An ignored write could look successful when a sleeping part wakes.
    // Require a live signature and READY before even staging a command.
    const auto scope = result_.scope;
    const bool chip = scope == Scope::Chip;
    auto& system = session_->system_;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (chip && detail::beckhoff(owner_.profile_.pdi))
        system.reserve(3, 0, chipHoldUs, 3 * detail::beckhoffFrameBytes(0x41, 1, true));
    else
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (scope == Scope::Digital && owner_.parallelBinding())
        system.reserve(2, 1); // Account for native strobes and indexed discovery.
    else if (chip && system.parallelDirect())
        system.reserve(3, 0, chipHoldUs, static_cast<detail::WireCount>(3 * system.parallelCoreCycles(0x41, 1)));
    else
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    // Three direct byte writes, then the ignored CS, signature and READY.
    if (chip && owner_.profile_.pdi == SpiPdi::Direct)
        system.reserve(0,0,chipHoldUs + 3*detail::directHoldUs,
                       static_cast<std::uint16_t>(recoveryBytes(owner_.profile_,3,3) + extraResetBytes(3)));
    else
#endif
    if (scope == Scope::Digital)
        system.reserve(0,1,0,static_cast<std::uint16_t>(recoveryBytes(owner_.profile_,2) + extraResetBytes(2)));
    else
        system.reserve(chip ? 8 : 2, chip ? 6 : 1,
                       chip ? chipHoldUs : phy(scope) ? phyHoldUs : 0, chip ? extraResetBytes(3) : 0);
    auto& d = result_.detail;
    for (const auto reg : {Reg::ByteTest, Reg::HwCfg}) {
        const auto reply = system.read(reg, 0, reg == Reg::ByteTest ? 1 : 0);
        d = reply.detail;
        d.phase = reg == Reg::ByteTest ? Phase::ByteTest : Phase::HwCfg;
        system.publish(d);
        if (d.code != Code::Success) return;
        d.code = detail::checkHostSample(owner_.profile_, reg, *reply.value);
        if (d.code != Code::Success) {
            result_.sample = reply.value;
            return;
        }
    }
    step_ = chip ? Step::Key : Step::Request;
    d.code = Code::Pending;
}

void Controller::Reset::advanceKey() noexcept {
    auto& s = *session_;
    const bool final = keyIndex_ == 2;
    result_.key = keys[keyIndex_];
    detail::CoreReply reply{};
    s.key_ = final ? Session::Key::Final : Session::Key::Intermediate;
    s.field_.data = result_.key;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (detail::beckhoff(owner_.profile_.pdi)) {
        s.system_.reserve(3, 0, chipHoldUs, static_cast<detail::WireCount>(
            (2u - keyIndex_) * detail::beckhoffFrameBytes(0x41, 1, true)));
        reply = s.writeDirect();
        if (final && reply.detail.code == Code::Success) reply.detail.code = Code::Pending;
    } else
#endif
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (s.system_.parallelDirect()) {
        s.system_.reserve(3, 0, chipHoldUs, static_cast<detail::WireCount>(
            (2 - keyIndex_) * s.system_.parallelCoreCycles(0x41, 1)));
        reply = s.writeDirect();
        if (final && reply.detail.code == Code::Success) {
            s.system_.bootstrapParallel();
            reply.detail.code = Code::Pending;
        }
    } else
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (owner_.profile_.pdi == SpiPdi::Direct) {
        // Consecutive commands to 0041. Wait after each posted write,
        // with no intervening bus traffic or CMD completion on this map.
        const unsigned later = 2u - keyIndex_;
        s.system_.reserve(0,0,chipHoldUs + (later+1)*detail::directHoldUs,
                          static_cast<std::uint16_t>(recoveryBytes(owner_.profile_,3,later) + extraResetBytes(3)));
        reply = s.writeDirect();
        if (final && reply.detail.code == Code::Success) reply.detail.code = Code::Pending;
    } else
#endif
    {
        // Later keys need idle, DATA, CMD and (except the last) completion.
        const std::uint16_t reads = keyIndex_ == 0 ? 6 : final ? 3 : 4;
        const std::uint16_t writes = keyIndex_ == 0 ? 4 : final ? 0 : 2;
        s.system_.reserve(reads, writes, chipHoldUs, extraResetBytes(3));
        if (step_ == Step::Key) {
            s.left_ = limit_;
            reply = s.launchCore();
        } else {
            reply = s.checkCore();
        }
    }
    result_.lastCommand = reply.lastCommand;
    auto& d = result_.detail;
    d = reply.detail;
    if (d.code == Code::Success) {
        ++keyIndex_;
        step_ = Step::Key;
        d.code = Code::Pending;
    } else if (d.code == Code::Pending) {
        if (!final) {
            step_ = Step::WaitKey;
        } else if (!s.system_.canWait(chipHoldUs)) {
            d.code = Code::Deadline;
        } else {
            // No CMD completion is expected. Schedule from the last
            // observation after CS release, with no delay inside a call.
            result_.checkAfterUs = s.system_.last().nowUs + chipHoldUs;
            step_ = Step::Hold;
            s.system_.finishHold(chipHoldUs);
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
            owner_.restoreSpi();
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
            s.system_.configured(false);
#endif
        }
    }
}

void Controller::Reset::readPhyReset() noexcept {
    auto& system = session_->system_;
    const bool before = step_ == Step::Request;
    const auto reply = system.read(Reg::ResetCtl, 0, before ? 1 : 0, before ? 1 : 0);
    const auto completedUs = system.last().nowUs;
    auto& d = result_.detail;
    d = reply.detail;
    d.phase = Phase::ResetPoll;
    system.publish(d);
    if (d.code != Code::Success) return;
    result_.sample = reply.value;
    const auto word = *reply.value;
    if (word == 0xFFFFFFFFu) {
        d.code = Code::FloatingBus;
    } else if (word & (request(Scope::Digital) | request(Scope::EtherCatCore))) {
        owner_.revokedGeneration_ = owner_.last_.generation;
        d.code = Code::Invalidated;
    } else if (word & request(result_.scope)) {
        // RESET_CTL ignores a write to an asserted bit. Never claim
        // completion of an earlier request as our own.
        if (before) d.code = Code::Busy;
        else d.code = --left_ ? Code::Pending : Code::NotReady;
    } else if (!before && completedUs - beforePhyWriteUs_ < phyHoldUs) {
        // Even counting the write and read, the minimum hold cannot fit.
        d.code = Code::Invalidated;
    }
}

void Controller::Reset::recover() noexcept {
    auto& system = session_->system_;
    auto& d = result_.detail;
    const auto scope = result_.scope;
    result_.key = 0;
    result_.sample.reset();
    if (step_ == Step::Phy) return readPhyReset();
    if (step_ == Step::Request) {
        system.reserve(0, 0, phy(scope) ? phyHoldUs : 0);
        if (phy(scope)) {
            readPhyReset();
            if (d.code != Code::Success) return;
            result_.sample.reset();
        }
        bool spiDigital = scope == Scope::Digital;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        if (owner_.parallelBinding()) spiDigital = false;
#endif
        if (spiDigital) system.reserve(0,0,0,static_cast<std::uint16_t>(
            recoveryBytes(owner_.profile_,2) + extraResetBytes(2)));
        const auto reply = system.write(Reg::ResetCtl, request(scope), 0, spiDigital ? 0 : phy(scope) ? 1 : 2);
        d = reply.detail;
        system.reserve(0, 0);
        d.phase = Phase::ResetRequest;
        system.publish(d);
        if (d.code == Code::Success) {
            if (phy(scope)) beforePhyWriteUs_ = reply.admittedUs;
            d.code = Code::Pending;
            step_ = phy(scope) ? Step::Phy : Step::ByteTest;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
            if (!phy(scope) && system.parallelDirect()) system.bootstrapParallel();
#endif
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
            if (spiDigital) owner_.restoreSpi();
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
            // Table 6-1 resets SPI on DIGITAL_RST. For core-only reset
            // expect retained counts when host access resumes (p. 49).
            if (scope == Scope::Digital) system.configured(false);
#endif
        }
        return;
    }
    if (step_ == Step::Hold) {
        d.phase = Phase::ResetHold;
        d.attempt = {};
        system.publish(d);
        if (d.code != Code::Pending) return;
        if (system.last().nowUs < *result_.checkAfterUs) {
            if (!--left_) d.code = Code::NotReady;
            return;
        }
        result_.checkAfterUs.reset();
        left_ = limit_;
    }

    const bool wake = step_ == Step::Hold;
    const auto reg = step_ == Step::Ready ? Reg::HwCfg : Reg::ByteTest;
    const auto reply = system.read(reg, 0, wake ? 2 : reg == Reg::ByteTest ? 1 : 0);
    d = reply.detail;
    d.phase = reg == Reg::HwCfg ? Phase::HwCfg : Phase::ByteTest;
    system.publish(d);
    bool indexPoll = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    indexPoll = reply.indexPoll && d.code == Code::ByteOrder;
#endif
    if (d.code != Code::Success && !indexPoll) return;
    result_.sample = reply.value;
    if (reply.value && d.code == Code::Success)
        d.code = detail::checkHostSample(owner_.profile_, reg, *reply.value);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    // HBI can already be live on the first read after the external hold.
    if (owner_.parallelBinding() && wake && d.code == Code::Success) {
        step_ = Step::Ready;
        left_ = limit_;
        d.code = Code::Pending;
        return;
    }
#endif
    if (wake) {
        // The interface ignores pins until a rising CS after initialization.
        // An uninterrupted live signature could be a stuck final command.
        if (d.code == Code::Success) d.code = Code::Invalidated;
        else {
            step_ = Step::ByteTest;
            d.code = Code::Pending;
        }
    } else if (d.code == Code::Success && step_ == Step::ByteTest) {
        step_ = Step::Ready;
        left_ = limit_;
        d.code = Code::Pending;
    } else if ((d.code == Code::ByteOrder || d.code == Code::NotReady) && --left_) {
        d.code = Code::Pending;
    }
}

ResetResult Controller::Reset::check() noexcept {
    if (running_) return refused(result_.scope, Code::Busy);
    if (!session_) return refused(result_.scope, Code::InvalidRequest);
    running_ = true;
    const bool key = step_ == Step::Key || step_ == Step::WaitKey;
    const bool guardStep = step_ == Step::Guard;
    const bool recovering = !guardStep && !key && step_ != Step::Request;
    if (guardStep) guard();
    else if (key) advanceKey();
    else recover();
    auto& d = result_.detail;
    d.operation = Operation::Reset;
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
    if (d.code == Code::Success && phy(result_.scope))
        ++owner_.wakeEpoch_[result_.scope == Scope::PhyA ? 0 : 1];
#endif
#if defined(LAN925X_ENABLE_SIGNAL_QUALITY) && LAN925X_ENABLE_SIGNAL_QUALITY
    if (d.code == Code::Success) {
        if (result_.scope == Scope::Chip) owner_.resetSignalQuality(3);
        if (phy(result_.scope)) owner_.resetSignalQuality(result_.scope == Scope::PhyA ? 1 : 2);
    }
#endif
    if (d.code != Code::Success) {
        // A later refusal cannot undo an earlier key or reset request.
        if (keyIndex_ || recovering ||
            (d.phase == Phase::ResetRequest && d.attempt.deviceEffectPossible))
            d.open.writePossiblyCommitted = true;
        if (recovering && result_.scope == Scope::Chip && owner_.profile_.pdi == SpiPdi::Compatibility)
            d.open.csrCommandOutstanding = true;
    }
    if (d.code != Code::Pending) {
        if (!d.deviceEffectPossible && !d.open.busNotReleased && !d.attempt.generationChanged &&
            !d.attempt.invalidTime) {
            owner_.state_ = session_->prior_;
            owner_.revokedGeneration_.reset();
        }
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

} // namespace lan925x
