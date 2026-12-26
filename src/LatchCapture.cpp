#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using E = EscRegister;
using Owner = detail::FieldOwner;
using Mode = LatchMode;

// DS00001909A pp. 282,287-290 / DS00003421B pp. 353,358-361 /
// DS00003422B pp. 375,380-383. The low byte freezes bits 63:8.
struct Field {
    E reg;
    unsigned index;
    unsigned offset{};
};

struct Plan {
    unsigned count;
    bool write;
    Field fields[6];
};

Plan plan(Op op, LatchChannel channel, std::optional<LatchEdge> edge) noexcept {
    const unsigned i = channel == LatchChannel::Latch1;
    const auto time = edge == LatchEdge::Falling ? E::DcLatchFallingTime : E::DcLatchRisingTime;
    const bool write = op == Op::LatchConfigure;
    return {write ? 3u : edge ? 6u : 4u, write,
            {{E::SyncLatchConfiguration,0}, {E::DcCyclicControl,0}, {E::DcLatchControl,i},
             {E::DcLatchStatus,i}, {time,i}, {time,i,4}}};
}

bool allowed(const SpiProfile& p, Field f, bool write) noexcept {
    const auto rule = detail::fieldRule(p.device, p.pdi, f.reg, f.index);
    const auto& info = rule.field;
    const bool time = f.reg == E::DcLatchRisingTime || f.reg == E::DcLatchFallingTime;
    const auto width = time ? 8u : 1u;
    if (info.path != RegisterPath::EscCsr || info.widthBytes != width ||
        info.address % width || info.address > 0x1000u - width) return false;
    if (write)
        return f.reg == E::DcLatchControl && rule.writer == Owner::Latch &&
               info.writeEffect == WriteEffect::Fields;
    const auto owner = f.reg == E::SyncLatchConfiguration ? Owner::Configuration :
                       f.reg == E::DcCyclicControl ? Owner::Sync : Owner::Latch;
    return rule.reader == owner && info.readEffect ==
           (time ? ReadEffect::SnapshotAndAcknowledge : ReadEffect::Observe);
}

LatchResult refused(Op op, Code code) noexcept {
    LatchResult r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}

bool valid(Mode mode) noexcept { return mode == Mode::Continuous || mode == Mode::SingleEvent; }
} // namespace

Controller::LatchCapture::~LatchCapture() {
    if (session_) session_->~Session();
}

LatchResult Controller::LatchCapture::startConfigure(LatchInput input, LatchModes modes,
                                                      std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(Op::LatchConfigure, input, modes, {}, deadlineUs, polls);
}

LatchResult Controller::LatchCapture::startStatus(LatchInput input, std::int64_t deadlineUs,
                                                   std::uint16_t polls) noexcept {
    return start(Op::LatchStatusRead, input, {}, {}, deadlineUs, polls);
}

LatchResult Controller::LatchCapture::startConsume(LatchInput input, LatchEdge edge,
                                                    std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(Op::LatchConsume, input, {}, edge, deadlineUs, polls);
}

LatchResult Controller::LatchCapture::start(Op op, LatchInput input, LatchModes modes,
                                             std::optional<LatchEdge> edge, std::int64_t deadlineUs,
                                             std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return refused(op, Code::Busy);
    const auto& p = owner_.profile_;
    if (!polls || p.pdi != SpiPdi::Compatibility || !valid(modes.rising) || !valid(modes.falling) ||
        (input.channel != LatchChannel::Latch0 && input.channel != LatchChannel::Latch1) ||
        (edge && *edge != LatchEdge::Rising && *edge != LatchEdge::Falling) ||
        !input.pdiOwned || (input.route != LatchRoute::SharedPad &&
                           !(input.route == LatchRoute::AlternatePad && p.device == Device::Lan9254)))
        return refused(op, Code::InvalidRequest);
    const auto seq = plan(op, input.channel, edge);
    for (unsigned i = 0; i < seq.count; ++i)
        if (!allowed(p, seq.fields[i], seq.write && i+1 == seq.count))
            return refused(op, Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(op, Code::NotReady);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(LatchCapture));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup();
    result_ = {};
    result_.detail.operation = op;
    result_.generation = owner_.last_.generation;
    result_.input = input;
    result_.edge = edge;
    status_ = {modes};
    step_ = pme_ = 0;
    polls_ = polls;
    readPower_ = p.device != Device::Lan9252;
    return check();
}

void Controller::LatchCapture::observe(E reg, std::uint32_t word) noexcept {
    const unsigned i = result_.input.channel == LatchChannel::Latch1;
    auto& code = result_.detail.code;
    switch (reg) {
    case E::SyncLatchConfiguration:
        if (detail::syncRoute(owner_.profile_.device, i, word, pme_).latch != result_.input.route)
            code = Code::ConfigurationMismatch;
        break;
    case E::DcCyclicControl:
        if (word == 255) code = Code::FloatingBus;
        else if (!(word & (16u << i))) code = Code::ConfigurationMismatch;
        break;
    case E::DcLatchControl:
        if (word == 255) code = Code::FloatingBus;
        status_.modes = {word & 1 ? Mode::SingleEvent : Mode::Continuous,
                         word & 2 ? Mode::SingleEvent : Mode::Continuous};
        break;
    case E::DcLatchStatus:
        if (word == 255) code = Code::FloatingBus;
        status_.pinHigh = (word & 4) != 0;
        status_.risingPending = (word & 1) != 0;
        status_.fallingPending = (word & 2) != 0;
        break;
    case E::DcLatchRisingTime:
    case E::DcLatchFallingTime:
        if (step_ == 4) low_ = word;
        else result_.time = SystemTime<std::uint64_t>{(std::uint64_t{word} << 32) | low_};
        break;
    default: break;
    }
}

LatchResult Controller::LatchCapture::check() noexcept {
    auto& d = result_.detail;
    const auto op = d.operation;
    if (running_) return refused(op, Code::Busy);
    if (!session_) return refused(op, Code::InvalidRequest);
    running_ = true;
    const auto seq = plan(op, result_.input.channel, result_.edge);
    if (readPower_) {
        readPower_ = false;
        d = session_->readPadPower(op, seq.count - seq.write, seq.write, pme_);
    } else {
        const auto f = seq.fields[step_];
        const auto& p = owner_.profile_;
        const auto info = detail::fieldRule(p.device, p.pdi, f.reg, f.index).field;
        result_.address = static_cast<std::uint16_t>(info.address + f.offset);
        const auto later = seq.count - step_ - 1;
        const bool write = seq.write && !later;
        const unsigned laterWrites = seq.write && !write;
        detail::CoreRequest request{result_.address, info.widthBytes == 8 ? 4u : 1u};
        if (write)
            request.data = (status_.modes.rising == Mode::SingleEvent ? 1u : 0u) |
                           (status_.modes.falling == Mode::SingleEvent ? 2u : 0u);
        const auto reply = session_->advanceGroup(request, polls_, later - laterWrites, laterWrites,
                                                   result_.lastCommand);
        d = reply.detail;
        d.operation = op;
        result_.lastCommand = reply.lastCommand;
        if (write || (info.widthBytes == 8 && !f.offset)) {
            auto& effect = write ? result_.controlWrite : result_.timeRead;
            if (d.phase == OperationPhase::CsrLaunch && d.attempt.deviceEffectPossible)
                effect = CoreEffect::Possible;
            if (d.phase == OperationPhase::CsrData || d.code == Code::Success)
                effect = CoreEffect::Completed;
            // A new single event may arrive after the status check.
            if (!write && effect != CoreEffect::None) {
                const bool rising = f.reg == E::DcLatchRisingTime;
                if ((rising ? status_.modes.rising : status_.modes.falling) == Mode::SingleEvent)
                    result_.possibleEventMask = rising ? 1 : 2;
            }
        }
        if (reply.value) observe(f.reg, *reply.value);
        if (d.code == Code::Success) {
            if (++step_ < seq.count) d.code = Code::Pending;
            else if (!write) result_.status = status_;
        }
    }
    if (d.code != Code::Pending) {
        session_->releasePad(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

} // namespace lan925x
