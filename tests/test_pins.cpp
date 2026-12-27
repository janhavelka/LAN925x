#include <LAN925x/Controller.h>
#include "support/IrqModel.h"
#include "support/SpiVectors.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using Op = Operation;
using A = AccessState;
using P = PinPackage;
using I = Indicator;
using Work = Controller::PinFunctions;
using Effect = CoreEffect;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    P package;
    RateCase rate{};
    bool first() const { return device == Device::Lan9252; }
};

constexpr Part parts[]{
    {Device::Lan9252,compat52,P::Qfn64}, {Device::Lan9252,compat52,P::Tqfp64},
    {Device::Lan9253,compat53,P::Qfn64}, {Device::Lan9254,compat54,P::Tqfp80}
};

struct Case {
    Op op;
    I led{};
    bool systemWrite() const { return op == Op::LedDisable || op == Op::LedPolarity; }
    bool write() const { return systemWrite() || op == Op::GpoWrite || op == Op::LedOverride; }
};
constexpr Case cases[]{
    {Op::GpioRead}, {Op::GpoWrite}, {Op::LedRead}, {Op::LedRead,I::Error},
    {Op::LedOverride}, {Op::LedOverride,I::Error}, {Op::LedDisable}, {Op::LedPolarity}
};

struct Rig {
    IrqModel m;
    ParitySetup setup;
    Controller owner;
    Work w{owner};
    GpioRouting gpio;
    LedRouting leds;
    explicit Rig(Part p, Word hz = 0, Byte mode = 0, bool mirror = false)
        : m(p.map),
        setup(m,p.rate,testSpi(p.device,p.map,hz),
              p.first() ? StartupBoard{0x5678,mode,1} : StartupBoard{0x5678,mode,1,0}),
        owner(setup.port,setup.spi,setup.board),
          gpio{p.package,0x8029,0x85,0x84},
          leds{p.package,Byte((mode >= 2 ? 15 : 11) + (p.first() ? 0 : 16))} {
        m.elapsed = 0;
        m.core[0xE04] |= mode;
        m.core[7] = mode >= 2 ? 63 : 31;
        if (mirror) m.core[0x141] |= 1;
        // Two ports share CHIP_MODE0 with 100FD_A. Keep 100FD_B high.
        if (!p.first()) m.core[0xE05] = mode == 0 ? 0x10 : 0x11;
        check(w.startGpio(gpio,deadline,1).detail.code == (mode >= 2 ? C::InvalidRequest : C::NotReady)
              && m.log.empty(), "closed");
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        m.log.clear();
        m.bus.sessions = 0;
        if (p.map.pdi == 0x82) m.hooks.observing = [this] { m.bus.advance(1); };
        m.core[0x152] = 0x85;
        m.core[0x153] = 0x84;
        m.networkGpo(0x5AAA);
        m.core[0xF18] = 8;
        if (!p.first()) m.core[0x143] = 64;
        // The static vector uses PME mapping 010. Leave pin 10 free
        // for WAIT_ACK in the pin profiles and preserve that routing.
        m.power = p.first() ? 0x2803C000u : p.rate.pin() ? 0x2803C04Eu : 0x2803C14Eu;
    }
    PinResult start(Case v, std::uint16_t limit = 1, std::int64_t until = deadline) {
        switch (v.op) {
        case Op::GpioRead: return w.startGpio(gpio,until,limit);
        case Op::GpoWrite: return w.startGpo(gpio,0x8021,0x8001,until,limit);
        case Op::LedRead: return w.startLed(leds,v.led,until,limit);
        case Op::LedOverride: return w.startOverride(leds,v.led,13,until,limit);
        case Op::LedDisable: return w.startDisable(leds,true,until,limit);
        default: return w.startPolarity(leds,9,8,until,limit);
        }
    }
    PinResult finish(PinResult r) {
        check(r.detail.attempts <= 3, "bounded start");
        for (unsigned i = 0; i < 20 && r.detail.code == C::Pending; ++i) {
            check(!r.gpio && !r.led && owner.state() == A::Validating &&
                  w.startGpio(gpio,deadline,1).detail.code == C::Busy, "pending exclusive");
            const auto prior = r.detail.attempts;
            r = w.check();
            check(r.detail.attempts-prior <= 3, "bounded check");
        }
        check(r.detail.code != C::Pending && w.check().detail.code == C::InvalidRequest, "terminal");
        return r;
    }
    PinResult run(Case v, std::uint16_t limit = 1) { return finish(start(v,limit)); }
};

std::vector<Bytes> wire(Part p, Word hz, Case v, unsigned polls) {
    std::vector<Bytes> frames;
    auto read = [&](Byte lo, Byte hi = 3) {
        if (p.rate.configure) frames.push_back(configuredRead(hi,lo));
        else if (hz <= 30000000) frames.push_back({3,hi,lo,0,0,0,Byte(p.first() ? 0 : 255)});
        else if (p.first()) frames.push_back({11,hi,lo,0,0,0,0,0});
        else frames.push_back({11,hi,lo,4,0,0,0,0,0});
    };
    const Byte upper = p.map.pdi == 0x82 ? 0x30 : 0;
    auto csr = [&](unsigned a, Byte width, unsigned data = 0) {
        if (upper) {
            const Byte bytes[]{Byte(data),Byte(data>>8)};
            frames.push_back(directFrame(a,width,data ? bytes : nullptr));
            return;
        }
        read(4);
        if (data) frames.push_back({2,3,0,Byte(data),Byte(data>>8),0,0});
        frames.push_back({2,3,4,Byte(a),Byte(a>>8),width,Byte(data ? 128 : 192)});
        for (unsigned i = 0; i < polls; ++i) read(4);
        if (!data) read(0);
    };
    if (v.op == Op::GpioRead || v.op == Op::GpoWrite) {
        csr(0x152,2);
        csr(0xF10,2);
        if (v.write()) csr(0xF10,2,0xDA8B);
        else csr(0xF18,2);
    } else {
        read(0x84,upper);
        if (!p.first()) {
            if (v.op == Op::LedRead || v.op == Op::LedPolarity) read(0x74,upper);
            csr(0x142,2);
        }
        if (v.op == Op::LedDisable)
            frames.push_back({2,upper,0x84,Byte(p.first() ? 0 : 0x4E),Byte(p.first() || p.rate.pin() ? 0xC0 : 0xC1),0,0x2C});
        else if (v.op == Op::LedPolarity) frames.push_back({2,upper,0x74,12,0,0,5});
        else csr(v.led == I::Run ? 0x138 : 0x139,1,v.write() ? 29 : 0);
    }
    return frames;
}

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding && !o.miiClaimUnresolved &&
           !o.miiCommandOutstanding && o.csrCommandOutstanding == outstanding &&
           o.writePossiblyCommitted == write && o.busNotReleased == cs;
}

void transcript(Part p, Case v, Word hz) {
    Rig rig(p,hz);
    auto& m = rig.m;
    m.busyReads = 1;
    const auto r = rig.run(v,2);
    const auto& d = r.detail;
    const auto frames = wire(p,hz,v,2);
    check(d.operation == v.op && d.code == C::Success && d.attempts == frames.size() &&
          m.bus.sessions == frames.size() && m.log.size() == frames.size() && flags(d.open) &&
          r.write == (v.write() ? Effect::Completed : Effect::None), "maximum count and effect");
    std::size_t n{}, bytes{};
    for (const auto& frame : frames) {
        if (n >= m.log.size()) break;
        const auto& s = m.log[n++];
        bytes += frame.size();
        check(s.requested == frame && s.miso.size() == frame.size() && s.clocked == frame.size() &&
              s.reported.received == frame.size() && s.released && s.deadline == deadline &&
              s.error == Error::None, "exact MOSI, CS and RX");
    }
    check(d.sent == bytes && d.received == bytes, "aggregate counts");
    if (v.op == Op::GpioRead)
        check(r.gpio && r.gpio->outputs == 0xC033 && r.gpio->openDrain == 0xC030 &&
              r.gpio->gpi == 8 && r.gpio->gpo == 0x5AAA, "direction, driver and register data");
    if (v.op == Op::GpoWrite) check(m.core[0xF10] == 0x8B && m.core[0xF11] == 0xDA, "sparse merge");
    if (v.op == Op::LedRead)
        check(r.led && !r.led->disabled && !r.led->overridden && !r.led->code &&
              (p.first() ? !r.led->activeHigh : r.led->activeHigh == 4), "automatic indication");
    if (v.op == Op::LedOverride) check(m.core[v.led == I::Run ? 0x138 : 0x139] == 29, "override");
    if (v.op == Op::LedDisable)
        check(m.power == (p.first() ? 0x2C03C000u : p.rate.pin() ? 0x2C03C04Eu : 0x2C03C14Eu), "preserve PME and W1C");
    if (v.op == Op::LedPolarity) check(m.polarity == 12, "preserve PHY and other LED fields");
}

void faults(Part p, Case v) {
    const bool direct = p.map.pdi == 0x82;
    const auto frames = wire(p,direct ? 12000000u : 40000000u,v,1);
    const auto count = frames.size();
    for (std::size_t n = 1; n <= count; ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = frames[n-1].size()-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        const auto r = rig.run(v);
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const auto& frame = frames[n-1];
        const bool launch = frame[0] == 2 && frame[1] == 3 && frame[2] == 4 && k;
        const bool poll = n > 1 && frames[n-2][0] == 2 && frames[n-2][1] == 3 && frames[n-2][2] == 4;
        const bool csrWrite = v.write() && !v.systemWrite();
        const bool possible = direct ? v.write() && n == count && k :
                              (csrWrite && ((n+1 == count && k) || n == count)) ||
                              (v.systemWrite() && n == count && k);
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.gpio && !r.led &&
              r.write == (possible ? Effect::Possible : Effect::None) && m.bus.sessions == n - (k ? 0u : 1u) &&
              flags(d.open,launch || poll,possible || (frame[0] == 2 && k),k >= 5) &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3), "fault and obligations");
        if (n == 1 && !k) {
            check(rig.owner.state() == A::Ready, "first CS refused");
            continue;
        }
        check(rig.owner.state() == (k == 4 ? A::Closed : A::Uncertain) &&
              rig.run(v).detail.code == C::NotReady && m.log.size() == n, "no replay");
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
        }
        check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success,
              "revalidation after bus and engine recovery");
        if (k == 4) continue;
        // CS rise can commit the first GPO byte even on a short return.
        const bool accepted = direct ? n == count && (k >= 2 || (k == 1 && v.op == Op::GpoWrite)) :
                              csrWrite ? n == count || (n+1 == count && k >= 2) : n == count && k >= 2;
        if (v.op == Op::GpoWrite) check(m.core[0xF10] == (accepted ? 0x8B : 0xAA), "GPO delivery");
        if (v.op == Op::LedOverride)
            check(m.core[v.led == I::Run ? 0x138 : 0x139] == (accepted ? 29 : 0), "LED delivery");
        if (v.op == Op::LedDisable) check(bool(m.power & 0x04000000u) == accepted, "PMT delivery");
        if (v.op == Op::LedPolarity) check(m.polarity == (accepted ? 12 : 4), "polarity delivery");
    }
}

void routing(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    auto& w = rig.w;
    auto g = rig.gpio;
    auto l = rig.leds;
    g.package = l.package = p.device == Device::Lan9254 ? P::Qfn64 : P::Tqfp80;
    check(w.startGpio(g,deadline,1).detail.code == C::InvalidRequest &&
          w.startDisable(l,true,deadline,1).detail.code == C::InvalidRequest, "wrong package");
    g = rig.gpio;
    l = rig.leds;
    l.connected &= 11;
    check(w.startOverride(l,I::Error,1,deadline,1).detail.code == C::InvalidRequest &&
          w.startPolarity(l,16,16,deadline,1).detail.code == C::InvalidRequest,
          "52 reserved or grounded ERR");
    check(w.startGpio({},deadline,1).detail.code == C::InvalidRequest &&
          w.startDisable({},false,deadline,1).detail.code == C::InvalidRequest &&
          w.startGpo(g,2,2,deadline,1).detail.code == C::InvalidRequest &&
          w.startGpo(g,8,8,deadline,1).detail.code == C::InvalidRequest &&
          w.startGpo(g,1,2,deadline,1).detail.code == C::InvalidRequest &&
          w.startGpo(g,65536,0,deadline,1).detail.code == C::InvalidRequest &&
          w.startGpo(g,0,0,deadline,1).detail.code == C::InvalidRequest &&
          w.startOverride(l,I::Run,16,deadline,1).detail.code == C::InvalidRequest &&
          w.startPolarity(l,4,4,deadline,1).detail.code == C::InvalidRequest &&
          w.startGpio(g,deadline,0).detail.code == C::InvalidRequest, "mask and mode guards");
    if (p.first()) {
        l.connected |= 16;
        check(w.startLed(l,I::Error,deadline,1).detail.code == C::InvalidRequest &&
              w.startOverride(l,I::Error,15,deadline,1).detail.code == C::InvalidRequest &&
              w.startPolarity(rig.leds,1,1,deadline,1).detail.code == C::InvalidRequest, "52 exclusions");
    }
    check(m.log.empty(), "silent refusals");
    for (unsigned a : {0x152u,0x153u}) {
        m.core[a] ^= 0x80;
        auto r = rig.run({Op::GpoWrite});
        check(r.detail.code == C::ConfigurationMismatch && r.detail.attempts == 4 &&
              r.write == Effect::None && !m.log.back().staged && rig.owner.state() == A::Ready, "pair mismatch");
        m.core[a] ^= 0x80;
    }
    if (!p.first()) {
        check(rig.finish(w.startDisable(l,false,deadline,1)).detail.code == C::ConfigurationMismatch,
              "no global enable with grounded active ERR");
        m.core[0x143] = 0;
        check(rig.run({Op::LedOverride,I::Error}).detail.code == C::ConfigurationMismatch &&
              rig.run({Op::LedPolarity}).detail.code == C::ConfigurationMismatch, "EEPROM disables ERR");
        m.core[0x143] = 64;
        m.power = 128;
        check(rig.run({Op::LedOverride,I::Error}).detail.code == C::ConfigurationMismatch &&
              rig.run({Op::LedDisable}).detail.code == C::ConfigurationMismatch, "PME takes pin 9");
        m.power = 0;
        m.core[0x142] = 64;
        check(rig.run({Op::LedOverride}).detail.code == C::ConfigurationMismatch, "unexpected STATE_RUN");
        rig.leds.state = StateLed::MatchingPolarity;
    }
    for (const auto& s : m.log) check(!s.staged && !s.coreWrite && !(s.requested[0] == 2 &&
                                       !s.requested[1]), "no target write during guard");
    check(rig.run({Op::LedDisable}).detail.code == C::Success &&
          rig.run({Op::LedOverride}).detail.code == C::ConfigurationMismatch, "disabled indications");
    const auto off = rig.run({Op::LedRead}).led;
    check(off && off->disabled, "LED_DIS readback");
    check(rig.finish(w.startDisable(rig.leds,false,deadline,1)).detail.code == C::Success &&
          !(m.power & 0x04000000u), "restore LED outputs");
}

void twoPortStraps(Part p) {
    Rig rig(p,40000000,1);
    check(rig.run({Op::GpoWrite}).write == Effect::Completed, "mode 01 retains GPIO");
    check(rig.run({Op::LedPolarity}).write == Effect::Completed &&
          rig.m.log.back().requested == Bytes{2,0,0x74,12,0,128,7}, "mode 01 preserves both PHY disables");
}

void coupled(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    m.core[0x142] = 64;
    rig.leds.state = StateLed::MatchingPolarity;
    auto set = [&](Word mask, Word bits) {
        return rig.finish(rig.w.startPolarity(rig.leds,mask,bits,deadline,1));
    };
    auto r = set(8,8);
    check(r.detail.code == C::ConfigurationMismatch && r.write == Effect::None &&
          m.polarity == 4 && m.log.size() == 2, "bi-color split refused");
    check(set(24,24).write == Effect::Completed && m.polarity == 28, "matched drivers");
    rig.leds.state = StateLed::OneInverter;
    check(rig.run({Op::LedOverride}).detail.code == C::ConfigurationMismatch &&
          set(16,0).write == Effect::Completed && m.polarity == 12 &&
          rig.run({Op::LedOverride}).write == Effect::Completed, "inverted driver");
    rig.leds.state = StateLed::IndependentDrivers;
    check(set(8,0).write == Effect::Completed && m.polarity == 4, "four-pin bi-color");
}

void limits(Part p) {
    Rig a(p);
    a.m.power |= 0x00200000;
    auto r = a.run({Op::LedDisable});
    check(r.detail.code == C::NotReady && a.owner.state() == A::Closed &&
          r.detail.attempts == 1 && r.write == Effect::None, "ECAT_DIS");
    Rig b(p);
    b.m.busyReads = 1;
    r = b.run({Op::GpoWrite});
    check(r.detail.code == C::NotReady && flags(r.detail.open,true) &&
          b.owner.state() == A::Uncertain && r.detail.attempts == 3, "one poll limit");
    Rig c(p);
    c.m.fault(1).corruptReply = 0xFFFFFFFFu;
    r = c.run({Op::LedOverride});
    check(r.detail.code == C::FloatingBus && r.detail.attempts == 1, "all high PMT");
    if (p.first()) return;
    Rig d(p);
    // At 40 MHz, 18 bytes take 4 us rounded up. Another 41 require 9 us.
    // With only 9 us to the exclusive deadline, even CSR idle must wait.
    r = d.start({Op::LedPolarity},1,d.m.bus.nowUs+13);
    r = d.w.check();
    d.m.bus.nowUs += 4;
    r = d.w.check();
    check(r.detail.code == C::Deadline && d.m.log.size() == 2 && r.detail.sent == 18 &&
          r.write == Effect::None && flags(r.detail.open), "reserve final system write");
    Rig e(p);
    r = e.start({Op::LedPolarity},1,e.m.bus.nowUs+12);
    check(r.detail.code == C::Deadline && e.m.log.empty(), "whole operation admission");
}

void publication(Part p) {
    for (bool reset : {false,true}) {
        Rig a(p);
        auto& m = a.m;
        unsigned seen{};
        m.hooks.observing = [&] {
            if (m.log.empty() || m.log.back().requested[0] != 2 ||
                m.log.back().requested[2] != 0x84 || ++seen != 2) return;
            check(a.w.check().detail.code == C::Busy && a.owner.readTimer(deadline).detail.code == C::Busy,
                  "publication reentry");
            if (reset) ++m.generation;
            else m.bus.nowUs = deadline;
        };
        const auto r = a.run({Op::LedDisable});
        check(seen == 2 && r.detail.code == (reset ? C::Invalidated : C::Deadline) &&
              r.write == Effect::Possible && flags(r.detail.open,false,true) &&
              (m.power & 0x04000000u) && a.owner.state() == (reset ? A::Closed : A::Uncertain),
              "host write committed before publication failure");
    }
}

void indications(Part p) {
    Rig a(p,40000000,0,true);
    check(a.run({Op::LedOverride}).write == Effect::Completed && a.m.requestAl(5) &&
          a.m.core[0x130] == 5, "invalid mirrored state retained for diagnostics");
    const auto prior = a.run({Op::LedRead}).led;
    check(prior && prior->overridden && prior->code == 13, "invalid state keeps RUN override");
    check(a.m.requestAl(3), "valid mirrored bootstrap");
    const auto boot = a.run({Op::LedRead}).led;
    check(boot && !boot->overridden && boot->code == 14, "valid state restores automatic RUN");

    for (I led : {I::Run,I::Error}) {
        if (led == I::Error && p.first()) continue;
        Rig b(p);
        check(b.run({Op::LedOverride,led}).write == Effect::Completed, "set blink");
        const Case read{Op::LedRead,led};
        const auto count = wire(p,40000000,read,1).size();
        // Reserved read bits are unspecified, including when the override is active.
        b.m.fault(b.m.log.size()+count).corruptReply = 0xBD;
        const auto r = b.run(read);
        check(r.detail.code == C::Success && r.led && r.led->overridden && r.led->code == 13,
              "reserved LED bits do not change the indication");
    }
}

void changes(Part p) {
    Rig a(p), b(p);
    for (I led : {I::Run,I::Error}) {
        if (led == I::Error && p.first()) continue;
        for (unsigned code = 0; code < 16; ++code) {
            const auto w = a.finish(a.w.startOverride(a.leds,led,code,deadline,1));
            const auto s = a.run({Op::LedRead,led}).led;
            check(w.write == Effect::Completed && s && s->overridden && s->code == code, "all codes");
        }
        if (led == I::Run) {
            check(a.owner.writeAlStatus(1,0,deadline,1).detail.code == C::Success, "same AL state");
            const auto prior = a.run({Op::LedRead}).led;
            check(prior && prior->overridden, "unchanged AL");
            check(a.owner.writeAlStatus(4,0,deadline,1).detail.code == C::Success, "AL change");
        } else a.m.newError(2);
        const auto s = a.run({Op::LedRead,led}).led;
        check(s && !s->overridden && s->code == (led == I::Run ? 1 : 2), "automatic cancellation");
        check(a.run({Op::LedOverride,led}).write == Effect::Completed &&
              a.finish(a.w.startOverride(a.leds,led,{},deadline,1)).write == Effect::Completed,
              "explicit release");
        const auto restored = a.run({Op::LedRead,led}).led;
        check(restored && s && !restored->overridden && restored->code == s->code, "automatic readback");
    }
    a.m.log.clear();
    auto r = a.start({Op::GpoWrite});
    for (unsigned i = 0; i < 3; ++i) r = a.w.check();
    const auto sample = [](Rig& rig, unsigned expected) {
        const auto gpio = rig.run({Op::GpioRead}).gpio;
        return gpio && gpio->gpo == expected;
    };
    check(a.m.log.size() == 8 && r.detail.code == C::Pending && sample(b,0x5AAA),
          "second controller independent");
    // ECAT violates exclusion between DATA read and write. The stale word wins.
    a.m.networkGpo(0);
    r = a.w.check();
    r = a.w.check();
    check(r.write == Effect::Completed && sample(a,0xDA8B), "lost ECAT update");
    a.m.networkGpo(7);
    check(sample(a,7) && sample(b,0x5AAA), "peer wins later");
}

void threePorts(Part p) {
    for (Byte mode : {Byte{2},Byte{3}}) {
        Rig a(p,40000000,mode);
        check(a.run({Op::GpoWrite}).detail.code == C::InvalidRequest &&
              a.run({Op::GpioRead}).detail.code == C::InvalidRequest && a.m.log.empty(), "MII owns bank");
        a.m.networkGpo(0x1234);
        using E = EscRegister;
        check(a.owner.readField(E::GeneralPurposeOutput,deadline,1).value == 0x1234 &&
              a.owner.readField(E::GeneralPurposeInput,deadline,1).value == 0, "latch without pins");
        a.m.core[0xF00] = 73;
        a.m.core[0xF03] = 2;
        check(a.owner.readField(E::DigitalOutputData,deadline,1).value ==
              (p.device == Device::Lan9254 ? 0x02000049u : 73u), "passive digital output");
        if (!p.first()) check(a.finish(a.w.startPolarity(a.leds,4,0,deadline,1)).write ==
                              Effect::Completed && a.m.polarity == 0, "third link LED");
    }
}

} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (Part p : {Part{Device::Lan9253,direct53,P::Qfn64},Part{Device::Lan9254,direct54,P::Tqfp80}}) {
        eachRate(p,[](Part q) {
            for (auto v : cases) transcript(q,v,q.rate.hz);
        });
        for (auto v : cases) {
            for (Word hz : {10000000u,12000000u}) transcript(p,v,hz);
            faults(p,v);
        }
    }
#endif
    for (auto p : parts) {
        for (auto v : cases) {
            if (p.first() && (v.led == I::Error || v.op == Op::LedPolarity)) continue;
            for (Word hz : {20000000u,30000000u,30000001u,40000000u,80000000u}) transcript(p,v,hz);
            faults(p,v);
        }
        routing(p);
        if (!p.first()) {
            twoPortStraps(p);
            coupled(p);
        }
        limits(p);
        publication(p);
        indications(p);
        changes(p);
        threePorts(p);
    }
    return failures ? 1 : 0;
}
