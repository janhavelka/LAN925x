#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using E = EscRegister;
using Owner = detail::FieldOwner;
using Phase = OperationPhase;

struct Field {
    E reg;
    std::uint8_t width;
    Owner owner = Owner::Passive;
    bool write() const noexcept { return owner == Owner::Link || owner == Owner::AlStatus; }
};

constexpr Field linkFields[]{{E::PortDescriptor, 1}, {E::StationAddress, 2},
                             {E::StationAlias, 2}, {E::DlControl, 4}, {E::DlStatus, 2}};
constexpr Field consume[]{{E::AlControl, 2, Owner::AlControl}};
constexpr Field aliasField[]{{E::StationAlias, 2, Owner::Link}};
// Notes 8 and 9 on pp. 239-240, 308-309 and 329-330. Code first is
// a stack convention. The two words have no hardware commit boundary.
constexpr Field statusFields[]{{E::EscConfiguration, 1}, {E::AlStatusCode, 2, Owner::AlStatus},
                               {E::AlStatus, 2, Owner::AlStatus}};

struct Plan {
    const Field* fields;
    unsigned count;
    template<unsigned N>
    constexpr Plan(const Field (&list)[N]) noexcept : fields(list), count(N) {}
};

Plan plan(Op op) noexcept {
    switch (op) {
    case Op::LinkRead: return linkFields;
    case Op::StationAliasWrite: return aliasField;
    case Op::AlStatusWrite: return statusFields;
    default: return consume;
    }
}

bool allowed(Field f, const detail::FieldRule& rule) noexcept {
    const auto& info = rule.field;
    if (info.path != RegisterPath::EscCsr || info.widthBytes != f.width ||
        info.address % f.width || info.address > 0x1000u - f.width) return false;
    if (f.write()) return rule.writer == f.owner && info.writeEffect == WriteEffect::Fields;
    if (f.owner == Owner::AlControl)
        return rule.reader == f.owner && info.readEffect == ReadEffect::Acknowledge;
    return rule.permits(Owner::Passive, detail::Direction::Read, info.path, f.width, rule.passiveMask);
}

bool validStatus(std::uint32_t value) noexcept {
    switch (value & ~std::uint32_t{0x10}) {
    case 1: case 2: case 3: case 4: case 8: return true;
    default: return false;
    }
}

AlDlResult refused(Op op, Code code) noexcept {
    AlDlResult result{};
    result.detail.operation = op;
    result.detail.code = code;
    return result;
}

AlDlResult finish(Controller::AlDl& work, AlDlResult result) noexcept {
    while (result.detail.code == Code::Pending) result = work.check();
    return result;
}
} // namespace

Controller::AlDl::~AlDl() {
    if (session_) session_->~Session();
}

AlDlResult Controller::AlDl::startLink(std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(Op::LinkRead, deadlineUs, polls);
}

AlDlResult Controller::AlDl::startConsume(std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(Op::AlControlConsume, deadlineUs, polls);
}

AlDlResult Controller::AlDl::startAlias(std::uint32_t alias, std::int64_t deadlineUs,
                                       std::uint16_t polls) noexcept {
    return start(Op::StationAliasWrite, deadlineUs, polls, alias);
}

AlDlResult Controller::AlDl::startStatus(std::uint32_t status, std::uint32_t code,
                                        std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(Op::AlStatusWrite, deadlineUs, polls, status, code);
}

AlDlResult Controller::AlDl::start(Op op, std::int64_t deadlineUs, std::uint16_t polls,
                                  std::uint32_t value, std::uint32_t code) noexcept {
    if (session_ || owner_.busy_) return refused(op, Code::Busy);
    if (!polls || value > 0xFFFF || code > 0xFFFF ||
        (op == Op::AlStatusWrite && !validStatus(value))) return refused(op, Code::InvalidRequest);
    const auto& p = owner_.profile_;
    const auto sequence = plan(op);
    for (unsigned i = 0; i < sequence.count; ++i) {
        const auto f = sequence.fields[i];
        if (!allowed(f, detail::fieldRule(p.device, p.pdi, f.reg, 0)))
            return refused(op, Code::InvalidRequest);
    }
    if (owner_.state_ != AccessState::Ready) return refused(op, Code::NotReady);
    if (op == Op::AlStatusWrite && owner_.deviceEmulation_)
        return refused(op, Code::ConfigurationMismatch);

    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(AlDl));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->system_.resume(owner_.last_);
    owner_.busy_ = session_->active_ = session_->grouped_ = true;
    result_ = {};
    result_.detail.operation = op;
    link_ = {};
    index_ = 0;
    polls_ = polls;
    value_ = static_cast<std::uint16_t>(value);
    code_ = static_cast<std::uint16_t>(code);
    return check();
}

void Controller::AlDl::observe(std::uint32_t value) noexcept {
    const auto word = static_cast<std::uint16_t>(value);
    switch (result_.target) {
    case E::EscConfiguration:
        // Startup can sample this byte before the EEPROM finishes loading.
        // Confirm live ownership before either write, even on a ready binding.
        if (value & 1) result_.detail.code = Code::ConfigurationMismatch;
        break;
    case E::AlControl: result_.control = word; break;
    case E::PortDescriptor:
        link_.descriptor = static_cast<std::uint8_t>(value);
        if (detail::contradictsStartup(owner_.profile_.device, owner_.board_, result_.target, value))
            result_.detail.code = Code::ConfigurationMismatch;
        else
            link_.portCount = (value & 0x20) ? 3 : 2;
        break;
    case E::StationAddress: link_.stationAddress = word; break;
    case E::StationAlias: link_.stationAlias = word; break;
    case E::DlControl:
        link_.dlControl = value;
        link_.aliasEnabled = (value & 0x01000000u) != 0;
        break;
    case E::DlStatus:
        if (!(value & 1)) {
            result_.detail.code = Code::NotReady;
            break;
        }
        link_.dlStatus = word;
        for (unsigned n = 0; n < link_.portCount; ++n) {
            const auto bit = static_cast<std::uint8_t>(1u << n);
            if (value & (1u << (4 + n))) link_.physicalLink |= bit;
            if (value & (1u << (8 + 2 * n))) link_.loopClosed |= bit;
            if (value & (1u << (9 + 2 * n))) link_.communication |= bit;
        }
        result_.link = link_;
        break;
    default: break;
    }
}

AlDlResult Controller::AlDl::check() noexcept {
    auto& d = result_.detail;
    const auto op = d.operation;
    if (running_) return refused(op, Code::Busy);
    if (!session_) return refused(op, Code::InvalidRequest);
    running_ = true;
    auto& s = *session_;
    const auto sequence = plan(op);
    const auto f = sequence.fields[index_];
    const auto& p = owner_.profile_;
    const auto rule = detail::fieldRule(p.device, p.pdi, f.reg, 0);
    detail::CoreReply reply{};
    if (s.step_ == Session::Step::Pending) {
        reply = s.checkCore();
    } else {
        // Later snapshot fields are reads. Later status fields are writes.
        const auto later = sequence.count - index_ - 1;
        const bool pair = op == Op::AlStatusWrite;
        s.system_.reserve(static_cast<std::uint16_t>(later * (pair ? 2u : 3u)),
                          static_cast<std::uint16_t>(later * (pair ? 2u : 1u)));
        result_.target = f.reg;
        s.field_ = {rule.field.address, f.width};
        if (f.write()) s.field_.data = f.reg == E::AlStatusCode ? code_ : value_;
        s.left_ = polls_;
        s.command_.reset();
        reply = s.launchCore();
    }
    d = reply.detail;
    d.operation = op;
    result_.lastCommand = reply.lastCommand;
    // Refused CMD and failed staging cannot affect the target. An accepted
    // read may release the mailbox before the host retrieves DATA.
    if (f.owner != Owner::Passive) {
        auto& effect = f.reg == E::AlControl ? result_.controlRead :
                       f.reg == E::StationAlias ? result_.aliasWrite :
                       f.reg == E::AlStatusCode ? result_.codeWrite : result_.statusWrite;
        if (d.phase == Phase::CsrLaunch && d.attempt.deviceEffectPossible)
            effect = CoreEffect::Possible;
        if (d.code == Code::Success || d.phase == Phase::CsrData)
            effect = CoreEffect::Completed;
    }
    if (d.code == Code::Success && reply.value)
        observe(*reply.value & (f.owner == Owner::Passive ? rule.passiveMask : 0xFFFFu));
    if (d.code == Code::Success && ++index_ < sequence.count) d.code = Code::Pending;
    // A caller can abandon Pending between the two writes. Retain the
    // incomplete pair until a matching status completion resolves it.
    if (result_.codeWrite == CoreEffect::Completed && result_.statusWrite != CoreEffect::Completed)
        d.open.writePossiblyCommitted = true;
    if (d.code != Code::Pending) {
        s.releaseField(d);
        s.~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

AlDlResult Controller::readLink(std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    AlDl work(*this);
    return finish(work, work.startLink(deadlineUs, polls));
}

AlDlResult Controller::consumeAlControl(std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    AlDl work(*this);
    return finish(work, work.startConsume(deadlineUs, polls));
}

AlDlResult Controller::writeStationAlias(std::uint32_t alias, std::int64_t deadlineUs,
                                        std::uint16_t polls) noexcept {
    AlDl work(*this);
    return finish(work, work.startAlias(alias, deadlineUs, polls));
}

AlDlResult Controller::writeAlStatus(std::uint32_t status, std::uint32_t code,
                                    std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    AlDl work(*this);
    return finish(work, work.startStatus(status, code, deadlineUs, polls));
}

} // namespace lan925x
