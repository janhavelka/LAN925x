#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>
#include <type_traits>

namespace lan925x {
namespace {
using C = OperationCode;
using E = EscRegister;
using O = detail::FieldOwner;
using R = ReadEffect;
using W = WriteEffect;
using Word = std::uint32_t;
using Byte = std::uint8_t;
namespace fx = spanEffect;

SpanResult refused(bool write, C code, bool open = false) noexcept {
    SpanResult r{};
    r.detail.operation = write ? Operation::SpanWrite : Operation::SpanRead;
    r.detail.code = code;
    if (open) {
        r.detail.open.bufferPossiblyOpened = true;
        r.fifo.handshakePossiblyConsumed = true;
        r.fifo.detail = r.detail;
        r.fifo.detail.operation = write ? Operation::PramWrite : Operation::PramRead;
    }
    return r;
}

Word load(const Byte* src, unsigned width) noexcept {
    Word value{};
    for (unsigned i = 0; i < width; ++i) value |= Word{src[i]} << (8*i);
    return value;
}

void store(Byte* dst, std::uint64_t value, std::size_t width) noexcept {
    for (std::size_t i = 0; i < width; ++i) dst[i] = Byte(value >> (8*i));
}

void record(SpanResult& r, Word bits, CoreEffect effect) noexcept {
    if (effect != CoreEffect::None) r.possibleEffects |= bits;
    if (effect == CoreEffect::Completed) r.completedEffects |= bits;
}

// Invert the public catalog, including its part-specific bank limits. No
// address table in the adapter. User RAM is a single contiguous byte bank.
struct Item {
    E reg{};
    detail::FieldRule rule{};
    unsigned width{};
    Word effect{};
    bool isolated{}; // Requires a separate named operation and its live guards.
};

} // namespace

auto Controller::SpanAccess::resolve(std::size_t address, std::size_t left) const noexcept {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (address == detail::hbiConfiguration.address) {
        if (const auto* bus = owner_.parallelBinding()) {
            auto field = detail::hbiConfiguration;
            if (bus->direct()) field.path = RegisterPath::EscDirect;
            return Item{E::PdiConfiguration, {field, O::Configuration}, field.widthBytes};
        }
    }
#endif
    const auto& p = owner_.profile_;
    const auto ram = registerInfo(p.device,p.pdi,E::UserRam);
    if (ram && address >= ram->address) {
        const auto rule = detail::fieldRule(p.device,p.pdi,E::UserRam,address-ram->address);
        const unsigned width = left >= 4 && !(address%4) ? 4 : left >= 2 && !(address%2) ? 2 : 1;
        return Item{E::UserRam,rule,width};
    }
    for (unsigned id = 1; id < unsigned(E::UserRam); ++id) {
        const auto reg = static_cast<E>(id);
        for (unsigned i = 0; i < 8; ++i) {
            const auto f = registerInfo(p.device,p.pdi,reg,i);
            if (!f || f->address > address) break;
            if (f->address != address) continue;
            unsigned width = f->widthBytes;
            // Vendor ID has only one documented DWORD. The upper half is reserved.
            if (reg == E::VendorId || (reg == E::DcSystemTime && left == 4)) width = 4;
            if (reg == E::ProcessWatchdogStatus && left == 1) width = 1;
            if (reg == E::AlEventRequest && left == 2) width = 2;
            return Item{reg,detail::fieldRule(p.device,p.pdi,reg,i),width};
        }
    }
    return Item{};
}

namespace {
// Classified fields only. Command engines, reset sequences, competing
// clock owners and pin overrides retain their separate operations.
bool classify(Item& item, const Byte* src, unsigned ports) noexcept {
    const auto& rule = item.rule;
    const auto& f = rule.field;
    const auto reg = item.reg;
    const auto w = item.width;
    if (!detail::corePath(f.path) || !w || f.address % w ||
        (w != 8 && !detail::csrMask(w))) return false;
    if (reg == E::UserRam)
        return rule.permits(O::UserRam,src ? detail::Direction::Write : detail::Direction::Read,
                            f.path,w,detail::csrMask(w));
    if (src) {
        if (f.writeEffect == W::ClockControl)
            return rule.writer == O::Sync && (reg == E::DcActivation || reg == E::DcCycleTime);
        if (f.writeEffect != W::Fields) return false;
        switch (reg) {
        case E::StationAlias: return rule.writer == O::Link;
        case E::AlStatus: return rule.writer == O::AlStatus && detail::validAlStatus(load(src,w));
        case E::AlStatusCode: return rule.writer == O::AlStatus;
        case E::SmPdiControl:
            item.effect = fx::managerControl;
            return rule.writer == O::SmControl && *src <= 3;
        case E::AlEventMask: item.isolated = true; return rule.writer == O::Events;
        case E::GeneralPurposeOutput: item.isolated = true; return rule.writer == O::Pins;
        case E::DcLatchControl:
            item.isolated = true;
            item.effect = fx::latch;
            return rule.writer == O::Latch && *src <= 3;
        default: return false;
        }
    }
    if (f.readEffect == R::Acknowledge) {
        switch (reg) {
        case E::AlControl: item.effect = fx::alControl; return rule.reader == O::AlControl;
        case E::SmActivate: item.effect = fx::activation; return rule.reader == O::SmActivation;
        case E::ProcessWatchdogStatus: item.effect = fx::watchdog; return rule.reader == O::Watchdog;
        case E::DcSyncStatus:
            item.isolated = true;
            item.effect = f.index ? fx::sync1 : fx::sync0;
            return rule.reader == O::Sync;
        default: return false;
        }
    }
    if (f.readEffect == R::SnapshotAndAcknowledge) {
        item.isolated = true;
        item.effect = fx::snapshot | fx::latch;
        return rule.reader == O::Latch;
    }
    if (f.readEffect == R::Snapshot) {
        item.effect = fx::snapshot;
        return rule.reader == O::ClockSample;
    }
    if (f.readEffect != R::Observe) return false;
    switch (rule.reader) {
    case O::Passive: case O::Identity: case O::Configuration: case O::Events: case O::Watchdog:
        return true;
    case O::Diagnostics: return f.index < ports;
    case O::ClockSample:
        item.isolated = reg == E::DcProcessingTime;
        return reg != E::DcReceiveTime || f.index < ports;
    case O::Sync:
        item.isolated = reg == E::DcStartTime || reg == E::DcNextSync1;
        return true;
    case O::Latch: item.isolated = true; return true;
    default: return false;
    }
}

template<class T>
void writeTarget(SpanResult& r, const T& reply, std::size_t length, CoreEffect effect) noexcept {
    r.detail = reply.detail;
    r.lastCommand = reply.lastCommand;
    if (effect != CoreEffect::None) r.possible = length;
    if (effect == CoreEffect::Completed) r.completed = length;
}

// Named reads stage a coherent value privately. Track the furthest possible
// target access across guard reads, lost replies and high-low-high sequences.
template<class T>
void readTarget(SpanResult& r, const T& reply, RamSpan span) noexcept {
    r.detail = reply.detail;
    r.lastCommand = reply.lastCommand;
    if (!detail::coreIssued(r.detail) ||
        reply.address < span.address || reply.address-span.address >= span.length) return;
    const auto end = reply.address-span.address + (span.length == 8 ? 4u : 1u);
    if (r.possible < end) r.possible = end;
}
} // namespace

Controller::SpanAccess::~SpanAccess() {
    if (session_) session_->~Session();
}

SpanResult Controller::SpanAccess::startRead(RamSpan span, std::int64_t until, std::uint16_t polls,
                                             SpanOptions options) noexcept {
    return start(false,span,until,polls,options);
}

SpanResult Controller::SpanAccess::startWrite(RamSpan span, std::int64_t until, std::uint16_t polls,
                                              SpanOptions options) noexcept {
    return start(true,span,until,polls,options);
}

SpanResult Controller::SpanAccess::start(bool write, RamSpan span, std::int64_t until,
                                         std::uint16_t polls, const SpanOptions& options) noexcept {
    const auto prior = std::get_if<ImageWindow>(&options.window);
    const bool open = prior && prior->opened() != CoreEffect::None && prior->closed() == CoreEffect::None;
    if (running_ || work_.index() || owner_.busy_) return refused(write,C::Busy,open);
    const auto invalid = refused(write,C::InvalidRequest,open);
    const auto& p = owner_.profile_;
    const auto src = span.storage.source;
    if (!polls || !span.length || span.length > span.storage.capacity ||
        bool(src) != write || bool(span.storage.destination) == write ||
        !p.externalEepromDefaults) return invalid;
    if (owner_.state_ != AccessState::Ready) return refused(write,C::NotReady,open);
    span_ = span;
    polls_ = polls;
    result_ = {};
    upper_ = false;
    if (span.address >= 0x1000) {
        const auto token = std::get_if<MappingToken>(&options.window);
        if (!token && !prior) return invalid;
        const auto window = token ? ImageWindow{*token,token->span()} : *prior;
        const auto& image = window.image_;
        const auto offset = span.address < image.start ? image.length : span.address - image.start;
        Word needed = span.address == image.start ? fx::bufferStart : 0;
        if (offset < image.length && image.length-offset == span.length) needed |= fx::bufferEnd;
        if ((needed & ~options.effects) || (image.mode == SmMode::Buffered &&
            (offset || span.length != image.length))) return invalid;
        running_ = true;
        if (write) accept(work_.emplace<FifoWrite>(owner_).startSpan(window,span,until,polls));
        else accept(work_.emplace<FifoRead>(owner_).startSpan(window,span,until,polls));
        if (open && !result_.fifo.next) {
            result_.fifo.handshakePossiblyConsumed = true;
            result_.fifo.detail.open.bufferPossiblyOpened = result_.detail.open.bufferPossiblyOpened = true;
        }
        return publish();
    }
    if (options.window.index() || span.length > 0x1000u-span.address) return invalid;
    remaining_ = 0;
    guard_.reset();
    Item first{};
    const unsigned ports = *owner_.board_.chipMode < 2 ? 2 : 3;
    for (std::size_t i = 0; i < span.length;) {
        const auto left = span.length-i;
        auto item = resolve(span.address+i,left);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        if (const auto* bus = owner_.parallelBinding(); bus && bus->direct() &&
            !bus->supportsCore(span.address+i, item.width)) return invalid;
#endif
        if (item.width > left || !classify(item,src ? src+i : nullptr,ports) ||
            (item.effect & ~options.effects) || (item.isolated && item.width != span.length))
            return invalid;
        if (!i) first = item;
        if (write && item.reg == E::AlStatus) {
            if (owner_.deviceEmulation_) return refused(write,C::ConfigurationMismatch);
            guard_ = E::EscConfiguration;
        }
        if (write && (item.reg == E::DcActivation || item.reg == E::DcCycleTime))
            guard_ = E::DcCyclicControl;
        remaining_ += item.width == 8 ? 2u : 1u;
        i += item.width;
    }
    if (guard_) {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        if (const auto* bus = owner_.parallelBinding(); bus && bus->direct() &&
            !bus->supportsCore(0, 1)) return invalid;
#endif
        const auto rule = detail::fieldRule(p.device,p.pdi,*guard_,0);
        if (!detail::corePath(rule.field.path) || rule.field.widthBytes != 1 ||
            rule.field.readEffect != R::Observe ||
            rule.reader != (*guard_ == E::EscConfiguration ? O::Passive : O::Sync)) return invalid;
    }
    if (!first.isolated) {
        static_assert(sizeof(Session) <= sizeof(Group) && alignof(Session) <= alignof(Group));
        session_ = ::new (work_.emplace<Group>().storage) Session(owner_,until);
        session_->beginGroup();
        return check();
    }

    const auto index = first.rule.field.index;
    const auto channel = index ? SyncChannel::Sync1 : SyncChannel::Sync0;
    running_ = true;
    switch (first.reg) {
    case E::AlEventMask:
        accept(work_.emplace<EventRegisters>(owner_).startMask(load(src,4),until,polls));
        break;
    case E::GeneralPurposeOutput:
        accept(work_.emplace<PinFunctions>(owner_).startGpo(options.gpio,0xFFFF,load(src,2),until,polls));
        break;
    case E::DcSyncStatus:
        accept(work_.emplace<SyncPulses>(owner_).startAcknowledge(channel,until,polls));
        break;
    case E::DcStartTime: case E::DcNextSync1:
        accept(work_.emplace<SyncPulses>(owner_).startNext(first.reg == E::DcStartTime ?
               SyncChannel::Sync0 : SyncChannel::Sync1,until,polls));
        break;
    case E::DcProcessingTime:
        accept(work_.emplace<DcRead>(owner_).start(DcSource::Processing,until,polls));
        break;
    default: {
        const auto input = options.latch;
        if (input.channel != (index ? LatchChannel::Latch1 : LatchChannel::Latch0)) {
            running_ = false;
            return invalid;
        }
        auto& work = work_.emplace<LatchCapture>(owner_);
        if (src) accept(work.startConfigure(input,{LatchMode(*src & 1),LatchMode(*src >> 1)},until,polls));
        else if (first.reg == E::DcLatchControl || first.reg == E::DcLatchStatus)
            accept(work.startStatus(input,until,polls));
        else accept(work.startConsume(input,first.reg == E::DcLatchRisingTime ?
                    LatchEdge::Rising : LatchEdge::Falling,until,polls));
        break;
    }
    }
    return publish();
}

void Controller::SpanAccess::advanceCore() noexcept {
    const auto& p = owner_.profile_;
    auto& r = result_;
    auto& d = r.detail;
    const auto src = span_.storage.source;
    const auto address = span_.address + r.completed;
    const auto offset = upper_ ? 4u : 0u;
    const auto start = r.completed-offset;
    auto item = resolve(span_.address+start,span_.length-start);
    // Reconstruct from the immutable request, never from an observed value.
    if (!classify(item,src ? src+start : nullptr,*owner_.board_.chipMode < 2 ? 2 : 3)) {
        d.code = C::InvalidRequest;
        return;
    }
    const unsigned width = item.width == 8 ? 4 : item.width;
    detail::CoreRequest request{static_cast<Word>(address),width};
    if (guard_) request = {registerInfo(p.device,p.pdi,*guard_)->address,1};
    else if (src) request.data = load(src+r.completed,width);
    const auto later = remaining_ - unsigned(!guard_);
    const auto reply = session_->advanceGroup(request,polls_,src ? 0 : later,src ? later : 0,r.lastCommand);
    d = reply.detail;
    r.lastCommand = reply.lastCommand;
    if (guard_) {
        if (reply.value) {
            const bool sync = *guard_ == E::DcCyclicControl;
            if (sync && *reply.value == 255) d.code = C::FloatingBus;
            else if (bool(*reply.value & 1) != sync) d.code = C::ConfigurationMismatch;
            else {
                guard_.reset();
                d.code = C::Pending;
            }
        }
        return;
    }
    const bool launch = detail::coreIssued(d);
    const bool done = detail::coreCompleted(d);
    if (launch || done) {
        r.possible = r.completed + width;
        if (!upper_) record(r,item.effect,done ? CoreEffect::Completed : CoreEffect::Possible);
    }
    if (reply.value) {
        const auto value = *reply.value;
        if (item.reg == E::ProductId && !upper_ && (value >> 16) != detail::chipId(p.device))
            d.code = C::WrongDevice;
        else if (session_->contradictsBinding(item.reg,value,upper_))
            d.code = item.reg == E::DlStatus ? C::NotReady : C::ConfigurationMismatch;
        else store(span_.storage.destination+r.completed,value,width);
    }
    if (d.code == C::Success) {
        r.completed += width;
        upper_ = item.width == 8 && !upper_;
        if (--remaining_) d.code = C::Pending;
    }
    if (src && r.completed && d.code != C::Success) d.open.writePossiblyCommitted = true;
}

void Controller::SpanAccess::accept(const FifoResult& f) noexcept {
    auto& r = result_;
    r.fifo = f;
    r.detail = f.detail;
    r.lastCommand = f.lastCommand;
    r.completed = span_.storage.source ? f.coreBytes : f.hostBytes;
    r.possible = f.possibleBytes;
    record(r,fx::bufferStart,f.opened);
    record(r,fx::bufferEnd,f.closed);
}

void Controller::SpanAccess::accept(const EventRegisterResult& e) noexcept {
    writeTarget(result_,e,4,e.maskWrite);
}

void Controller::SpanAccess::accept(const PinResult& p) noexcept {
    writeTarget(result_,p,2,p.write);
}

void Controller::SpanAccess::accept(const SyncResult& s) noexcept {
    readTarget(result_,s,span_);
    record(result_,s.channel == SyncChannel::Sync1 ? fx::sync1 : fx::sync0,s.statusRead);
    if (s.wasAsserted) *span_.storage.destination = Byte(*s.wasAsserted);
    if (s.next) store(span_.storage.destination,s.next->ns,8);
}

void Controller::SpanAccess::accept(const LatchResult& l) noexcept {
    if (span_.storage.source) {
        writeTarget(result_,l,1,l.controlWrite);
        record(result_,fx::latch,l.controlWrite);
        return;
    }
    readTarget(result_,l,span_);
    record(result_,fx::latch | fx::snapshot,l.timeRead);
    if (!l.status) return;
    const auto& s = *l.status;
    auto dst = span_.storage.destination;
    if (l.time) store(dst,l.time->ns,8);
    else if (span_.address == registerInfo(owner_.profile_.device,owner_.profile_.pdi,
             E::DcLatchControl,unsigned(l.input.channel))->address)
        *dst = Byte(unsigned(s.modes.rising) | (unsigned(s.modes.falling) << 1));
    else *dst = Byte(s.risingPending | (s.fallingPending << 1) | (s.pinHigh << 2));
}

void Controller::SpanAccess::accept(const DcResult& dc) noexcept {
    readTarget(result_,dc,span_);
    if (dc.sample) store(span_.storage.destination,
                         std::get<LocalTime<std::uint64_t>>(dc.sample->value).ns,8);
}

SpanResult Controller::SpanAccess::publish() noexcept {
    auto& d = result_.detail;
    const bool write = span_.storage.source != nullptr;
    d.operation = write ? Operation::SpanWrite : Operation::SpanRead;
    if (d.code == C::Success) result_.possible = result_.completed = span_.length;
    if (d.code != C::Pending) {
        if (session_) {
            // Network ownership is a normal SYNC guard refusal. As in
            // SyncPulses, keep the binding ready after that clean read.
            if (guard_ == E::DcCyclicControl) session_->releasePad(d);
            else session_->releaseField(d);
            session_->~Session();
            session_ = nullptr;
        }
        work_.emplace<std::monostate>();
    }
    running_ = false;
    return result_;
}

SpanResult Controller::SpanAccess::check() noexcept {
    if (running_ || !work_.index())
        return refused(span_.storage.source != nullptr,running_ ? C::Busy : C::InvalidRequest);
    running_ = true;
    std::visit([this](auto& work) {
        using T = std::decay_t<decltype(work)>;
        if constexpr (std::is_same_v<T,Group>) advanceCore();
        else if constexpr (!std::is_same_v<T,std::monostate>) accept(work.check());
    },work_);
    return publish();
}

SpanResult Controller::readSpan(RamSpan span, std::int64_t until, std::uint16_t polls,
                                 SpanOptions options) noexcept {
    SpanAccess work(*this);
    auto r = work.startRead(span,until,polls,options);
    while (r.detail.code == C::Pending) r = work.check();
    return r;
}

SpanResult Controller::writeSpan(RamSpan span, std::int64_t until, std::uint16_t polls,
                                  SpanOptions options) noexcept {
    SpanAccess work(*this);
    auto r = work.startWrite(span,until,polls,options);
    while (r.detail.code == C::Pending) r = work.check();
    return r;
}

} // namespace lan925x
