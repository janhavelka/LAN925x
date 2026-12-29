#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
#include "ControllerSession.h"
#include "FieldAccess.h"

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using Word = std::uint32_t;
constexpr unsigned control = 32784, filterA = 32785, filterB = 32786;
constexpr Word routing = 0x3CE;
constexpr auto pm = SystemRegister::PmtCtrl;

WakeResult refused(Op op, Code code = Code::InvalidRequest) noexcept {
    WakeResult r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}

// Table 3-1 SPI pads and PMT_CTRL p.58. Occupied includes any board
// or EEPROM role, even a temporarily inactive one.
bool valid(Device device, WakeRouting r) noexcept {
    const bool first = device == Device::Lan9252;
    if (first ? r.package != PinPackage::Qfn64 && r.package != PinPackage::Tqfp64 :
        r.package != (device == Device::Lan9253 ? PinPackage::Qfn64 : PinPackage::Tqfp80)) return false;
    if (r.pin == WakePin::Irq) return !r.activeHigh && !r.pulse50ms && !r.pushPull;
    if (first || r.pin < WakePin::ErrLed || r.pin > WakePin::Sync1Latch1 ||
        (r.activeHigh && !r.pushPull)) return false;
    return r.occupied && *r.occupied <= 15 && !(*r.occupied & (1u << (unsigned(r.pin)-2)));
}

// DS00001909A pp.134-135, DS00003421B pp.193-194, DS00003422B
// pp.214-215. LSB of data first, feedback from the high end of CRC.
bool checksum(const WakeFilter& f, bool enabled, unsigned& crc) noexcept {
    if (f.bank || f.offset > 255 || f.length > 128 || enabled != (f.length != 0)) return false;
    bool any = false;
    crc = 65535;
    for (unsigned j = 0; j < 128; ++j) {
        if (!(f.mask[j/8] & (1u << (j%8)))) continue;
        if (j >= f.length) return false;
        any = true;
        for (unsigned b = 0; b < 8; ++b) {
            const bool feedback = ((crc >> 15) ^ (unsigned(f.sample[j]) >> b)) & 1;
            crc = ((crc << 1) & 65535) ^ (feedback ? 0x8005u : 0u);
        }
    }
    return any == enabled;
}
} // namespace

Controller::Wake::~Wake() {
    // Mii owns an active claim. Between claims the outer operation owns the bus.
    if (active_ && !mi_.session_) {
        owner_.busy_ = false;
        owner_.state_ = AccessState::Uncertain;
    }
}

void Controller::Wake::add(Kind k, unsigned index, unsigned value) noexcept {
    plan_[count_++] = {k,static_cast<std::uint16_t>(index),static_cast<std::uint16_t>(value)};
}

WakeResult Controller::Wake::startArm(const WakeRequest& request, std::int64_t deadline,
                                       std::uint16_t polls, std::uint16_t csr) noexcept {
    constexpr auto op = Op::WakeArm;
    if (active_ || owner_.busy_) return refused(op,Code::Busy);
    const auto sources = request.sources;
    const auto& f = request.filter;
    const auto r = request.route;
    unsigned crc{};
    // DS00003421B/3422B pp. 24, 52, 58 and 315/336. The verified
    // PDI configuration takes precedence over a contradictory pad mask.
    // Disarming leaves the shared route unchanged.
    // On PDI 05h these bits select the SPI clock mode. Table 3-7
    // disables the WAIT_ACK function independently of that mode.
    bool waitEnabled = !detail::beckhoff(owner_.profile_.pdi) &&
                       (owner_.board_.spiConfiguration.value_or(0) & 3) != 0;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (const auto* bus = owner_.parallelBinding())
        waitEnabled = bus->profile_.wait != ParallelWait::Fixed;
#endif
    if (sources > 127 || !valid(owner_.profile_.device,r) ||
        (sources && r.pin == WakePin::WaitAck && waitEnabled) ||
        !checksum(f,(sources & wake::filter) != 0,crc)) return refused(op);
    route_ = r.pin == WakePin::Irq ? 0u :
        ((Word(r.pin)-1) << 7) | (r.pushPull ? 64u : 0u) | (r.activeHigh ? 4u : 0u) |
        (r.pulse50ms ? 8u : 0u) | 2u;
    enable_ = sources != 0;
    count_ = 0;
    add(Kind::Power);
    add(Kind::Mode);
    add(Kind::Disable);
    // Any enabled interrupt can wake the part. Replace the whole mask.
    // W1C lanes stay zero throughout programming, including sticky flags.
    add(Kind::SetMask,30,0);
    add(Kind::Write,control,0);
    add(Kind::Write,filterA,0);
    if (sources & (wake::address | wake::magic | wake::filter)) {
        for (unsigned i = 0; i < 3; ++i)
            add(Kind::Write,32865+i,(unsigned(request.mac[2*i]) << 8) | request.mac[2*i+1]);
    }
    if (sources & wake::filter) {
        for (unsigned i = 0; i < 8; ++i)
            add(Kind::Write,32808-i,f.mask[2*i] | (unsigned(f.mask[2*i+1]) << 8));
        add(Kind::Write,filterB,crc);
        add(Kind::Write,filterA,0x8000u | (f.matchAddress ? 1024u : 0u) |
            (f.anyMulticast ? 512u : 0u) | (f.broadcast ? 256u : 0u) | unsigned(f.offset));
    }
    if (enable_) add(Kind::SetMask,30,(sources & 15 ? 256u : 0u) | (sources & wake::energy ? 128u : 0u) |
                     (sources & wake::linkDown ? 16u : 0u) | (sources & wake::linkUp ? 512u : 0u));
    // Unmask before WOL_INT can rise. A match in the reverse interval
    // could strand a sticky cause without generating a PHY interrupt.
    if (sources & 15) add(Kind::Write,control,256u | unsigned(sources & 15));
    // A present carrier may assert INT7 immediately on entering EDPD.
    add(Kind::Energy,17,sources & wake::energy ? 8192 : 0);
    add(Kind::Power);
    add(Kind::Commit);
    add(Kind::Verify);
    return start(op,request.phy,deadline,polls,csr);
}

WakeResult Controller::Wake::startObserve(MiiPhy phy, std::int64_t deadline,
                                           std::uint16_t polls, std::uint16_t csr) noexcept {
    if (active_ || owner_.busy_) return refused(Op::WakeObserve,Code::Busy);
    count_ = 0;
    add(Kind::Power);
    add(Kind::Mode);
    add(Kind::Mask);
    add(Kind::Read,control);
    add(Kind::Read,filterA);
    add(Kind::Consume);
    return start(Op::WakeObserve,phy,deadline,polls,csr);
}

WakeResult Controller::Wake::startAcknowledge(std::int64_t deadline, std::uint16_t polls,
                                               std::uint16_t csr) noexcept {
    constexpr auto op = Op::WakeAcknowledge;
    if (active_ || owner_.busy_) return refused(op,Code::Busy);
    if (!saved_) return refused(op);
    if (epoch_ != owner_.wakeEpoch_[result_.phy == MiiPhy::B ? 1 : 0] ||
        startup_ != owner_.startupEpoch_)
        return refused(op,Code::Invalidated);
    const auto& r = result_;
    count_ = 0;
    add(Kind::Power);
    add(Kind::Mode);
    // Tables 11-2 / 10-2 note 3. Mask a serviced ENERGYON until rearmed.
    if (*r.mask & *r.interrupts & 128) add(Kind::SetMask,30,*r.mask & 0x37E);
    if (*r.filter & 0x4000) add(Kind::Write,filterA,*r.filter & 0xC7FF);
    if (*r.control & 240) add(Kind::Write,control,*r.control & 0x1FF);
    add(Kind::Read,filterA);
    add(Kind::Read,control);
    // Never consume PHY 29 again here. A new edge belongs to a fresh
    // observation. A live PHY interrupt defeats PMT W1C, checked below.
    if (*r.power & (r.phy == MiiPhy::A ? 0x10000u : 0x20000u)) {
        add(Kind::Power);
        add(Kind::Commit);
        add(Kind::Verify);
    }
    return start(op,r.phy,deadline,polls,csr);
}

WakeResult Controller::Wake::start(Op op, MiiPhy phy, std::int64_t deadline,
                                    std::uint16_t polls, std::uint16_t csr) noexcept {
    const auto& p = owner_.profile_;
    const auto rule = detail::fieldRule(p.device,p.pdi,pm,0);
    // Largest claim is seven MI commands. Bound aggregate bytes before CS.
    const auto maxFrames = count_ * (120ull + 7ull * polls) * (3ull + csr);
    if ((phy != MiiPhy::A && phy != MiiPhy::B) ||
        !p.externalEepromDefaults || !owner_.supportsCoreBytes() || rule.writer != detail::FieldOwner::Power ||
        rule.field.writeEffect != WriteEffect::Command || polls < 2 || !csr ||
        maxFrames > owner_.maxPollFrames()) return refused(op);
    if (owner_.state_ != AccessState::Ready) return refused(op,Code::NotReady);
    saved_ = changed_ = false;
    active_ = true;
    deadline_ = deadline;
    polls_ = polls;
    csr_ = csr;
    attempts_ = sent_ = received_ = 0;
    budget_ = {};
    mi_.wakeBudget_ = &budget_;
    result_ = {};
    result_.detail.operation = op;
    result_.phy = phy;
    return check();
}

// Minimum guarded core read/write counts at two MI polls, including
// verified restoration. See Mii.cpp begin, update, transfer and cleanup.
void Controller::Wake::reserve(unsigned first) noexcept {
    mi_.laterReads_ = mi_.laterWrites_ = mi_.hostReads_ = mi_.hostWrites_ = 0;
    for (unsigned i = first; i < count_; ++i) {
        switch (plan_[i].kind) {
        case Kind::Power: case Kind::Verify: ++mi_.hostReads_; break;
        case Kind::Disable: case Kind::Commit: ++mi_.hostWrites_; break;
        case Kind::Mode: case Kind::Mask: case Kind::Consume:
            mi_.laterReads_ += 33; mi_.laterWrites_ += 8; break;
        case Kind::Energy: case Kind::SetMask:
            mi_.laterReads_ += 44; mi_.laterWrites_ += 10; break;
        case Kind::Read: mi_.laterReads_ += 111; mi_.laterWrites_ += 23; break;
        case Kind::Write: mi_.laterReads_ += 108; mi_.laterWrites_ += 24; break;
        }
    }
}

OperationResult Controller::Wake::host(Kind kind) noexcept {
    const auto op = result_.detail.operation;
    const bool arm = op == Op::WakeArm;
    const Word enable = result_.phy == MiiPhy::A ? 0x4000u : 0x8000u;
    const Word status = enable << 2;
    const bool first = owner_.profile_.device == Device::Lan9252;
    const Word fields = first ? 0xEC00C000u : 0xEC00C3CEu;
    const bool write = kind == Kind::Disable || kind == Kind::Commit;
    Session session(owner_,deadline_);
    session.beginGroup(&budget_);
    auto& bus = session.system_;
    session.reserveGroup(mi_.laterReads_,mi_.laterWrites_,mi_.hostWrites_,mi_.hostReads_);
    if (write) {
        expected_ = *result_.power & fields;
        if (arm) {
            expected_ &= ~enable;
            if (kind == Kind::Commit && enable_) expected_ = (expected_ & ~routing) | route_ | enable;
        }
    }
    const auto word = expected_ | (write && !arm ? status : 0u);
    auto reply = write ? bus.write(pm,word) : session.readCheckedWord(pm);
    auto& d = reply.detail;
    d.phase = write ? OperationPhase::SystemWrite : OperationPhase::SystemRead;
    if (d.space == RegisterPath::System) bus.publish(d);
    if (write && d.attempt.deviceEffectPossible) {
        changed_ = true;
        auto& effect = kind == Kind::Disable ? result_.disable : result_.powerWrite;
        effect = d.code == Code::Success ? CoreEffect::Completed : CoreEffect::Possible;
    }
    if (!write && d.code == Code::Success) {
        const auto v = *reply.value;
        result_.power = v;
        if (!(v & 1) || (v & 0x10200000u)) d.code = Code::NotReady;
        else if ((v >> 29) > 3 || (!first && ((v >> 7) & 7) > 4)) d.code = Code::ConfigurationMismatch;
        else if (kind == Kind::Verify) {
            if ((v & fields) != expected_) d.code = Code::ConfigurationMismatch;
            else if (!arm && (v & status)) d.code = Code::NotReady;
        } else if (arm && enable_ && (v & (0xC000u ^ enable)) && (v & fields & routing) != route_)
            d.code = Code::ConfigurationMismatch; // Shared output already in use by the peer.
        else if (op == Op::WakeAcknowledge && result_.completed && !(v & status)) d.code = Code::NotReady;
    }
    session.releaseField(d);
    return d;
}

OperationResult Controller::Wake::access(Step s) noexcept {
    auto& r = result_;
    const auto phy = r.phy;
    const auto operation = r.detail.operation;
    MiiResult a{};
    if (mi_.session_) a = mi_.check();
    else switch (s.kind) {
    case Kind::Mode: a = mi_.start(Op::WakeMode,phy,17,0,0,deadline_,polls_,csr_); break;
    case Kind::Energy: a = mi_.start(Op::WakeArm,phy,17,8192,s.value,deadline_,polls_,csr_); break;
    case Kind::Mask: a = mi_.startRead(phy,30,deadline_,polls_,csr_); break;
    case Kind::SetMask: a = mi_.startInterruptMask(phy,0x3FE,s.value,deadline_,polls_,csr_); break;
    case Kind::Consume: a = mi_.startConsumeInterrupts(phy,deadline_,polls_,csr_); break;
    default:
        a = mi_.start(s.kind == Kind::Read ? Op::WakeRead : Op::WakeWrite,phy,14,0,s.value,
                      deadline_,polls_,csr_,{MmdDevice::Pcs,s.index});
        break;
    }
    r.access = a;
    if (a.write != CoreEffect::None) changed_ = true;
    if (s.kind == Kind::Consume) r.consumed = a.read;
    auto d = a.detail;
    if (d.code != Code::Success) return d;
    const auto v = *a.data;
    const bool ack = operation == Op::WakeAcknowledge;
    switch (s.kind) {
    case Kind::Mode: r.mode = v; break;
    case Kind::Mask: r.mask = v; break;
    case Kind::Consume: r.interrupts = v; break;
    case Kind::Read:
        if (s.index == control) r.control = v;
        else r.filter = v;
        if (ack && (v & (s.index == control ? 240 : 16384))) d.code = Code::NotReady;
        break;
    default: return d;
    }
    if (v == 65535) d.code = Code::FloatingBus;
    return d;
}

WakeResult Controller::Wake::check() noexcept {
    auto& r = result_;
    const auto op = r.detail.operation;
    if (running_) return refused(op,Code::Busy);
    if (!active_) return refused(op);
    running_ = true;
    const auto s = plan_[r.completed];
    if (!mi_.session_) {
        // Transfer exclusivity directly to the next session before any callback.
        owner_.busy_ = false;
        reserve(r.completed+1);
    }
    auto d = s.kind <= Kind::Verify ? host(s.kind) : access(s);
    d.operation = op;
    d.attempts += attempts_;
    d.sent += sent_;
    d.received += received_;
    d.deviceEffectPossible |= attempts_ != 0;
    if (d.code == Code::Success) {
        attempts_ = d.attempts;
        sent_ = d.sent;
        received_ = d.received;
        if (++r.completed < count_) {
            owner_.busy_ = true;
            d.code = Code::Pending;
        } else if (op == Op::WakeObserve) {
            saved_ = true;
            epoch_ = owner_.wakeEpoch_[r.phy == MiiPhy::B ? 1 : 0];
            startup_ = owner_.startupEpoch_;
        }
    }
    active_ = d.code == Code::Pending;
    if (d.code != Code::Success && changed_) d.open.writePossiblyCommitted = true;
    if (!active_ && d.code != Code::Success && d.deviceEffectPossible && owner_.state_ == AccessState::Ready)
        owner_.state_ = AccessState::Uncertain;
    r.detail = d;
    running_ = false;
    return r;
}
} // namespace lan925x
#endif
