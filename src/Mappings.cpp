#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using E = EscRegister;
using Owner = detail::FieldOwner;

struct Field {
    E reg;
    std::uint8_t width;
    bool write{};
};

constexpr Field managerFields[]{{E::SmPhysicalStart, 2}, {E::SmLength, 2},
                                {E::SmControl, 1}, {E::SmStatus, 1}};
constexpr Field activation[]{{E::SmActivate, 1}};
constexpr Field control[]{{E::SmPdiControl, 1}, {E::SmPdiControl, 1, true}};
constexpr Field fmmuFields[]{{E::FmmuLogicalStart, 4}, {E::FmmuLength, 2},
                             {E::FmmuLogicalStartBit, 1}, {E::FmmuLogicalStopBit, 1},
                             {E::FmmuPhysicalStart, 2}, {E::FmmuPhysicalStartBit, 1},
                             {E::FmmuType, 1}, {E::FmmuActivate, 1}};

struct Plan {
    const Field* fields;
    unsigned count;
    template<unsigned N>
    constexpr Plan(const Field (&list)[N]) noexcept : fields(list), count(N) {
        static_assert(N <= 8);
    }
};

Plan plan(Op op) noexcept {
    switch (op) {
    case Op::ManagerRead: return managerFields;
    case Op::ActivationConsume: return activation;
    case Op::ManagerControl: return control;
    default: return fmmuFields;
    }
}

bool allowed(Field f, const detail::FieldRule& rule) noexcept {
    const auto& info = rule.field;
    if (!detail::corePath(info.path) || info.widthBytes != f.width ||
        info.address % f.width || info.address > 0x1000u - f.width) return false;
    if (f.write)
        return f.reg == E::SmPdiControl && rule.writer == Owner::SmControl &&
               info.writeEffect == WriteEffect::Fields;
    if (f.reg == E::SmActivate)
        return rule.reader == Owner::SmActivation && info.readEffect == ReadEffect::Acknowledge;
    return rule.permits(Owner::Passive, detail::Direction::Read, info.path, f.width, rule.passiveMask);
}

// The network owns +6. Never sample it to choose the level to acknowledge.
std::uint32_t update(std::uint32_t old, SmAction action) noexcept {
    switch (action) {
    case SmAction::Deactivate: return (old & 2) | 1;
    case SmAction::Reactivate: return old & 2;
    case SmAction::AcknowledgeLow: return old & 1;
    case SmAction::AcknowledgeHigh: return (old & 1) | 2;
    }
    return 0;
}

ManagerSnapshot manager(std::size_t index, const std::uint32_t* v) noexcept {
    ManagerSnapshot m{};
    m.control = static_cast<std::uint8_t>(v[2]);
    m.status = static_cast<std::uint8_t>(v[3]);
    const auto dir = (m.control >> 2) & 3;
    const auto mode = m.control & 3;
    m.span = {index, dir == 0 ? SmDirection::PdiWrite : dir == 1 ? SmDirection::PdiRead :
                     SmDirection::Reserved,
              mode == 0 ? SmMode::Buffered : mode == 2 ? SmMode::Mailbox : SmMode::Reserved,
              v[0], v[1]};
    m.watchdog = (m.control & 64) != 0;
    m.pdiInterrupt = (m.control & 32) != 0;
    m.ecatInterrupt = (m.control & 16) != 0;
    m.writeOpen = (m.status & 128) != 0;
    m.readOpen = (m.status & 64) != 0;
    m.interruptRead = (m.status & 2) != 0;
    m.interruptWrite = (m.status & 1) != 0;
    if (m.span.mode == SmMode::Mailbox) m.mailboxFull = (m.status & 8) != 0;
    const auto buffer = static_cast<std::uint8_t>((m.status >> 4) & 3);
    if (m.span.mode == SmMode::Buffered && buffer != 3) m.lastBuffer = buffer;
    return m;
}

std::uint32_t physicalLimit(Device device) noexcept {
    const auto* part = capabilities(device);
    return part ? 0x1000u + part->processRamBytes : 0;
}

// DS00001909A pp. 268-271, DS00003421B pp. 339-342, DS00003422B pp. 361-364.
// Length counts logical bytes. Start and stop refer to different bytes
// unless length is one. Physical mapping starts at its own bit offset.
FmmuSnapshot fmmu(Device device, const std::uint32_t* v) noexcept {
    FmmuSnapshot f{v[0], static_cast<std::uint16_t>(v[1]), static_cast<std::uint16_t>(v[4]),
                   static_cast<std::uint8_t>(v[2]), static_cast<std::uint8_t>(v[3]),
                   static_cast<std::uint8_t>(v[5]), (v[6] & 1) != 0, (v[6] & 2) != 0, v[7] != 0};
    if (!f.length || (f.length == 1 && f.logicalStopBit < f.logicalStartBit) ||
        f.length - 1u > 0xFFFFFFFFu - f.logicalStart) return f;
    const auto delta = (std::uint32_t{f.length} - 1) * 8 + f.logicalStopBit - f.logicalStartBit;
    const auto first = std::uint32_t{f.physicalStart} * 8 + f.physicalStartBit;
    const auto end = physicalLimit(device) * 8;
    if (first >= end || delta >= end - first) return f;
    const auto logical = std::uint64_t{f.logicalStart} * 8 + f.logicalStartBit;
    f.bits = MappingBits{logical, logical + delta, first, first + delta};
    return f;
}

MappingResult refused(Op op, std::size_t index, Code code) noexcept {
    MappingResult result{};
    result.detail.operation = op;
    result.detail.code = code;
    result.index = index;
    return result;
}

MappingResult finish(Controller::Mappings& work, MappingResult result) noexcept {
    while (result.detail.code == Code::Pending) result = work.check();
    return result;
}
} // namespace

std::optional<MappingToken> Controller::bindMapping(ManagerSpan span) noexcept {
    // The generation observer can also report a remap without a reset.
    const auto epoch = mappingEpoch_;
    const auto* part = capabilities(profile_.device);
    const auto limit = physicalLimit(profile_.device);
    if (!part || span.manager >= part->syncManagers ||
        (span.direction != SmDirection::PdiRead && span.direction != SmDirection::PdiWrite) ||
        (span.mode != SmMode::Mailbox && span.mode != SmMode::Buffered) ||
        span.start < 0x1000 || span.start >= limit || span.length < 2 ||
        span.length > (limit - span.start) / (span.mode == SmMode::Buffered ? 3u : 1u) ||
        state() != AccessState::Ready || epoch != mappingEpoch_) return {};
    MappingToken token{};
    token.owner_ = this;
    token.epoch_ = epoch;
    token.generation_ = last_.generation;
    token.span_ = span;
    return token;
}

bool Controller::mappingValid(const MappingToken& token, ManagerSpan expected) noexcept {
    const auto epoch = mappingEpoch_;
    const auto& span = token.span_;
    return token.owner_ == this && token.epoch_ == epoch &&
           token.generation_ == last_.generation && span.manager == expected.manager &&
           span.direction == expected.direction && span.mode == expected.mode &&
           span.start == expected.start && span.length == expected.length &&
           state() == AccessState::Ready && epoch == mappingEpoch_;
}

Controller::Mappings::~Mappings() {
    if (session_) session_->~Session();
}

MappingResult Controller::Mappings::startManager(std::size_t index, std::int64_t deadlineUs,
                                                 std::uint16_t polls) noexcept {
    return start(Op::ManagerRead, index, deadlineUs, polls);
}

MappingResult Controller::Mappings::startActivation(std::size_t index, std::int64_t deadlineUs,
                                                    std::uint16_t polls) noexcept {
    return start(Op::ActivationConsume, index, deadlineUs, polls);
}

MappingResult Controller::Mappings::startControl(std::size_t index, SmAction action,
                                                 std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(Op::ManagerControl, index, deadlineUs, polls, action);
}

MappingResult Controller::Mappings::startFmmu(std::size_t index, std::int64_t deadlineUs,
                                              std::uint16_t polls) noexcept {
    return start(Op::FmmuRead, index, deadlineUs, polls);
}

MappingResult Controller::Mappings::start(Op op, std::size_t index, std::int64_t deadlineUs,
                                          std::uint16_t polls, SmAction action,
                                          unsigned laterManagers, WireBudget* budget) noexcept {
    if (session_ || owner_.busy_) return refused(op, index, Code::Busy);
    // Every plan includes a byte field, even when it starts with wider fields.
    if (!polls || action > SmAction::AcknowledgeHigh || !owner_.supportsCoreBytes())
        return refused(op, index, Code::InvalidRequest);
    const auto& p = owner_.profile_;
    const auto sequence = plan(op);
    // Only EventPass groups multiple Activate reads. Validate every bank
    // before consuming any byte and keep ownership through the final DATA.
    if (laterManagers && (op != Op::ActivationConsume || index || laterManagers >= 8))
        return refused(op, index, Code::InvalidRequest);
    for (unsigned n = 1; n <= laterManagers; ++n)
        if (!allowed(activation[0], detail::fieldRule(p.device, p.pdi, E::SmActivate, n)))
            return refused(op, index, Code::InvalidRequest);
    for (unsigned i = 0; i < sequence.count; ++i) {
        const auto f = sequence.fields[i];
        if (!allowed(f, detail::fieldRule(p.device, p.pdi, f.reg, index)))
            return refused(op, index, Code::InvalidRequest);
    }
    if (owner_.state_ != AccessState::Ready) return refused(op, index, Code::NotReady);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(Mappings));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup(budget);
    result_ = {};
    result_.index = index;
    result_.detail.operation = op;
    action_ = action;
    laterManagers_ = laterManagers;
    step_ = 0;
    polls_ = polls;
    return check();
}

MappingResult Controller::Mappings::check() noexcept {
    auto& d = result_.detail;
    const auto op = d.operation;
    if (running_) return refused(op, result_.index, Code::Busy);
    if (!session_) return refused(op, result_.index, Code::InvalidRequest);
    running_ = true;
    if (result_.activation) {
        ++result_.index;
        --laterManagers_;
        step_ = 0;
        result_.activation.reset();
        result_.activationRead = CoreEffect::None;
    }
    const auto index = result_.index;
    const auto sequence = plan(op);
    const auto f = sequence.fields[step_];
    const auto& p = owner_.profile_;
    const auto rule = detail::fieldRule(p.device, p.pdi, f.reg, index);
    result_.target = f.reg;
    detail::CoreRequest field{rule.field.address, f.width};
    if (f.write) field.data = update(samples_[0], action_);
    const auto later = sequence.count - step_ - 1 + laterManagers_;
    const bool modifying = op == Op::ManagerControl;
    const auto reply = session_->advanceGroup(field, polls_, modifying ? 0 : later, modifying ? later : 0);
    d = reply.detail;
    d.operation = op;
    result_.lastCommand = reply.lastCommand;
    if (f.write || op == Op::ActivationConsume) {
        auto& effect = f.write ? result_.pdiWrite : result_.activationRead;
        if (detail::coreIssued(d))
            effect = CoreEffect::Possible;
        if (detail::coreCompleted(d))
            effect = CoreEffect::Completed;
    }
    if (d.code == Code::Success) {
        if (reply.value) samples_[step_] = *reply.value & (op == Op::ActivationConsume ?
                                                           0xFFu : rule.passiveMask);
        if (++step_ < sequence.count) d.code = Code::Pending;
        else if (op == Op::ManagerRead) result_.manager = manager(index, samples_);
        else if (op == Op::FmmuRead) result_.fmmu = fmmu(p.device, samples_);
        else if (op == Op::ActivationConsume) {
            const auto raw = static_cast<std::uint8_t>(samples_[0]);
            result_.activation = ManagerActivation{raw, (raw & 1) != 0, (raw & 2) != 0};
            if (laterManagers_) d.code = Code::Pending;
        }
    }
    if (d.code != Code::Pending) {
        session_->releaseField(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

MappingResult Controller::readManager(std::size_t index, std::int64_t deadlineUs,
                                       std::uint16_t polls) noexcept {
    Mappings work(*this);
    return finish(work, work.startManager(index, deadlineUs, polls));
}

MappingResult Controller::consumeActivation(std::size_t index, std::int64_t deadlineUs,
                                            std::uint16_t polls) noexcept {
    Mappings work(*this);
    return finish(work, work.startActivation(index, deadlineUs, polls));
}

MappingResult Controller::controlManager(std::size_t index, SmAction action,
                                         std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    Mappings work(*this);
    return finish(work, work.startControl(index, action, deadlineUs, polls));
}

MappingResult Controller::readFmmu(std::size_t index, std::int64_t deadlineUs,
                                    std::uint16_t polls) noexcept {
    Mappings work(*this);
    return finish(work, work.startFmmu(index, deadlineUs, polls));
}

} // namespace lan925x
