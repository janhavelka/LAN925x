#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using E = EscRegister;
using Owner = detail::FieldOwner;
using Channel = SyncChannel;

// DS00001909A pp. 247,282-286 / DS00003421B pp. 317,353-357 /
// DS00003422B pp. 338,375-379. No documented latch at 0990 or 0998.
struct Field {
    E reg;
    unsigned width;
    unsigned index{};
    bool write{};
};
struct Plan {
    unsigned count;
    Field fields[7];
};

Plan plan(Op op, unsigned channel, bool split) noexcept {
    switch (op) {
    case Op::SyncRead:
        return {7, {{E::SyncLatchConfiguration,1}, {E::DcCyclicControl,1}, {E::DcActivation,1},
                    {E::DcPulseLength,2}, {E::DcActivationStatus,1}, {E::DcCycleTime,4},
                    {E::DcCycleTime,4,1}}};
    case Op::SyncNext: {
        const Field time{channel ? E::DcNextSync1 : E::DcStartTime,8};
        return {split ? 4u : 3u, {time,time,time,time}};
    }
    case Op::SyncAcknowledge:
        return {3, {{E::SyncLatchConfiguration,1}, {E::DcPulseLength,2}, {E::DcSyncStatus,1,channel}}};
    case Op::SyncCycleWrite:
        return {2, {{E::DcCyclicControl,1}, {E::DcCycleTime,4,channel,true}}};
    case Op::SyncActivationWrite:
        return {2, {{E::DcCyclicControl,1}, {E::DcActivation,1,0,true}}};
    default: return {};
    }
}

bool allowed(const SpiProfile& p, Field f) noexcept {
    const auto rule = detail::fieldRule(p.device, p.pdi, f.reg, f.index);
    const auto& info = rule.field;
    if (!detail::corePath(info.path) || info.widthBytes != f.width ||
        info.address % f.width || info.address > 0x1000u - f.width) return false;
    if (f.write)
        return (f.reg == E::DcActivation || f.reg == E::DcCycleTime) &&
               rule.writer == Owner::Sync && info.writeEffect == WriteEffect::ClockControl;
    const auto owner = f.reg == E::SyncLatchConfiguration ? Owner::Configuration : Owner::Sync;
    const auto effect = f.reg == E::DcSyncStatus ? ReadEffect::Acknowledge : ReadEffect::Observe;
    return rule.reader == owner && info.readEffect == effect;
}

SyncResult refused(Op op, Code code) noexcept {
    SyncResult r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}
} // namespace

// Package table 3-1, SPI column. 53/54 table 11-1 and PME_PIN_SEL p. 58.
// PME can occupy the pad even when its own output is disabled.
SyncRoute detail::syncRoute(Device device, unsigned channel, std::uint32_t config, unsigned pme) noexcept {
    const auto bits = config >> (4 * channel);
    const bool output = (bits & 4) != 0;
    const bool taken = pme == 3 + channel;
    const auto pin = device == Device::Lan9254 ? (channel ? 22 : 43) : (channel ? 18 : 34);
    auto latch = taken ? LatchRoute::Unavailable : LatchRoute::SharedPad;
    if (output)
        latch = device == Device::Lan9254 ? LatchRoute::AlternatePad :
                device == Device::Lan9253 ? LatchRoute::HeldLow : LatchRoute::Unavailable;
    return {static_cast<std::uint8_t>(pin), static_cast<SyncDrive>(bits & 3),
            output, (bits & 8) != 0, taken, latch};
}

OperationResult Controller::Session::readPadPower(Op op, unsigned reads, unsigned writes,
                                                  unsigned& pme) noexcept {
    reserveGroup(reads, writes);
    const auto pm = readCheckedWord(SystemRegister::PmtCtrl);
    auto d = pm.detail;
    d.operation = op;
    d.phase = OperationPhase::SystemRead;
    if (d.space == RegisterPath::System) system_.publish(d);
    if (d.code == Code::Success) {
        pme = (*pm.value >> 7) & 7;
        // 53/54 pp. 53, 57, 59. READY alone does not establish core clocks.
        constexpr std::uint32_t ecatDisabled = 0x00200000u;
        if (!(*pm.value & 1) || (*pm.value & ecatDisabled)) d.code = Code::NotReady;
        else if (pme > 4) d.code = Code::ConfigurationMismatch;
        else d.code = Code::Pending;
    }
    return d;
}

void Controller::Session::releasePad(const OperationResult& d) noexcept {
    // A clean guard refusal needs no transport recovery.
    auto release = d;
    if (release.code == Code::ConfigurationMismatch) release.code = Code::Success;
    releaseField(release);
    if (d.code == Code::NotReady && d.phase == OperationPhase::SystemRead)
        owner_.state_ = AccessState::Closed;
}

Controller::SyncPulses::~SyncPulses() {
    if (session_) session_->~Session();
}

SyncResult Controller::SyncPulses::startSnapshot(std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(Op::SyncRead, {}, 0, deadlineUs, polls);
}

SyncResult Controller::SyncPulses::startNext(Channel channel, std::int64_t deadlineUs,
                                              std::uint16_t polls) noexcept {
    return start(Op::SyncNext, channel, 0, deadlineUs, polls);
}

SyncResult Controller::SyncPulses::startAcknowledge(Channel channel, std::int64_t deadlineUs,
                                                     std::uint16_t polls) noexcept {
    return start(Op::SyncAcknowledge, channel, 0, deadlineUs, polls);
}

SyncResult Controller::SyncPulses::startCycle(Channel channel, std::uint32_t ns,
                                               std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    return start(Op::SyncCycleWrite, channel, ns, deadlineUs, polls);
}

SyncResult Controller::SyncPulses::startActivation(std::uint32_t bits, std::int64_t deadlineUs,
                                                    std::uint16_t polls) noexcept {
    return start(Op::SyncActivationWrite, {}, bits, deadlineUs, polls);
}

SyncResult Controller::SyncPulses::start(Op op, std::optional<Channel> channel, std::uint32_t value,
                                         std::int64_t deadlineUs, std::uint16_t polls) noexcept {
    if (session_ || owner_.busy_) return refused(op, Code::Busy);
    const auto& p = owner_.profile_;
    if (!polls || (op == Op::SyncActivationWrite && value > 255) ||
        (channel && *channel != Channel::Sync0 && *channel != Channel::Sync1))
        return refused(op, Code::InvalidRequest);
    split_ = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (const auto* bus = owner_.parallelBinding()) split_ = bus->direct();
#endif
    const auto seq = plan(op, channel == Channel::Sync1, split_);
    for (unsigned i = 0; i < seq.count; ++i)
        if (!allowed(p, seq.fields[i]) || (seq.fields[i].width == 1 && !owner_.supportsCoreBytes()))
            return refused(op, Code::InvalidRequest);
    if (owner_.state_ != AccessState::Ready) return refused(op, Code::NotReady);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(SyncPulses));
    session_ = ::new (storage_) Session(owner_, deadlineUs);
    session_->beginGroup();
    result_ = {};
    result_.detail.operation = op;
    result_.generation = owner_.last_.generation;
    result_.channel = channel;
    sample_ = {};
    step_ = pme_ = 0;
    polls_ = polls;
    value_ = value;
    readPower_ = p.device != Device::Lan9252 && (op == Op::SyncRead || op == Op::SyncAcknowledge);
    return check();
}

void Controller::SyncPulses::observe(E reg, unsigned index, std::uint32_t word) noexcept {
    const auto byte = static_cast<std::uint8_t>(word);
    auto& d = result_.detail;
    switch (reg) {
    case E::SyncLatchConfiguration: {
        sample_.sync0 = detail::syncRoute(owner_.profile_.device, 0, word, pme_);
        sample_.sync1 = detail::syncRoute(owner_.profile_.device, 1, word, pme_);
        const auto& selected = result_.channel == Channel::Sync1 ? sample_.sync1 : sample_.sync0;
        if (d.operation == Op::SyncAcknowledge && !selected.outputRouted() && !selected.mappedToAl)
            d.code = Code::ConfigurationMismatch;
        break;
    }
    case E::DcCyclicControl:
        sample_.control = byte;
        if (d.operation != Op::SyncRead) {
            if (byte == 0xFF) d.code = Code::FloatingBus;
            else if (!sample_.pdiOwned()) d.code = Code::ConfigurationMismatch;
        }
        break;
    case E::DcActivation: sample_.activation = byte; break;
    case E::DcPulseLength:
        sample_.pulseLength10Ns = static_cast<std::uint16_t>(word);
        if (d.operation == Op::SyncAcknowledge && !sample_.acknowledgeMode())
            d.code = Code::ConfigurationMismatch;
        break;
    case E::DcActivationStatus: sample_.activationStatus = byte; break;
    case E::DcCycleTime:
        if (index == 0) sample_.interval0Ns = word;
        else sample_.offset1Ns = word;
        break;
    case E::DcSyncStatus: result_.wasAsserted = (word & 1) != 0; break;
    case E::DcStartTime:
    case E::DcNextSync1:
        // A direct host bus splits each DWORD into native cycles. Take the
        // lower one twice there, since a pulse can advance between them.
        if (!step_) high_ = word;
        else if (step_ == 1) value_ = word;
        else if (split_ && step_ == 2) {
            if (word != value_) d.code = Code::Invalidated;
        } else if (word != high_) d.code = Code::Invalidated;
        else result_.next = SystemTime<std::uint64_t>{(std::uint64_t{word} << 32) | value_};
        break;
    default: break;
    }
}

SyncResult Controller::SyncPulses::check() noexcept {
    auto& d = result_.detail;
    const auto op = d.operation;
    if (running_) return refused(op, Code::Busy);
    if (!session_) return refused(op, Code::InvalidRequest);
    running_ = true;
    const auto seq = plan(op, result_.channel == Channel::Sync1, split_);
    if (readPower_) {
        readPower_ = false;
        d = session_->readPadPower(op, seq.count, 0, pme_);
    } else {
        const auto f = seq.fields[step_];
        const auto& p = owner_.profile_;
        const auto info = detail::fieldRule(p.device, p.pdi, f.reg, f.index).field;
        const auto offset = f.width == 8 && (!step_ || step_ + 1 == seq.count) ? 4u : 0u;
        result_.address = static_cast<std::uint16_t>(info.address + offset);
        detail::CoreRequest request{result_.address, f.width == 8 ? 4u : f.width};
        if (f.write) request.data = value_;
        const auto later = seq.count - step_ - 1;
        const bool writes = seq.fields[seq.count-1].write;
        const auto reply = session_->advanceGroup(request, polls_, writes ? 0 : later,
                                                   writes ? later : 0, result_.lastCommand);
        d = reply.detail;
        d.operation = op;
        result_.lastCommand = reply.lastCommand;
        if (f.write || f.reg == E::DcSyncStatus) {
            auto& effect = f.write ? result_.controlWrite : result_.statusRead;
            if (detail::coreIssued(d))
                effect = CoreEffect::Possible;
            if (detail::coreCompleted(d))
                effect = CoreEffect::Completed;
        }
        if (reply.value) observe(f.reg, f.index, *reply.value);
        if (d.code == Code::Success) {
            if (++step_ < seq.count) d.code = Code::Pending;
            else if (op == Op::SyncRead) result_.snapshot = sample_;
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
