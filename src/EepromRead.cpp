#include "ControllerSession.h"
#include "FieldAccess.h"

#include <limits>
#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using E = EscRegister;
using Owner = detail::FieldOwner;
using Write = WriteEffect;

// DS00001909A pp.260-263, DS00003421B pp.331-334, DS00003422B pp.353-356.
// Read 0501 and then 0500 before each write. The network must hold
// assignment throughout. Independent observations cannot enforce that.
enum Step : unsigned {
    Link, Initial, Free, Assigned, Claim, Taken, AddressOwner, BeforeAddress,
    SetAddress, VerifyAddress, Held, CommandOwner, BeforeCommand, Read, Poll,
    DataClaim, DataOwner, Low, High, ReleaseClaim, ReleaseOwner, Release, Released, End
};

constexpr E field(unsigned step) noexcept {
    switch (step) {
    case Link: return E::DlStatus;
    case Assigned: case AddressOwner: case CommandOwner: case DataOwner: case ReleaseOwner:
        return E::EepromConfiguration;
    case Initial: case BeforeAddress: case BeforeCommand: case Read: case Poll:
        return E::EepromControlStatus;
    case SetAddress: case VerifyAddress: return E::EepromAddress;
    case Low: case High: return E::EepromData;
    default: return E::EepromPdiAccess;
    }
}

constexpr Write effect(unsigned step) noexcept {
    switch (step) {
    case Claim: case Release: return Write::Fields;
    case SetAddress: return Write::Stage;
    case Read: return Write::Command;
    default: return Write::Unavailable;
    }
}

bool allowed(const SpiProfile& p, unsigned step, unsigned window) noexcept {
    const auto reg = field(step);
    const auto rule = detail::fieldRule(p.device, p.pdi, reg, 0);
    const auto& info = rule.field;
    const unsigned width = reg == E::EepromData ? window : reg == E::EepromAddress ? 4u :
                           reg == E::EepromControlStatus || reg == E::DlStatus ? 2u : 1u;
    if (info.path != RegisterPath::EscCsr || info.widthBytes != width ||
        info.address % width || info.address > 0x1000u - width) return false;
    if (effect(step) != Write::Unavailable)
        return rule.writer == Owner::Eeprom && info.writeEffect == effect(step);
    return rule.reader == (step == Link ? Owner::Passive : Owner::Eeprom) &&
           info.readEffect == ReadEffect::Observe;
}

EepromReadResult refused(Code code) noexcept {
    EepromReadResult r{};
    r.detail.operation = Operation::EepromRead;
    r.detail.code = code;
    return r;
}
} // namespace

Controller::EepromRead::~EepromRead() {
    if (session_) session_->~Session();
}

EepromReadResult Controller::EepromRead::start(std::uint32_t word, std::uint32_t capacity,
                                               std::int64_t deadlineUs, std::uint16_t limit,
                                               std::uint16_t csrPolls) noexcept {
    if (session_ || owner_.busy_) return refused(Code::Busy);
    const auto& p = owner_.profile_;
    const auto size = owner_.board_.addressBytes;
    const unsigned window = p.device == Device::Lan9252 ? 4u : 8u;
    const auto commands = std::uint32_t{limit} + End - 1u - (window == 4);
    const auto exchanges = std::uint32_t{csrPolls} + 3u;
    if (!p.externalEepromDefaults || p.pdi != SpiPdi::Compatibility ||
        !(size == 1 ? capacity >= 64 && capacity <= 1024 :
          size == 2 && capacity >= 2048 && capacity <= 262144) ||
        word >= capacity || window / 2 > capacity - word || limit < 2 || !csrPolls ||
        commands > (std::numeric_limits<std::uint32_t>::max)() / 9 / exchanges)
        return refused(Code::InvalidRequest);
    for (unsigned i = 0; i < End; ++i)
        if ((i != High || window == 8) && !allowed(p,i,window)) return refused(Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(Code::NotReady);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(EepromRead));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup();
    result_ = {};
    result_.wordAddress = word;
    result_.windowBytes = static_cast<std::uint8_t>(window);
    result_.generation = owner_.last_.generation;
    bytes_ = {};
    step_ = Link;
    limit_ = limit;
    csrPolls_ = csrPolls;
    outcome_ = Code::Success;
    return check();
}

void Controller::EepromRead::observe(std::uint32_t value) noexcept {
    auto& r = result_;
    auto& d = r.detail;
    auto& code = d.code;
    switch (field(step_)) {
    case E::DlStatus:
        r.dlStatus = static_cast<std::uint16_t>(value);
        if (value == 0xFFFF) code = Code::FloatingBus;
        // A load can hold DL bit 0 low. Preserve both words before refusing.
        break;
    case E::EepromConfiguration:
        r.configuration = static_cast<std::uint8_t>(value);
        if (value != 1) code = Code::ConfigurationMismatch;
        break;
    case E::EepromPdiAccess:
        r.access = static_cast<std::uint8_t>(value);
        if (step_ == Free) {
            if (value) code = Code::Busy;
        } else if (step_ == Released) {
            if (value) code = Code::CleanupError;
            else d.open.eepromClaimUnresolved = false;
        } else if (value != 1) code = Code::Invalidated;
        break;
    case E::EepromAddress:
        if (value != r.wordAddress) code = Code::Invalidated;
        break;
    case E::EepromControlStatus: {
        r.lastStatus = static_cast<std::uint16_t>(value);
        if (step_ == Initial) r.initialStatus = r.lastStatus;
        if (step_ == Poll) ++r.polls;
        const unsigned expected = (owner_.board_.addressBytes == 2 ? 128u : 0u) |
                                  (r.windowBytes == 8 ? 64u : 0u);
        if (value == 0xFFFF) code = Code::FloatingBus;
        else if (!(*r.dlStatus & 1)) code = Code::NotReady;
        else if ((value & 0x18E0) != expected) code = Code::ConfigurationMismatch;
        else if (value & 0x8700) {
            if (step_ != Poll) code = Code::Busy;
            else if ((value & 0xE700) != 0x8100) code = Code::Invalidated;
            else {
                r.sawReadBusy = true;
                code = r.polls == limit_ ? Code::NotReady : Code::Pending;
            }
        } else {
            // An ignored command can return idle and stale DATA. Require
            // positive evidence of READ before accepting a clean completion.
            d.open.eepromCommandOutstanding = false;
            if ((value & 0x6000) || (step_ == Poll && !r.sawReadBusy)) {
                if (step_ == Initial) code = Code::NotReady;
                else {
                    outcome_ = Code::NotReady;
                    step_ = ReleaseClaim;
                    code = Code::Pending;
                }
            }
        }
        break;
    }
    case E::EepromData:
        for (unsigned i = 0; i < 4; ++i)
            bytes_[(step_ == Low ? 0u : 4u) + i] = static_cast<std::uint8_t>(value >> (8*i));
        break;
    default: break;
    }
}

EepromReadResult Controller::EepromRead::check() noexcept {
    if (running_) return refused(Code::Busy);
    if (!session_) return refused(Code::InvalidRequest);
    running_ = true;
    auto& r = result_;
    auto& d = r.detail;
    const auto& p = owner_.profile_;
    const auto info = detail::fieldRule(p.device, p.pdi, field(step_), 0).field;
    r.address = static_cast<std::uint16_t>(info.address + (step_ == High ? 4u : 0u));
    detail::CoreRequest request{r.address, info.widthBytes == 8 ? 4u : info.widthBytes};
    CoreEffect* write = nullptr;
    switch (step_) {
    case Claim: request.data = 1; write = &r.claim; break;
    case SetAddress: request.data = r.wordAddress; write = &r.addressWrite; break;
    case Read: request.data = 0x0100; write = &r.command; break;
    case Release: request.data = 0; write = &r.release; break;
    default: break;
    }

    // The loop counts Poll once before we reach it. Through the first
    // poll, reserve a second status read for idle after witnessing busy.
    unsigned reads = step_ <= Poll && !r.sawReadBusy ? 1u : 0u, writes = 0;
    for (unsigned i = step_ + 1; i < End; ++i) {
        if (i == High && r.windowBytes == 4) continue;
        if (effect(i) == Write::Unavailable) ++reads;
        else ++writes;
    }
    const auto reply = session_->advanceGroup(request, csrPolls_, reads, writes, r.lastCommand);
    const auto prior = d.open;
    d = reply.detail;
    d.operation = Operation::EepromRead;
    d.open.eepromClaimUnresolved = prior.eepromClaimUnresolved;
    d.open.eepromCommandOutstanding = prior.eepromCommandOutstanding;
    r.lastCommand = reply.lastCommand;
    if (write) {
        if (d.phase == OperationPhase::CsrLaunch && d.attempt.deviceEffectPossible) {
            *write = CoreEffect::Possible;
            if (step_ == Claim) d.open.eepromClaimUnresolved = true;
            if (step_ == Read) d.open.eepromCommandOutstanding = true;
        }
        if (d.code == Code::Success) *write = CoreEffect::Completed;
    }
    if (reply.value) observe(*reply.value);
    if (d.code == Code::Success) {
        ++step_;
        if (step_ == High && r.windowBytes == 4) ++step_;
        d.code = step_ == End ? outcome_ : Code::Pending;
        if (d.code == Code::Success) r.data = bytes_;
    }
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return r;
}

} // namespace lan925x
