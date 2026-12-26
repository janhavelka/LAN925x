#include "ControllerSession.h"
#include "FieldAccess.h"

#include <iterator>
#include <limits>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using E = EscRegister;
using W = WriteEffect;
using Owner = detail::FieldOwner;

// DS00001909A pp.264-267, DS00003421B pp.335-338, DS00003422B pp.357-360.
// The master must keep assignment stable. Check ECAT and PDI separately,
// including Force, then confirm control, write enable and idle.
enum Action {
    Initial, Ecat, Free, Claim, Held, Idle, SavePhy, SaveRegister, SaveData,
    SelectPhy, SelectRegister, CheckPhy, CheckRegister, Read, PollRead, Data,
    Stage, CheckStage, Write, PollWrite, RestorePhy, RestoreRegister, RestoreData,
    PriorPhy, PriorRegister, PriorData, Release, Released
};
constexpr Action begin[]{
    Initial, Ecat, Free, Claim,
    Ecat, Held, Idle, SavePhy, SaveRegister, SaveData,
    Ecat, Held, Idle, SelectPhy, SelectRegister, CheckPhy, CheckRegister,
    Ecat, Held, Idle, Read, PollRead,
    Ecat, Held, Idle, Data
};
constexpr Action update[]{
    Ecat, Held, Idle, Stage, CheckStage, CheckPhy, CheckRegister,
    Ecat, Held, Idle, Write, PollWrite
};
constexpr Action cleanup[]{
    Ecat, Held, Idle, RestorePhy, RestoreRegister, RestoreData, PriorPhy, PriorRegister, PriorData,
    Ecat, Held, Idle, Release, Released
};
constexpr unsigned restore = std::size(begin) + std::size(update);
constexpr unsigned end = restore + std::size(cleanup);

constexpr Action action(unsigned i) noexcept {
    if (i < std::size(begin)) return begin[i];
    if (i < restore) return update[i - std::size(begin)];
    return cleanup[i - restore];
}

constexpr unsigned next(unsigned i, bool writing) noexcept {
    return !writing && i+1 == std::size(begin) ? restore : i+1;
}

constexpr E field(Action a) noexcept {
    switch (a) {
    case Ecat: return E::MiiEcatAccess;
    case Free: case Claim: case Held: case Release: case Released: return E::MiiPdiAccess;
    case SavePhy: case SelectPhy: case CheckPhy: case RestorePhy: case PriorPhy:
        return E::MiiPhyAddress;
    case SaveRegister: case SelectRegister: case CheckRegister: case RestoreRegister: case PriorRegister:
        return E::MiiRegisterAddress;
    case SaveData: case Data: case Stage: case CheckStage: case RestoreData: case PriorData:
        return E::MiiData;
    default: return E::MiiControlStatus;
    }
}

constexpr W effect(Action a) noexcept {
    switch (a) {
    case Claim: case Release: return W::Fields;
    case SelectPhy: case SelectRegister: case Stage:
    case RestorePhy: case RestoreRegister: case RestoreData: return W::Stage;
    case Read: case Write: return W::Command;
    default: return W::Unavailable;
    }
}

bool allowed(const SpiProfile& p, Action a) noexcept {
    const auto reg = field(a);
    const auto rule = detail::fieldRule(p.device, p.pdi, reg, 0);
    const auto& info = rule.field;
    const unsigned width = reg == E::MiiControlStatus || reg == E::MiiData ? 2u : 1u;
    if (info.path != RegisterPath::EscCsr || info.widthBytes != width ||
        info.address % width || info.address > 0x1000u - width) return false;
    if (effect(a) == W::Unavailable)
        return rule.reader == Owner::Mii && info.readEffect == ReadEffect::Observe;
    return rule.writer == Owner::Mii && info.writeEffect == effect(a);
}

// Tables 11-11 and 10-12. Preserve identity, mode and address (18).
// No MMD or vendor-specific access on an external PHY.
bool permitted(Operation op, bool external, std::uint32_t number,
               std::uint32_t mask, std::uint32_t value) noexcept {
    if (op == Operation::MiiWrite) {
        // Integrated interrupt enables (pp.172-173,232-233,253-254)
        // or standard external pause advertisement. Never copy commands.
        const auto bits = external ? 0x0C00u : 0x03FEu;
        return number == (external ? 4u : 30u) && mask && !(mask & ~std::uint32_t{bits}) &&
               !(value & ~mask);
    }
    const bool consume = number == 1 || number == 6 || (!external && number == 29);
    if (consume) return op == Operation::MiiConsume;
    return op == Operation::MiiRead && (number <= 8 || (!external &&
           (number == 18 || number == 26 || number == 30 || number == 31)));
}

MiiResult refused(Operation op, Code code) noexcept {
    MiiResult r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}
} // namespace

Controller::Mii::~Mii() {
    if (session_) session_->~Session();
}

MiiResult Controller::Mii::startRead(MiiPhy phy, std::uint32_t number, std::int64_t deadline,
                                     std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::MiiRead,phy,number,0,0,deadline,limit,csr);
}

MiiResult Controller::Mii::startConsume(MiiPhy phy, std::uint32_t number, std::int64_t deadline,
                                        std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::MiiConsume,phy,number,0,0,deadline,limit,csr);
}

MiiResult Controller::Mii::startWrite(MiiPhy phy, std::uint32_t number, std::uint32_t mask,
                                      std::uint32_t value, std::int64_t deadline,
                                      std::uint16_t limit, std::uint16_t csr) noexcept {
    return start(Operation::MiiWrite,phy,number,mask,value,deadline,limit,csr);
}

MiiResult Controller::Mii::start(Operation op, MiiPhy phy, std::uint32_t number, std::uint32_t mask,
                                 std::uint32_t value, std::int64_t deadline,
                                 std::uint16_t limit, std::uint16_t csr) noexcept {
    if (session_ || owner_.busy_) return refused(op,Code::Busy);
    const auto& p = owner_.profile_;
    // StartupRecipe checked Product ID bits 33:32 against this immutable
    // declaration. Tables 14-1/13-1 and external routing pp.203/270/291.
    const auto mode = owner_.board_.chipMode.value_or(255);
    const bool external = phy == MiiPhy::External;
    const bool writing = op == Operation::MiiWrite;
    if (external_) {
        if (mode < 2 || external_->address != (mode == 3 ? 0u : 2u))
            return refused(op,Code::InvalidRequest);
        // DS00001909A p.205. No auto-negotiation on a fiber port.
        if (external_->medium == ExternalPhy::Medium::Fiber) {
            if (p.device != Device::Lan9252 || external_->pauseAdvertisement ||
                (external && number > 3)) return refused(op,Code::InvalidRequest);
        } else if (external_->medium != ExternalPhy::Medium::Copper)
            return refused(op,Code::InvalidRequest);
    }
    const auto fields = std::uint32_t{limit} * (writing ? 2u : 1u) +
                        (writing ? end-2 : end-std::size(update)-1);
    if (p.pdi != SpiPdi::Compatibility || !p.externalEepromDefaults ||
        mode > 3 || (p.device == Device::Lan9252 && mode == 1) ||
        (phy != MiiPhy::A && phy != MiiPhy::B && !external) ||
        (external && (!external_ || (writing && !external_->pauseAdvertisement))) ||
        !permitted(op,external,number,mask,value) || limit < 2 || !csr ||
        fields > (std::numeric_limits<std::uint32_t>::max)() / 9 / (std::uint32_t{csr}+3u))
        return refused(op,Code::InvalidRequest);
    for (unsigned i = 0; i < end; i = next(i,writing))
        if (!allowed(p,action(i))) return refused(op,Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(op,Code::NotReady);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Mii));
    session_ = ::new (storage_) Session(owner_,deadline);
    session_->beginGroup();
    result_ = {};
    result_.detail.operation = op;
    result_.generation = owner_.last_.generation;
    result_.chipMode = mode;
    result_.phyAddress = external ? static_cast<std::uint8_t>(external_->address) :
                         phy == MiiPhy::B ? 1 : mode == 3 ? 2 : 0;
    result_.registerNumber = static_cast<std::uint8_t>(number);
    limit_ = limit;
    csrPolls_ = csr;
    mask_ = static_cast<std::uint16_t>(mask);
    value_ = static_cast<std::uint16_t>(value);
    step_ = 0;
    outcome_ = Code::Success;
    return check();
}

void Controller::Mii::observe(std::uint16_t v) noexcept {
    auto& r = result_;
    auto& d = r.detail;
    auto& code = d.code;
    const auto a = action(step_);
    switch (a) {
    case Ecat:
        r.ecatAccess = static_cast<std::uint8_t>(v);
        if (v) code = d.open.miiClaimUnresolved ? Code::Invalidated : Code::Busy;
        break;
    case Free: case Held: case Released:
        r.pdiAccess = static_cast<std::uint8_t>(v);
        if (a == Free && v) code = Code::Busy;
        if (a == Held && v != 1) code = Code::Invalidated;
        if (a == Released) {
            if (v) code = Code::CleanupError;
            else d.open.miiClaimUnresolved = false;
        }
        break;
    case Initial: case Idle: case PollRead: case PollWrite: {
        r.lastStatus = v;
        if (a == Initial) r.initialStatus = v;
        const bool poll = a == PollRead || a == PollWrite;
        auto& count = a == PollWrite ? r.writePolls : r.readPolls;
        if (poll) {
            ++count;
            (a == PollRead ? r.readStatus : r.writeStatus) = v;
        }
        const bool requireDetectionOff = (r.registerNumber == 4 && mask_) ||
            (external_ && external_->medium == ExternalPhy::Medium::Fiber);
        if (v == 0xFFFF) code = Code::FloatingBus;
        else if ((v & 0xFA) != 2 || ((v ^ *r.initialStatus) & 4) ||
                 (requireDetectionOff && (v & 4))) code = Code::ConfigurationMismatch;
        else if (a != Initial && !(v & 1)) code = Code::Invalidated;
        else if (!poll) {
            if ((v & 0x8300) || (a == Initial && (v & 1))) code = Code::Busy;
            else if ((v & 0x6000) && outcome_ == Code::Success) code = Code::NotReady;
        } else if (v & 0x8300) {
            if ((v & 0xE300) != (a == PollRead ? 0x8100 : 0x8200)) code = Code::Invalidated;
            else code = count == limit_ ? Code::NotReady : Code::Pending;
        } else {
            d.open.miiCommandOutstanding = false;
            // Command bits self-clear. Immediate idle alone cannot
            // distinguish a missed launch from a completed command.
            if (count == 1 || (v & 0x6000)) {
                outcome_ = Code::NotReady;
                step_ = restore;
                code = Code::Pending;
            } else if (a == PollRead) r.read = CoreEffect::Completed;
            else r.write = CoreEffect::Completed;
        }
        break;
    }
    case SavePhy: case SaveRegister:
        if (v > 31) code = Code::ConfigurationMismatch;
        else (a == SavePhy ? savedPhy_ : savedRegister_) = static_cast<std::uint8_t>(v);
        break;
    case SaveData: savedData_ = v; break;
    case CheckPhy: if (v != r.phyAddress) code = Code::Invalidated; break;
    case CheckRegister: if (v != r.registerNumber) code = Code::Invalidated; break;
    case Data:
        word_ = v;
        if (mask_) {
            if (r.registerNumber == 30) word_ &= 0x03FE; // Reserved bits write zero.
            else if ((v & 0x521F) != 1) {
                // Require a standard IEEE selector and no reserved/extended page bits.
                outcome_ = Code::ConfigurationMismatch;
                step_ = restore;
                code = Code::Pending;
                break;
            }
            word_ = static_cast<std::uint16_t>((word_ & ~mask_) | value_);
        }
        break;
    case CheckStage: if (v != word_) code = Code::Invalidated; break;
    case PriorPhy: if (v != savedPhy_) code = Code::CleanupError; break;
    case PriorRegister: if (v != savedRegister_) code = Code::CleanupError; break;
    case PriorData:
        r.restored = v == savedData_;
        if (!r.restored) code = Code::CleanupError;
        break;
    default: break;
    }
}

MiiResult Controller::Mii::check() noexcept {
    auto& r = result_;
    auto& d = r.detail;
    const auto op = d.operation;
    if (running_) return refused(op,Code::Busy);
    if (!session_) return refused(op,Code::InvalidRequest);
    running_ = true;
    const auto& p = owner_.profile_;
    const auto a = action(step_);
    const auto info = detail::fieldRule(p.device,p.pdi,field(a),0).field;
    r.address = info.address;
    detail::CoreRequest request{info.address,info.widthBytes};
    switch (a) {
    case Claim: request.data = 1; break;
    case SelectPhy: request.data = r.phyAddress; break;
    case SelectRegister: request.data = r.registerNumber; break;
    case Read: request.data = 0x100; break;
    case Stage: request.data = word_; break;
    case Write: request.data = 0x200; break;
    case RestorePhy: request.data = savedPhy_; break;
    case RestoreRegister: request.data = savedRegister_; break;
    case RestoreData: request.data = savedData_; break;
    case Release: request.data = 0; break;
    default: break;
    }

    // Reserve the entire remaining path, including a busy and an idle
    // sample per command, even across a pause before its first poll.
    const bool writing = op == Operation::MiiWrite;
    unsigned reads = (a == PollRead && !r.readPolls) || (a == PollWrite && !r.writePolls) ? 1u : 0u;
    unsigned writes = 0;
    for (unsigned i = next(step_,writing); i < end; i = next(i,writing)) {
        const auto later = action(i);
        if (effect(later) != W::Unavailable) ++writes;
        else reads += later == PollRead || later == PollWrite ? 2u : 1u;
    }
    const auto reply = session_->advanceGroup(request,csrPolls_,reads,writes,r.lastCommand);
    const auto prior = d.open;
    d = reply.detail;
    d.operation = op;
    d.open.miiClaimUnresolved = prior.miiClaimUnresolved;
    d.open.miiCommandOutstanding = prior.miiCommandOutstanding;
    r.lastCommand = reply.lastCommand;
    if (d.phase == OperationPhase::CsrLaunch && d.attempt.deviceEffectPossible) {
        if (a == Claim) {
            r.claim = CoreEffect::Possible;
            d.open.miiClaimUnresolved = true;
        }
        if (a == Release) r.release = CoreEffect::Possible;
        if (a == Read || a == Write) {
            (a == Read ? r.read : r.write) = CoreEffect::Possible;
            d.open.miiCommandOutstanding = true;
        }
    }
    if (d.code == Code::Success) {
        if (a == Claim) r.claim = CoreEffect::Completed;
        if (a == Release) r.release = CoreEffect::Completed;
        if (reply.value) observe(static_cast<std::uint16_t>(*reply.value));
    }
    if (d.code == Code::Success) {
        step_ = next(step_,writing);
        d.code = step_ == end ? outcome_ : Code::Pending;
        if (d.code == Code::Success) r.data = word_;
    }
    if (r.write == CoreEffect::Possible) d.open.writePossiblyCommitted = true;
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return r;
}

} // namespace lan925x
