#include <LAN925x/Controller.h>
#include "support/IrqModel.h"
#include "support/SpiVectors.h"

#include <cstdio>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using A = AccessState;
using Op = Operation;
using Pin = IrqPin;
constexpr std::int64_t deadline = 100000;
unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    LaneCase lanes{};
    bool modern() const { return map.part != 0x9252; }
};

struct Rig {
    IrqModel chip;
    ParitySetup setup;
    Controller owner;
#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
    Controller::IrqClockTest clock{owner};
#endif
    explicit Rig(Part p, Word hz = 0, bool samples = true)
        : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz),
              {0x5678,0,1,p.modern() ? std::optional<Byte>(samples ? 4 : 0) : std::nullopt}),
        owner(setup.bind(chip,p.lanes)) {
        check(owner.readIrq(deadline).detail.code == C::NotReady &&
              owner.clearIrq(irq::ready, deadline).code == C::NotReady && chip.log.empty(), "closed");
        chip.interruptOutput = p.modern() && samples;
        chip.core[0x150] = Byte((chip.interruptOutput ? 4 : 0) | chip.loadedWaitPin);
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (p.lanes.sqi()) check(owner.setSqi(true,deadline).code == C::Success,"enter SQI");
#endif
        chip.log.clear();
        chip.bus.sessions = 0;
    }
};

bool flags(const OpenConditions& o, bool write = false, bool release = false) {
    return o.writePossiblyCommitted == write && o.busNotReleased == release &&
           !o.csrCommandOutstanding && !o.fifoEngineActive &&
           !o.bufferPossiblyOpened && !o.transferNotRetired;
}

void causes(Part p) {
    Rig rig(p);
    auto& c = rig.owner;
    auto& chip = rig.chip;
    unsigned observations{};
    chip.hooks.observing = [&] { ++observations; };
    for (auto pin : {Pin::Disabled, Pin::IsolatedClock, static_cast<Pin>(255)})
        check(c.configureIrq(pin,true,5,false,deadline).code == C::InvalidRequest, "no pad");
    check(c.clearIrq(0,deadline).code == C::InvalidRequest, "empty clear");
    for (unsigned i = 0; i < 32; ++i) {
        const Word bit = Word{1} << i;
        if (i != 31 && i != 30 && i != 19 && i != 17)
            check(c.clearIrq(bit | 0x40000000u,deadline).code == C::InvalidRequest, "illegal W1C");
        if (i != 30 && i != 27 && i != 26 && i != 19 && i != 17 && i != 0)
            check(c.setIrqSources(bit | 1,deadline).code == C::InvalidRequest, "illegal enable");
    }
    check(!observations && chip.log.empty(), "bad masks and wiring entirely silent");
    chip.hooks.observing = {};
    chip.setPhy(0x0C000000);
    chip.latched |= 0xA0000;
    check(chip.requestAl(8), "AL Control under default mask");
    check(c.setIrqSources(irq::etherCat | irq::phyB,deadline).code == C::Success &&
          chip.enabled == 0x08000001 && !chip.config, "two enabled without pin configuration");
    auto r = c.readIrq(deadline);
    check(r.snapshot && r.snapshot->status == 0x4C0A0001 && r.snapshot->pending() == 0x08000001 &&
          r.snapshot->internalIrq() && !chip.asserted(), "masked events and disabled pin");
    check(c.clearIrq(irq::ready,deadline).code == C::Success && chip.status() == 0x0C0A0001 &&
          chip.log.back().requested == Bytes{2,Byte(p.map.pdi == 0x82 ? 0x30 : 0),88,0,0,0,64}, "only READY");
    chip.setPhy(0);
    check(c.consumeAlControl(deadline,1).control == 8 && chip.status() == 0xA0000,
          "PHY and AL owners released levels");

    for (Word power : {0x14000u,0x28000u,0x3C000u}) {
        chip.power = power;
        const auto count = chip.log.size();
        const auto d = c.clearIrq(irq::power | irq::timer,deadline);
        check(d.code == C::Busy && flags(d.open) && d.offset == (p.map.pdi == 0x82 ? 0x3084 : 0x84) && chip.log.size() == count + 1 &&
              chip.status() == 0xA0000 && c.state() == A::Ready, "PMT guard protects whole mask");
    }
    chip.power = 0x18000; // A latched, only B enabled.
    check(c.clearIrq(irq::power | irq::timer,deadline).code == C::Success && !chip.status(),
          "masked PMT source does not block clear");
    chip.hooks.selected = [&] {
        if (chip.log.back().requested[0] == 2) chip.power = 0x28000;
    };
    check(c.clearIrq(irq::power,deadline).code == C::Success && chip.status() == 0x20000,
          "PME arriving after guard survives");
    chip.hooks.selected = {};
    chip.power = 0;
    check(c.clearIrq(irq::power,deadline).code == C::Success, "source resolved");

    check(c.setSoftwareIrq(true,deadline).code == C::Success && chip.enabled == 0x88000001 &&
          chip.status() == 0x80000000 && chip.edges == 1, "software edge preserves enables");
    check(c.clearIrq(irq::software,deadline).code == C::Success && !chip.status() &&
          c.setIrqSources(irq::sources,deadline).code == C::Success && chip.enabled == 0xCC0A0001 &&
          c.setSoftwareIrq(true,deadline).code == C::Busy && chip.edges == 1 && !chip.status(),
          "no implicit edge or acknowledgement");
    check(c.setSoftwareIrq(false,deadline).code == C::Success && chip.enabled == 0x4C0A0001 &&
          c.setSoftwareIrq(true,deadline).code == C::Success && chip.edges == 2, "explicit second edge");
    check(c.setIrqSources(0,deadline).code == C::Success && chip.enabled == 0x80000000 &&
          c.setSoftwareIrq(false,deadline).code == C::Success && chip.status() == 0x80000000,
          "masking does not acknowledge");
    const auto next = chip.log.size() + 1;
    chip.fault(next + 1).corruptReply = 0x30040003;
    chip.fault(next + 2).corruptReply = 0x30040003;
    r = c.readIrq(deadline);
    check(r.snapshot && r.snapshot->status == 0x30040003 && r.snapshot->enabled == 0x30040003 &&
          r.snapshot->pending() == 1, "preserve raw reserved bits without interpreting them");
}

void intervals(Part p) {
    Rig r(p);
    auto& m = r.chip;
    auto& c = r.owner;
    m.elapsed = 0;
    check(c.setIrqSources(irq::sources,deadline).code == C::Success &&
          c.configureIrq(Pin::OpenDrainLow,true,7,false,deadline).code == C::Success &&
          m.config == 0x07000100 && m.asserted(), "active low");
    check(c.clearIrq(irq::ready,deadline).code == C::Success && m.active(), "fall starts interval");
    m.latched = 0x80000;
    m.bus.advance(69);
    const auto irqState = c.readIrq(deadline);
    check(irqState.snapshot && irqState.snapshot->config == 0x07003100 &&
          irqState.snapshot->intervalUs() == 70 && irqState.snapshot->internalIrq() &&
          irqState.snapshot->intervalActive() && !m.asserted(), "timer held despite pending");
    m.latched |= 0x20000;
    check(m.asserted(), "PME bypass");
    check(c.clearIrq(irq::power,deadline).code == C::Success && !m.asserted(), "still held");
    m.bus.advance(69);
    check(m.active() && !m.asserted(), "PME deassertion started another interval");
    m.bus.advance(1);
    check(m.asserted(), "timer drives after interval");
    check(c.configureIrq(Pin::PushPullLow,true,2,true,deadline).code == C::Success &&
          m.active(), "begin interval while asserted");
    m.bus.advance(19);
    check(c.configureIrq(Pin::PushPullLow,true,255,true,deadline).code == C::Success &&
          m.config == 0xFF000101 && m.restarts == 2 && !m.asserted(), "restart and push-pull");
    m.bus.advance(2549);
    check(m.active() && !m.asserted() &&
          c.configureIrq(Pin::PushPullHigh,true,0,false,deadline).code == C::Success &&
          m.asserted() && !m.active() && m.config == 0x111, "zero releases pending");
    check(c.configureIrq(Pin::PushPullHigh,false,0,false,deadline).code == C::Success &&
          !m.asserted() && m.config == 17, "gate");
}

void reflectedInterval(Part p) {
    Rig r(p);
    auto& m = r.chip;
    auto& c = r.owner;
    m.elapsed = 0;
    m.setPhy(0x04000000);
    check(c.setIrqSources(irq::etherCat | irq::phyA | irq::timer,deadline).code == C::Success &&
          c.configureIrq(Pin::OpenDrainLow,true,1,false,deadline).code == C::Success &&
          m.asserted() && m.requestAl(8), "two reflected sources");
    m.setPhy(0);
    check(m.asserted() && !m.active() && c.consumeAlControl(deadline,1).control == 8 &&
          !m.asserted() && m.active(), "consuming the last AL event starts the interval");
    m.setPhy(0x04000000);
    m.bus.advance(10);
    check(m.asserted(), "reflected PHY at expiry");
    m.setPhy(0);
    m.latched |= 0x80000;
    m.bus.advance(9);
    const auto sample = c.readIrq(deadline);
    check(sample.snapshot && sample.snapshot->pending() == 0x80000 &&
          sample.snapshot->intervalActive() && !m.asserted(), "PHY release delays timer IRQ");
    m.bus.advance(1);
    check(m.asserted(), "timer IRQ after PHY interval");
}

using Frames = std::vector<Bytes>;
Frames wire(Part p, Word hz, Op op) {
    const Byte hi = p.map.pdi == 0x82 ? 0x30 : 0;
    const auto read = [&](Byte lo) {
        if (p.rate.configure) return configuredRead(hi,lo);
        if (hz <= 30000000) return Bytes{3,hi,lo,0,0,0,Byte(p.modern() ? 255 : 0)};
        return p.modern() ? Bytes{11,0,lo,4,0,0,0,0,0} : Bytes{11,0,lo,0,0,0,0,0};
    };
    if (op == Op::IrqRead) return {read(84),read(92),read(88)};
    if (op == Op::IrqConfigure) return {{2,hi,84,17,65,0,5}};
    if (op == Op::IrqSources) return {read(92),{2,hi,92,1,0,10,76}};
    if (op == Op::SoftwareIrq) return {read(92),{2,hi,92,0,0,0,192}};
    if (op == Op::IrqClear) return {read(132),{2,hi,88,0,0,2,64}};
    if (op == Op::IrqClockStart) return {read(84),{2,hi,84,19,1,0,7}};
    return {{2,hi,84,16,1,0,7}};
}

void prepare(Rig& r, Op op) {
    r.chip.enabled = 0x40000000;
    r.chip.config = 0x07000110; // ignored polarity still needs restoration
    r.chip.restart();
#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
    if (op == Op::IrqClockRestore) {
        check(r.clock.start(Pin::IsolatedClock,deadline).code == C::Success &&
              r.clock.previousConfig() == 0x07000110 && r.chip.config == 0x07000113, "clock entry");
        r.chip.log.clear();
        r.chip.bus.sessions = 0;
    }
#else
    (void)op;
#endif
}

OperationResult run(Rig& r, Op op, std::int64_t until = deadline) {
    auto& c = r.owner;
    if (op == Op::IrqRead) {
        const auto result = c.readIrq(until);
        check(bool(result.snapshot) == (result.detail.code == C::Success), "atomic publication");
        return result.detail;
    }
    if (op == Op::IrqConfigure) return c.configureIrq(Pin::PushPullHigh,true,5,true,until);
    if (op == Op::IrqSources) return c.setIrqSources(irq::sources,until);
    if (op == Op::SoftwareIrq) return c.setSoftwareIrq(true,until);
    if (op == Op::IrqClear) return c.clearIrq(irq::power | irq::ready,until);
#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
    if (op == Op::IrqClockStart) return r.clock.start(Pin::IsolatedClock,until);
    if (op == Op::IrqClockRestore) return r.clock.restore(Pin::IsolatedClock,until);
#endif
    return {};
}

bool effect(const Rig& r, Op op) {
    const auto& m = r.chip;
    if (op == Op::IrqConfigure) return m.config == 0x05000111 && m.restarts == 1;
    if (op == Op::IrqSources) return m.enabled == 0x4C0A0001 && !m.edges;
    if (op == Op::SoftwareIrq) return m.enabled == 0xC0000000 && m.edges == 1 && m.status() == 0xC0000000;
    if (op == Op::IrqClear) return !m.status();
    if (op == Op::IrqClockStart) return m.config == 0x07000113 && !m.restarts;
    if (op == Op::IrqClockRestore) return m.config == 0x07000110 && !m.restarts;
    return m.status() == 0x40000000 && m.config == 0x07000110;
}

void exchanges(Part p, Word hz, Op op) {
    const auto frames = wire(p,hz,op);
    Word bytes{};
    for (const auto& frame : frames) bytes += static_cast<Word>(frame.size());
    Rig r(p,hz);
    prepare(r,op);
    auto& m = r.chip;
    m.elapsed = 0;
    const auto budget = (bytes * 8000000 + hz - 1) / hz;
    check(run(r,op,m.bus.nowUs + budget).code == C::Deadline && m.log.empty(), "reserve all clocks");
    m.hooks.selected = [&] {
        check(r.owner.clearIrq(irq::ready,deadline).code == C::Busy && r.owner.state() == A::Validating,
              "no reentry");
    };
    const auto d = run(r,op);
    check(d.operation == op && d.code == C::Success && d.attempts == frames.size() &&
          d.sent == bytes && d.received == bytes && flags(d.open) && m.bus.sessions == frames.size() &&
          m.log.size() == frames.size() && effect(r,op), "bounded operation and device effect");
    for (std::size_t i = 0; i < frames.size() && i < m.log.size(); ++i) {
        const auto& f = m.log[i];
        check(f.requested == frames[i] && f.miso.size() == frames[i].size() && f.released &&
              f.deadline == deadline && f.error == Error::None, "exact MOSI RX CS");
    }

    enum FaultKind { Refusal, Short, Lost, Late, Reset, Release, Combined, Floating };
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const auto n = frames[i].size();
        const bool write = frames[i][0] == 2;
        for (auto fault : {Refusal, Short, Lost, Late, Reset, Release, Combined, Floating}) {
            if (write && fault == Floating) continue;
            Rig bad(p,hz);
            prepare(bad,op);
            auto& chip = bad.chip;
            auto& f = chip.fault(i + 1);
            C code{};
            switch (fault) {
            case Refusal: f.refuse = true; code = C::TransferError; break;
            case Short: f.stopAfter = n-1; code = C::LengthMismatch; break;
            case Lost: f.loseAfter = 0; code = C::LengthMismatch; break;
            case Late: f.lateAfter = n; code = C::Deadline; break;
            case Reset: f.resetAfter = n; code = C::Invalidated; break;
            case Release: f.releaseAfter = n; code = C::CleanupError; break;
            case Combined:
                f.releaseAfter = f.lateAfter = n;
                f.report = SpiTransfer{0,0,-5,-6,ClockActivity::Unknown};
                code = C::TransferError;
                break;
            case Floating: f.corruptReply = 0xFFFFFFFFu; code = C::FloatingBus; break;
            }
            const auto result = run(bad,op);
            const bool refused = fault == Refusal;
            const bool held = fault == Release || fault == Combined;
            const auto expected = fault == Reset ? A::Closed : refused && !i ? A::Ready : A::Uncertain;
            check(result.code == code && result.operation == op && result.offset == 256u*frames[i][1]+frames[i][2] &&
                  result.phase == (write ? OperationPhase::SystemWrite : OperationPhase::SystemRead) &&
                  result.attempts == i+1 && chip.log.size() == i+1 && chip.bus.sessions == (refused ? i : i + 1) &&
                  result.nativeError == (refused ? -9 : fault == Combined ? -5 : 0) &&
                  result.cleanupError == (held ? -6 : 0) &&
                  result.attempt.lateReturn() == (fault == Late || fault == Combined) &&
                  result.attempt.generationChanged == (fault == Reset) &&
                  flags(result.open,write && !refused,held) && bad.owner.state() == expected,
                  "fault location, independent obligations and access state");
            if (write && fault == Short)
                check(chip.log.back().systemWriteUncertain == (p.map.pdi == 0x82),
                      "direct partial system write risks corruption");
            if (write && fault != Reset)
                check(effect(bad,op) == (!refused && fault != Short), "uncertain outcome versus chip");
#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
            if (op == Op::IrqClockStart || op == Op::IrqClockRestore) {
                const bool saved = op == Op::IrqClockRestore || (write && !refused);
                check(bad.clock.previousConfig() == (saved ? std::optional<Word>(0x07000110) : std::nullopt),
                      "preserve settings on uncertain entry and every failed restoration");
            }
#endif
            if (held) chip.release();
            if (expected != A::Ready)
                check(bad.owner.readIrq(deadline).detail.code == C::NotReady && chip.log.size() == i+1,
                      "no automatic replay or access without revalidation");
        }
    }
    if (frames.size() == 2) {
        for (bool reset : {false,true}) {
            Rig guard(p,hz);
            prepare(guard,op);
            unsigned samples{};
            guard.chip.hooks.observing = [&] {
                if (++samples != 4) return; // Write admission, after a good guard read.
                if (reset) ++guard.chip.generation;
                else guard.chip.bus.nowUs = deadline;
            };
            const auto stopped = run(guard,op);
            check(stopped.code == (reset ? C::Invalidated : C::Deadline) &&
                  stopped.phase == OperationPhase::SystemWrite && stopped.offset == 256u*frames[1][1]+frames[1][2] &&
                  !stopped.attempt.requested && stopped.attempts == 1 && flags(stopped.open) &&
                  guard.chip.bus.sessions == 1 && guard.chip.log.size() == 1 &&
                  guard.owner.state() == (reset ? A::Closed : A::Uncertain),
                  "guard does not authorize a write past reset or deadline");
#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
            check(!guard.clock.previousConfig(), "unstarted clock write saves no settings");
#endif
        }
    }
    Rig late(p,hz);
    prepare(late,op);
    unsigned observations{};
    late.chip.hooks.observing = [&] {
        if (++observations == 2 * frames.size() + 2) late.chip.bus.nowUs = deadline;
    };
    const auto after = run(late,op);
    check(after.code == C::Deadline && after.attempt.deadlineAfterReturn &&
          flags(after.open,op != Op::IrqRead) && late.owner.state() == A::Uncertain,
          "late publication after success");
}

void samples(Part p, Word hz, bool enabled) {
    Rig r(p,hz,enabled);
    auto& m = r.chip;
    m.core[0x204] = m.core[0x205] = 0; // AL samples present but masked at the host.
    m.hooks.selected = [&] {
        // Only the final command samples these bytes. Neither earlier
        // status indication is present in the subsequent payload.
        const bool last = m.log.back().requested[2] == 0x58;
        m.core[0x220] = last ? 0x53 : 0xAA;
        m.core[0x221] = last ? 0x59 : 0xBB;
        m.dummyStatus = last ? 0x81 : 0xCC;
    };
    const auto result = r.owner.readIrq(deadline);
    const bool address = p.modern() && enabled && p.lanes.serialAddress();
    const bool dummy = address && (hz > 30000000 || p.rate.configure || p.lanes.active());
    check(result.snapshot && result.snapshot->status == 0x40000000 && !result.snapshot->pending() &&
          result.snapshot->earlyAlEvents == (address ? std::optional<Word>(0x5953) : std::nullopt) &&
          result.snapshot->earlyStatus == (dummy ? std::optional<Byte>(0x81) : std::nullopt),
          "early SPI samples cannot replace status");
    m.hooks.selected = {};
    m.core[0x220] = m.core[0x221] = m.dummyStatus = 0;
    const auto zero = r.owner.readIrq(deadline);
    check(zero.snapshot && zero.snapshot->earlyAlEvents == (address ? std::optional<Word>(0) : std::nullopt) &&
          zero.snapshot->earlyStatus == (dummy ? std::optional<Byte>(0) : std::nullopt),
          "a sampled zero differs from absent data");
}

void lostReadiness(Part p, Word hz) {
    for (Word power : {0u,0x14000u,0x28000u}) {
        Rig r(p,hz);
        auto& m = r.chip;
        m.power = power;
        m.readyLowReads = 1;
        const auto d = run(r,Op::IrqClear);
        const auto guard = wire(p,hz,Op::IrqClear).front();
        check(d.code == C::NotReady && d.operation == Op::IrqClear &&
              d.phase == OperationPhase::SystemRead && d.offset == (p.map.pdi == 0x82 ? 0x3084 : 0x84) &&
              d.attempts == 1 && d.sent == guard.size() && d.received == guard.size() &&
              flags(d.open) && m.bus.sessions == 1 && m.log.size() == 1 &&
              m.log.front().requested == guard && m.log.front().released &&
              m.status() == (power ? 0x40020000u : 0x40000000u) && r.owner.state() == A::Closed,
              "PMT READY low takes precedence over sources and suppresses the entire clear");
        check(r.owner.clearIrq(irq::ready,deadline).code == C::NotReady && m.log.size() == 1 &&
              r.owner.startup(deadline,{1,1,1}).detail.code == C::Success,
              "lost readiness requires startup");
    }
}

void coreResetInterval(Part p) {
    for (bool phyHeld : {false,true}) {
        Rig r(p,0,false);
        auto& m = r.chip;
        auto& c = r.owner;
        m.elapsed = 0;
        if (phyHeld) m.setPhy(0x04000000);
        check(c.configureIrq(Pin::OpenDrainLow,true,255,false,deadline).code == C::Success &&
              c.setIrqSources(irq::etherCat | irq::phyA,deadline).code == C::Success &&
              m.requestAl(8) && m.asserted() && !m.active(), "IRQ asserted before core reset");
        Controller::Reset reset(c);
        auto result = reset.start(ResetScope::EtherCatCore,deadline,2);
        for (int step = 0; step < 4 && result.detail.code == C::Pending; ++step)
            result = reset.check();
        check(result.detail.code == C::Success && m.asserted() == phyHeld && !m.alInterrupt(),
              "core reset releases AL but preserves the PHY level");
        ++m.generation;
        check(c.startup(deadline,{1,1,1}).detail.code == C::Success && m.requestAl(8),
              "another AL request after revalidation");
        m.bus.advance(2549);
        const auto sample = c.readIrq(deadline);
        check(sample.snapshot && sample.snapshot->pending() == (phyHeld ? 0x04000001u : 1u) &&
              sample.snapshot->internalIrq() && sample.snapshot->intervalActive() == !phyHeld &&
              m.asserted() == phyHeld, "only an actual IRQ deassertion starts the interval");
        m.bus.advance(1);
        check(m.asserted() && !m.active(), "pending IRQ at the interval boundary");
    }
}

void resetScopes(Part p) {
    for (auto scope : {ResetScope::Digital, ResetScope::Chip, ResetScope::EtherCatCore}) {
        Rig r(p,0,false);
        if (p.map.pdi == 0x82) r.chip.hooks.observing = [&] { r.chip.bus.advance(1); };
        r.chip.config = 0xFF000113;
        if (p.modern()) r.chip.power = 0x1C6; // PME on SYNC0, push-pull, high, enabled.
        r.chip.enabled = 0x40000000;
        r.chip.setPhy(0x0C000000);
        r.chip.core[0x204] = r.chip.core[0x205] = r.chip.core[0x206] = 0;
        check(r.owner.clearIrq(irq::ready,deadline).code == C::Success, "clear before reset");
        Controller::Reset reset(r.owner);
        auto result = reset.start(scope,deadline,2);
        for (int step = 0; step < 24 && result.detail.code == C::Pending; ++step) {
            if (result.checkAfterUs) r.chip.bus.nowUs = *result.checkAfterUs;
            result = reset.check();
        }
        check(result.detail.code == C::Success, "reset completed");
        ++r.chip.generation;
        check(r.owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup after reset");
        const auto irqState = r.owner.readIrq(deadline);
        if (p.modern())
            check(r.chip.power == (scope == ResetScope::Chip ? 0u :
                  scope == ResetScope::Digital ? 0x1C4u : 0x1C6u), "PME pad retention");
        const auto expected = scope == ResetScope::Chip ? 0u :
                              scope == ResetScope::Digital ? 0x11u : 0xFF001113u;
        check(irqState.snapshot && irqState.snapshot->config == expected &&
              irqState.snapshot->enabled == (scope == ResetScope::EtherCatCore ? 0x40000000u : 0u),
              "only polarity and type survive digital reset");
        check(irqState.snapshot && irqState.snapshot->status ==
              (scope == ResetScope::Chip ? 0x40000000u : 0x4C000000u),
              "READY rises after reload and only chip reset clears both PHY sources");
        check(r.chip.core[0x204] == 15 && r.chip.core[0x205] == 255 && r.chip.core[0x206] == 255 &&
              !r.chip.core[0x207] && r.chip.requestAl(8) && (r.chip.status() & 1),
              "reload restores AL mask and reflection");
    }
    for (auto scope : {ResetScope::PhyA, ResetScope::PhyB}) {
        Rig r(p);
        r.chip.setPhy(0x0C000000);
        Controller::Reset reset(r.owner);
        auto result = reset.start(scope,deadline,2);
        for (int step = 0; step < 4 && result.detail.code == C::Pending; ++step) {
            r.chip.bus.advance(102);
            result = reset.check();
        }
        const auto after = r.owner.readIrq(deadline);
        check(result.detail.code == C::Success && after.snapshot &&
              after.snapshot->status == (scope == ResetScope::PhyA ? 0x48000000u : 0x44000000u),
              "single PHY reset releases only its own level");
    }
}

void recovery(Part p) {
    Rig a(p), b(p);
    if (p.map.pdi == 0x82) a.chip.hooks.observing = [&] { a.chip.bus.advance(1); };
    a.chip.fault(1).loseAfter = 0;
    auto d = a.owner.clearIrq(irq::ready,deadline);
    check(d.code == C::LengthMismatch && flags(d.open,true) && !a.chip.status() &&
          b.owner.readIrq(deadline).detail.code == C::Success && b.chip.status() == 0x40000000,
          "lost READY clear on one controller");
    check(a.owner.startup(deadline,{1,1,1}).detail.code == C::Success, "revalidate");
    auto result = a.owner.readIrq(deadline);
    check(result.snapshot && !result.snapshot->status && flags(d.open,true), "verify without replay");
    a.chip.reset();
    const auto n = a.chip.log.size();
    check(a.owner.setSoftwareIrq(true,deadline).code == C::Invalidated && a.chip.log.size() == n,
          "generation change before CS");
    b.chip.fault(4).stopAfter = 6;
    d = b.owner.clearIrq(irq::ready,deadline);
    check(d.code == C::LengthMismatch && flags(d.open,true) && b.chip.status() == 0x40000000 &&
          d.sent == 6 && d.received == 6, "short READY clear");
#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
    Rig r(p);
    for (auto pin : {Pin::Disabled, Pin::PushPullLow, Pin::PushPullHigh, Pin::OpenDrainLow})
        check(r.clock.start(pin,deadline).code == C::InvalidRequest && r.chip.log.empty(), "no isolation");
    check(r.clock.restore(Pin::IsolatedClock,deadline).code == C::InvalidRequest, "nothing saved");
    r.chip.config = 3;
    check(r.clock.start(Pin::IsolatedClock,deadline).code == C::Busy && !r.clock.previousConfig() &&
          r.chip.log.size() == 1, "do not replace active clock");
    r.chip.log.clear();
    r.chip.config = 0xFF000111;
    if (p.map.pdi == 0x82) r.chip.hooks.observing = [&] { r.chip.bus.advance(1); };
    r.chip.fault(2).loseAfter = 0;
    d = r.clock.start(Pin::IsolatedClock,deadline);
    check(flags(d.open,true) && r.clock.previousConfig() == 0xFF000111 && r.chip.config == 0xFF000113 &&
          r.owner.startup(deadline,{1,1,1}).detail.code == C::Success, "uncertain clock preserved");
    const auto current = r.owner.readIrq(deadline);
    check(current.snapshot && current.snapshot->config == 0xFF000113 &&
          !current.snapshot->enabled && current.snapshot->status == 0x40000000 &&
          flags(d.open,true), "verify uncertain clock entry before requesting restoration");
    check(r.clock.start(Pin::IsolatedClock,deadline).code == C::InvalidRequest &&
          r.clock.restore(Pin::Disabled,deadline).code == C::InvalidRequest &&
          r.clock.restore(Pin::IsolatedClock,deadline).code == C::Success &&
          r.chip.config == 0xFF000111 && !r.clock.previousConfig(), "restore once");
    check(r.clock.start(Pin::IsolatedClock,deadline).code == C::Success, "second test");
    r.chip.reset();
    r.chip.waitingForRise = false; // External reset complete, CS already high.
    r.chip.core[0x150] = p.modern() ? 4 : 0;
    check(r.owner.state() == A::Closed && r.owner.startup(deadline,{1,1,1}).detail.code == C::Success &&
          r.clock.restore(Pin::IsolatedClock,deadline).code == C::InvalidRequest &&
          !r.chip.config, "no stale generation restore");
#endif
}
} // namespace

int main() {
    const auto exercise = [](Part p, std::initializer_list<Word> rates) {
        eachLane(p,[](Part q) {
            for (bool enabled : {false,true}) samples(q,q.map.pdi == 0x80 ? 40'000'000 : 10'000'000,enabled);
        });
        causes(p);
        intervals(p);
        reflectedInterval(p);
        recovery(p);
        coreResetInterval(p);
        resetScopes(p);
        for (Word hz : rates) {
            lostReadiness(p,hz);
            samples(p,hz,true);
            samples(p,hz,false);
            for (auto op : {Op::IrqRead,Op::IrqConfigure,Op::IrqSources,Op::SoftwareIrq,Op::IrqClear})
                exchanges(p,hz,op);
#if defined(LAN925X_ENABLE_IRQ_CLOCK_TEST) && LAN925X_ENABLE_IRQ_CLOCK_TEST
            exchanges(p,hz,Op::IrqClockStart);
            exchanges(p,hz,Op::IrqClockRestore);
#endif
        }
    };
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},Part{Device::Lan9254,compat54}})
        exercise(p,{20000000u,30000000u,30000001u,40000000u,80000000u});
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (bool enabled : {false,true}) samples(q,q.rate.hz,enabled);
            for (auto op : {Op::IrqRead,Op::IrqConfigure,Op::IrqSources,Op::SoftwareIrq,Op::IrqClear})
                exchanges(q,q.rate.hz,op);
        });
        exercise(p,{10000000u,12000000u});
    }
#endif
    return failures ? 1 : 0;
}
