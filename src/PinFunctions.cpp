#include "ControllerSession.h"
#include "FieldAccess.h"

#include <new>

namespace lan925x {
namespace {
using Code = OperationCode;
using Op = Operation;
using E = EscRegister;
using S = SystemRegister;
using Owner = detail::FieldOwner;
using Phase = OperationPhase;
using Word = std::uint32_t;
constexpr Word disabled = Word{1} << 26;
constexpr Word run = 8, error = 16;

bool fits(Device device, PinPackage package) noexcept {
    // DS00001909A tables 3-1/2, DS00003421B and DS00003422B table 3-1.
    switch (device) {
    case Device::Lan9252: return package == PinPackage::Qfn64 || package == PinPackage::Tqfp64;
    case Device::Lan9253: return package == PinPackage::Qfn64;
    case Device::Lan9254: return package == PinPackage::Tqfp80;
    default: return false;
    }
}

std::uint16_t expand(Word pairs) noexcept {
    Word mask = 0;
    for (unsigned i = 0; i < 8; ++i)
        if (pairs & (1u << i)) mask |= 3u << (2*i);
    return static_cast<std::uint16_t>(mask);
}

struct Field {
    E reg;
    unsigned width;
    bool write{};
};
struct Plan {
    unsigned count;
    Field fields[3];
    unsigned hostReads{};
    bool hostWrite{};
};

Plan plan(Op op, bool first, Indicator led, StateLed state) noexcept {
    if (op == Op::GpioRead || op == Op::GpoWrite)
        return {3, {{E::ExtendedPdiConfiguration,2}, {E::GeneralPurposeOutput,2},
                    {op == Op::GpioRead ? E::GeneralPurposeInput : E::GeneralPurposeOutput,2,
                     op == Op::GpoWrite}}};
    Plan p{};
    p.hostReads = !first && (op == Op::LedRead || op == Op::LedPolarity ||
                             state != StateLed::Separate) ? 2u : 1u;
    if (!first) p.fields[p.count++] = {E::AsicConfiguration,2};
    p.hostWrite = op == Op::LedDisable || op == Op::LedPolarity;
    if (!p.hostWrite) p.fields[p.count++] = {
        led == Indicator::Run ? E::RunLedOverride : E::ErrLedOverride,1,op == Op::LedOverride};
    return p;
}

bool allowed(const SpiProfile& p, Field f) noexcept {
    const auto rule = detail::fieldRule(p.device, p.pdi, f.reg, 0);
    const auto& info = rule.field;
    if (!detail::corePath(info.path) || info.widthBytes != f.width ||
        info.address % f.width || info.address > 0x1000u - f.width) return false;
    if (f.write) return rule.writer == Owner::Pins && info.writeEffect == WriteEffect::Fields;
    const auto owner = f.reg == E::GeneralPurposeInput || f.reg == E::GeneralPurposeOutput ||
                       f.reg == E::AsicConfiguration ?
                       Owner::Passive : f.reg == E::RunLedOverride || f.reg == E::ErrLedOverride ?
                       Owner::Pins : Owner::Configuration;
    return rule.reader == owner && info.readEffect == ReadEffect::Observe;
}

PinResult refused(Op op, Code code) noexcept {
    PinResult r{};
    r.detail.operation = op;
    r.detail.code = code;
    return r;
}
} // namespace

Controller::PinFunctions::~PinFunctions() {
    if (session_) session_->~Session();
}

PinResult Controller::PinFunctions::startGpio(GpioRouting route, std::int64_t until,
                                               std::uint16_t polls) noexcept {
    return start({Op::GpioRead,route}, until, polls);
}

PinResult Controller::PinFunctions::startGpo(GpioRouting route, Word mask, Word bits,
                                              std::int64_t until, std::uint16_t polls) noexcept {
    return start({Op::GpoWrite,route,{},{},mask,bits}, until, polls);
}

PinResult Controller::PinFunctions::startLed(LedRouting route, Indicator led, std::int64_t until,
                                              std::uint16_t polls) noexcept {
    return start({Op::LedRead,{},route,led}, until, polls);
}

PinResult Controller::PinFunctions::startOverride(LedRouting route, Indicator led,
                                                   std::optional<unsigned> code,
                                                   std::int64_t until, std::uint16_t polls) noexcept {
    if (code && *code > 15) return refused(Op::LedOverride, Code::InvalidRequest);
    return start({Op::LedOverride,{},route,led,0,code ? 16u | *code : 0u}, until, polls);
}

PinResult Controller::PinFunctions::startDisable(LedRouting route, bool disable,
                                                  std::int64_t until, std::uint16_t polls) noexcept {
    return start({Op::LedDisable,{},route,{},disabled,disable ? disabled : 0u}, until, polls);
}

PinResult Controller::PinFunctions::startPolarity(LedRouting route, Word mask, Word activeHigh,
                                                   std::int64_t until, std::uint16_t polls) noexcept {
    return start({Op::LedPolarity,{},route,{},mask,activeHigh}, until, polls);
}

PinResult Controller::PinFunctions::start(Request r, std::int64_t until, std::uint16_t polls) noexcept {
    const auto op = r.op;
    if (session_ || owner_.busy_) return refused(op, Code::Busy);
    const auto& p = owner_.profile_;
    const bool first = p.device == Device::Lan9252;
    const bool mii = (owner_.board_.chipMode.value_or(0) & 2) != 0;
    const auto invalid = refused(op, Code::InvalidRequest);
    if (!polls) return invalid;
    if (op == Op::GpioRead || op == Op::GpoWrite) {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        // The GPIO mapping of 0152h only applies to SPI with GPIO
        // (52 pp. 200-201, 53 pp. 266-267, 54 pp. 287-288).
        if (owner_.parallelBinding()) return invalid;
#endif
        const auto g = r.gpio;
        if (mii || !fits(p.device,g.package) || !g.connected) return invalid;
        const Word outputs = g.connected & expand(g.outputPairs);
        if (op == Op::GpoWrite && (!r.mask || (r.mask & ~outputs) || (r.bits & ~r.mask))) return invalid;
    } else {
        const Word fixed = mii ? 15u : 11u; // LINK2 displaces GPIO10 only in SPI with MII.
        const Word pins = r.leds.connected;
        if (!fits(p.device,r.leds.package) || (pins & ~(fixed | (first ? 0u : error))) ||
            r.leds.state > StateLed::IndependentDrivers ||
            (r.leds.state != StateLed::Separate && (pins & (run | error)) != (run | error))) return invalid;
        if (op == Op::LedDisable) {
            if ((pins & fixed) != fixed) return invalid;
        } else if (op == Op::LedPolarity) {
            if (first || !r.mask || (r.mask & ~pins) || (r.bits & ~r.mask)) return invalid;
        } else if ((r.led != Indicator::Run && r.led != Indicator::Error) ||
                   !(pins & (r.led == Indicator::Run ? run : error))) return invalid;
    }
    const auto seq = plan(op, first, r.led, r.leds.state);
    for (unsigned i = 0; i < seq.count; ++i)
        if (!allowed(p,seq.fields[i]) || (seq.fields[i].width == 1 && !owner_.supportsCoreBytes()))
            return invalid;
    if (owner_.state_ != AccessState::Ready) return refused(op, Code::NotReady);
    static_assert(sizeof(Session) <= sizeof(storage_) && alignof(Session) <= alignof(PinFunctions));
    session_ = ::new (storage_) Session(owner_, until);
    session_->beginGroup();
    result_ = {};
    result_.detail.operation = op;
    request_ = r;
    gpio_ = {};
    led_ = {};
    polls_ = polls;
    step_ = 0;
    return check();
}

OperationResult Controller::PinFunctions::hostRead(S reg, unsigned reads, unsigned writes) noexcept {
    const auto reply = session_->readCheckedWord(reg, static_cast<std::uint16_t>(reads),
                                                 static_cast<std::uint16_t>(writes));
    auto d = reply.detail;
    d.phase = Phase::SystemRead;
    if (d.space == RegisterPath::System) session_->system_.publish(d);
    if (d.code != Code::Success) return d;
    const Word value = *reply.value;
    const bool first = owner_.profile_.device == Device::Lan9252;
    const auto op = request_.op;
    if (reg == S::PmtCtrl) {
        // pp. 47-49/56-59/56-59. Never copy W1C status, sleep, ECAT_DIS or READY.
        const Word pme = first ? 0 : (value >> 7) & 7;
        led_.disabled = (value & disabled) != 0;
        if (!(value & 1) || (value & 0x10200000u)) d.code = Code::NotReady;
        else if (pme > 4 || (pme == 1 && (request_.leds.connected & error)) ||
                 (led_.disabled && (op == Op::LedOverride || op == Op::LedPolarity)) ||
                 (op == Op::LedDisable && (value >> 29) > 3)) d.code = Code::ConfigurationMismatch;
        hostWord_ = value & (first ? 0xE800C000u : 0xE800C3CEu);
    } else {
        // pp. 377-378/399-400. Preserve both PHYs' ANEG and AMDIX disables.
        if (!(value & 0x08000000u)) d.code = Code::NotReady;
        led_.activeHigh = static_cast<std::uint8_t>(value & 31);
        if (op == Op::LedPolarity) hostWord_ = value & 0x0780001Fu;
        // 53/54 section 11.12.3, pp. 276/297. Check the resulting pair
        // before driving it. Still allow observation and turning LEDs off.
        const auto state = request_.leds.state;
        if (d.code == Code::Success && (state == StateLed::MatchingPolarity || state == StateLed::OneInverter) &&
            (op == Op::LedOverride || op == Op::LedPolarity || (op == Op::LedDisable && !request_.bits))) {
            const Word next = op == Op::LedPolarity ? (value & ~request_.mask) | request_.bits : value;
            const bool opposite = bool(next & run) != bool(next & error);
            if (opposite != (state == StateLed::OneInverter)) d.code = Code::ConfigurationMismatch;
        }
    }
    return d;
}

void Controller::PinFunctions::observe(E reg, Word value) noexcept {
    auto& d = result_.detail;
    if (reg == E::ExtendedPdiConfiguration) {
        // GPIO sections pp. 201/267/288. Both bytes are significant.
        gpio_.outputs = expand(value);
        gpio_.openDrain = expand(value >> 8);
        const auto g = request_.gpio;
        if (value != (Word{g.outputPairs} | (Word{g.openDrainPairs} << 8)))
            d.code = Code::ConfigurationMismatch;
    } else if (reg == E::GeneralPurposeOutput) {
        gpio_.gpo = static_cast<std::uint16_t>(value);
        request_.bits |= value & ~request_.mask;
    } else if (reg == E::GeneralPurposeInput) {
        gpio_.gpi = static_cast<std::uint16_t>(value);
    } else if (reg == E::AsicConfiguration) {
        // 53/54 pp. 313/334. Include every enabled output for LED_DIS.
        const bool err = (value & 0x4000) != 0;
        const bool wired = (request_.leds.connected & error) != 0;
        if (value == 0xFFFF) d.code = Code::FloatingBus;
        else if ((wired && !err) || (request_.op == Op::LedDisable && err != wired) ||
                 bool(value & 64) != (request_.leds.state != StateLed::Separate))
            d.code = Code::ConfigurationMismatch;
    } else {
        // All three data sheets pp. 5, 7: write reserved bits as zero,
        // but only bits 4:0 have defined read values on 0138/0139.
        led_.overridden = (value & 16) != 0;
        led_.code = static_cast<std::uint8_t>(value & 15);
    }
}

PinResult Controller::PinFunctions::check() noexcept {
    const auto op = request_.op;
    if (running_ || !session_) return refused(op, running_ ? Code::Busy : Code::InvalidRequest);
    running_ = true;
    auto& d = result_.detail;
    const auto& p = owner_.profile_;
    const auto seq = plan(op, p.device == Device::Lan9252, request_.led, request_.leds.state);
    const unsigned end = seq.hostReads + seq.count;
    const bool csrWrite = op == Op::GpoWrite || op == Op::LedOverride;
    if (step_ < seq.hostReads) {
        session_->reserveGroup(seq.count - unsigned(csrWrite), unsigned(csrWrite));
        d = hostRead(step_ ? S::HwCfg : S::PmtCtrl, seq.hostReads-step_-1, seq.hostWrite);
    } else if (step_ < end) {
        const auto f = seq.fields[step_ - seq.hostReads];
        const auto info = detail::fieldRule(p.device,p.pdi,f.reg,0).field;
        detail::CoreRequest field{info.address,f.width};
        if (f.write) field.data = request_.bits;
        const unsigned later = end-step_-1;
        const unsigned writes = csrWrite && later ? 1u : 0u;
        const auto reply = session_->advanceGroup(field, polls_, later-writes, writes,
                                                   result_.lastCommand, seq.hostWrite);
        d = reply.detail;
        result_.lastCommand = reply.lastCommand;
        if (reply.value) observe(f.reg,*reply.value);
        if (f.write && detail::coreIssued(d))
            result_.write = CoreEffect::Possible;
        if (f.write && d.code == Code::Success) result_.write = CoreEffect::Completed;
    } else {
        session_->system_.reserve(0,0);
        const auto reg = op == Op::LedDisable ? S::PmtCtrl : S::HwCfg;
        const auto value = (hostWord_ & ~request_.mask) | request_.bits;
        d = session_->finishHost(op,session_->system_.write(reg,value).detail,true);
        if (d.code == Code::Success) result_.write = CoreEffect::Completed;
        else if (d.open.writePossiblyCommitted) result_.write = CoreEffect::Possible;
    }
    d.operation = op;
    if (d.code == Code::Success) {
        if (++step_ < end + unsigned(seq.hostWrite)) d.code = Code::Pending;
        else if (op == Op::GpioRead) result_.gpio = gpio_;
        else if (op == Op::LedRead) result_.led = led_;
    }
    if (d.code != Code::Pending) {
        if (d.phase != Phase::SystemWrite) session_->releasePad(d);
        session_->~Session();
        session_ = nullptr;
    }
    running_ = false;
    return result_;
}

} // namespace lan925x
