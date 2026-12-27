#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
#include "ControllerSession.h"
#include "EepromAccess.h"

#include <iterator>
#include <limits>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using E = EscRegister;
using W = WriteEffect;
using Result = EepromMaintenanceResult;

// DS00001909A pp.260-263, DS00003421B pp.331-334, DS00003422B pp.353-356.
// One claim for the entire comparison, change and verification. Only a
// status poll can repeat. Idle refusal skips directly to checked release.
enum Action {
    Link, Initial, Free, Assigned, Claim, Held, Idle, ReadAddress, CheckReadAddress,
    PreRead, PollBefore, Before, WriteAddress, CheckWriteAddress, Stage, CheckStage,
    Write, PollWrite, VerifyRead, PollAfter, After, Reload, PollReload, Release, Released
};

constexpr Action writePlan[]{
    Link, Initial, Free, Assigned, Claim,
    Held, Assigned, Idle, ReadAddress, CheckReadAddress,
    Held, Assigned, Idle, PreRead, PollBefore, Held, Assigned, Before,
    Held, Assigned, Idle, WriteAddress, CheckWriteAddress,
    Held, Assigned, Idle, Stage, CheckStage,
    Held, Assigned, Idle, Write, PollWrite,
    Held, Assigned, Idle, ReadAddress, CheckReadAddress,
    Held, Assigned, Idle, VerifyRead, PollAfter, Held, Assigned, After,
    Held, Assigned, Release, Released
};
constexpr Action reloadPlan[]{
    Link, Initial, Free, Assigned, Claim,
    Held, Assigned, Idle, Reload, PollReload,
    Held, Assigned, Release, Released
};
constexpr unsigned releaseSteps = 4; // Held, Assigned, Release, Released in both plans.

struct Plan {
    const Action* actions;
    unsigned count;
};
constexpr Plan plan(Operation op) noexcept {
    return op == Operation::EepromReload ? Plan{reloadPlan,std::size(reloadPlan)} :
                                           Plan{writePlan,std::size(writePlan)};
}

constexpr E field(Action a) noexcept {
    switch (a) {
    case Link: return E::DlStatus;
    case Assigned: return E::EepromConfiguration;
    case Free: case Claim: case Held: case Release: case Released: return E::EepromPdiAccess;
    case ReadAddress: case CheckReadAddress: case WriteAddress: case CheckWriteAddress:
        return E::EepromAddress;
    case Stage: case CheckStage: case Before: case After: return E::EepromData;
    default: return E::EepromControlStatus;
    }
}

constexpr W effect(Action a) noexcept {
    switch (a) {
    case Claim: case Release: return W::Fields;
    case ReadAddress: case WriteAddress: case Stage: return W::Stage;
    case PreRead: case Write: case VerifyRead: case Reload: return W::Command;
    default: return W::Unavailable;
    }
}

constexpr bool poll(Action a) noexcept {
    return a == PollBefore || a == PollAfter || a == PollWrite || a == PollReload;
}

EepromCommandResult& command(Result& r, Action a) noexcept {
    if (a == PreRead || a == PollBefore) return r.preRead;
    if (a == VerifyRead || a == PollAfter) return r.verifyRead;
    return r.change;
}

Result refused(Operation op, Code code) noexcept {
    Result r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}
} // namespace

Controller::EepromMaintenance::~EepromMaintenance() {
    if (session_) session_->~Session();
}

Result Controller::EepromMaintenance::startWrite(
    std::uint32_t word, std::uint32_t capacity, std::uint16_t expected, std::uint16_t replacement,
    std::int64_t deadline, std::uint16_t limit, std::uint16_t csr) noexcept {
    return begin(Operation::EepromWrite,word,capacity,expected,replacement,deadline,limit,csr);
}

Result Controller::EepromMaintenance::begin(
    Operation op, std::uint32_t word, std::uint32_t capacity,
    std::uint16_t expected, std::uint16_t replacement,
    std::int64_t deadline, std::uint16_t limit, std::uint16_t csr) noexcept {
    if (session_ || owner_.busy_) return refused(op,Code::Busy);
    const auto& p = owner_.profile_;
    const auto size = owner_.board_.addressBytes;
    const unsigned window = p.device == Device::Lan9252 ? 4u : 8u;
    const bool writing = op == Operation::EepromWrite;
    if (!p.externalEepromDefaults || p.pdi != SpiPdi::Compatibility || limit < 2 || !csr ||
        (writing && (!detail::eepromCapacity(size,capacity) || word >= capacity)))
        return refused(op,Code::InvalidRequest);
    const auto sequence = plan(op);
    std::uint32_t commands{};
    for (unsigned i = 0; i < sequence.count; ++i) {
        const auto a = sequence.actions[i];
        if (!detail::eepromField(p,field(a),effect(a),window)) return refused(op,Code::InvalidRequest);
        commands += poll(a) ? limit : 1u;
    }
    if (commands > (std::numeric_limits<std::uint32_t>::max)() / 9 / (std::uint32_t{csr} + 3u))
        return refused(op,Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(op,Code::NotReady);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(EepromMaintenance));
    session_ = ::new (storage_) Session(owner_,deadline);
    session_->beginGroup();
    result_ = {};
    result_.detail.operation = op;
    result_.generation = owner_.last_.generation;
    result_.wordAddress = word;
    // Keep the entire READ window in range, even for the last word.
    readAddress_ = writing && capacity - word < window/2 ? capacity - window/2 : word;
    expected_ = expected;
    replacement_ = replacement;
    limit_ = limit;
    csrPolls_ = csr;
    step_ = 0;
    return check();
}

void Controller::EepromMaintenance::observe(std::uint32_t value) noexcept {
    auto& r = result_;
    auto& d = r.detail;
    auto& code = d.code;
    const auto sequence = plan(d.operation);
    const auto a = sequence.actions[step_];
    const auto stopIdle = [&](Code reason) {
        if (a == Initial) code = reason;
        else {
            r.refusal = reason;
            step_ = sequence.count - releaseSteps;
            code = Code::Pending;
        }
    };
    switch (a) {
    case Link:
        r.dlStatus = static_cast<std::uint16_t>(value);
        if (value == 0xFFFF) code = Code::FloatingBus;
        break;
    case Assigned:
        r.configuration = static_cast<std::uint8_t>(value);
        if (value != 1) code = Code::ConfigurationMismatch;
        break;
    case Free: case Held: case Released:
        r.access = static_cast<std::uint8_t>(value);
        if (a == Free && value) code = Code::Busy;
        if (a == Held && value != 1) code = Code::Invalidated;
        if (a == Released) {
            if (value) code = Code::CleanupError;
            else d.open.eepromClaimUnresolved = false;
        }
        break;
    case CheckReadAddress: case CheckWriteAddress:
        if (value != (a == CheckReadAddress ? readAddress_ : r.wordAddress)) code = Code::Invalidated;
        break;
    case CheckStage:
        if (static_cast<std::uint16_t>(value) != replacement_) code = Code::Invalidated;
        break;
    case Before: case After: {
        const auto word = static_cast<std::uint16_t>(value >> (16 * ((r.wordAddress-readAddress_) & 1)));
        (a == Before ? r.before : r.after) = word;
        if (word != (a == Before ? expected_ : replacement_)) stopIdle(Code::ConfigurationMismatch);
        break;
    }
    default: {
        auto& cmd = command(r,a);
        r.lastStatus = static_cast<std::uint16_t>(value);
        if (a == Initial) r.initialStatus = r.lastStatus;
        if (poll(a)) ++cmd.polls;
        const unsigned expected = (owner_.board_.addressBytes == 2 ? 128u : 0u) |
                                  (owner_.profile_.device == Device::Lan9252 ? 0u : 64u);
        // Loading is legitimate while a RELOAD is busy, never on final idle.
        const bool loading = a == PollReload && (value & 0x8000);
        const unsigned busy = a == PollWrite ? 0x8200u : a == PollReload ? 0x8400u : 0x8100u;
        if (value == 0xFFFF) code = Code::FloatingBus;
        else if (!(*r.dlStatus & 1)) code = Code::NotReady;
        else if ((value & (loading ? 0x08E0u : 0x18E0u)) != expected) code = Code::ConfigurationMismatch;
        else if (value & 0x8700) {
            if (!poll(a)) code = Code::Busy;
            else if ((value & 0xE700) != busy) code = Code::Invalidated;
            else {
                cmd.sawBusy = true;
                code = cmd.polls == limit_ ? Code::NotReady : Code::Pending;
            }
        } else {
            d.open.eepromCommandOutstanding = false;
            if ((value & 0x6000) || (poll(a) && !cmd.sawBusy)) stopIdle(Code::NotReady);
            // ECAT alone sets enable. It can expire at the next SOF.
            else if (d.operation == Operation::EepromWrite && r.change.launch == CoreEffect::None &&
                     !(value & 1)) stopIdle(Code::NotReady);
        }
        break;
    }
    }
}

Result Controller::EepromMaintenance::check() noexcept {
    const auto op = result_.detail.operation;
    if (running_) return refused(op,Code::Busy);
    if (!session_) return refused(op,Code::InvalidRequest);
    running_ = true;
    auto& r = result_;
    auto& d = r.detail;
    const auto sequence = plan(op);
    const auto a = sequence.actions[step_];
    const auto& p = owner_.profile_;
    const auto info = detail::fieldRule(p.device,p.pdi,field(a),0).field;
    detail::CoreRequest request{info.address,info.widthBytes};
    CoreEffect* write = nullptr;
    switch (a) {
    case Claim: request.data = 1; write = &r.claim; break;
    case ReadAddress:
        request.data = readAddress_;
        write = r.before ? &r.verifyRead.addressWrite : &r.preRead.addressWrite;
        break;
    case WriteAddress: request.data = r.wordAddress; write = &r.change.addressWrite; break;
    case Stage: request.width = 2; request.data = replacement_; write = &r.dataWrite; break;
    case CheckStage: request.width = 4; break;
    case Before: case After:
        request.width = 4;
        if (r.wordAddress - readAddress_ >= 2) request.address += 4;
        break;
    case PreRead: case VerifyRead: case Write: case Reload:
        request.data = a == Write ? 0x0200u : a == Reload ? 0x0400u : 0x0100u;
        write = &command(r,a).launch;
        break;
    case Release: request.data = 0; write = &r.release; break;
    default: break;
    }
    r.address = static_cast<std::uint16_t>(request.address);
    unsigned reads = poll(a) && !command(r,a).sawBusy ? 1u : 0u, writes = 0;
    for (unsigned i = step_ + 1; i < sequence.count; ++i) {
        const auto later = sequence.actions[i];
        if (effect(later) != W::Unavailable) ++writes;
        else reads += poll(later) ? 2u : 1u;
    }
    const auto reply = session_->advanceGroup(request,csrPolls_,reads,writes,r.lastCommand);
    const auto prior = d.open;
    d = reply.detail;
    d.operation = op;
    d.open.eepromClaimUnresolved = prior.eepromClaimUnresolved;
    d.open.eepromCommandOutstanding = prior.eepromCommandOutstanding;
    r.lastCommand = reply.lastCommand;
    if (write) {
        if (d.phase == OperationPhase::CsrLaunch && d.attempt.deviceEffectPossible) {
            *write = CoreEffect::Possible;
            if (a == Claim) d.open.eepromClaimUnresolved = true;
            if (effect(a) == W::Command) d.open.eepromCommandOutstanding = true;
            // Survives a lost reply and destruction of a pending workspace.
            if (a == Reload) owner_.revokedGeneration_ = r.generation;
        }
        if (d.code == Code::Success) *write = CoreEffect::Completed;
    }
    if (reply.value) observe(*reply.value);
    if (d.code == Code::Success && ++step_ < sequence.count) d.code = Code::Pending;
    if (d.code != Code::Pending && step_ >= sequence.count - releaseSteps) {
        if (d.code != Code::Success) r.releaseFailure = d.code;
        if (r.refusal) d.code = *r.refusal;
    }
    // Even completed CSR writes can leave the actual change uncertain.
    if (r.change.launch != CoreEffect::None && d.code != Code::Success)
        d.open.writePossiblyCommitted = true;
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        if (op == Operation::EepromReload && d.code == Code::Success) owner_.state_ = AccessState::Closed;
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return r;
}

} // namespace lan925x
#endif
