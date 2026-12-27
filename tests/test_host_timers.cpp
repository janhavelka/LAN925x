#include <LAN925x/Controller.h>
#include "support/IrqModel.h"
#include "support/SpiVectors.h"

#include <cstdio>

namespace {
using namespace lan925x;
using namespace fixture;
using Code = OperationCode;
using Op = Operation;
using State = AccessState;
constexpr std::int64_t deadline = 100000;
unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
};

struct Rig {
    IrqModel chip;
    ParitySetup setup;
    Controller owner;
    explicit Rig(Part p, Word hz = 0)
        : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz),
              {0x5678,0,1,p.map.part == 0x9252 ? std::nullopt : std::optional<Byte>(0)}),
        owner(setup.port,setup.spi,setup.board) {
        check(owner.readTimer(deadline).detail.code == Code::NotReady &&
              owner.readFreeRun(deadline).detail.code == Code::NotReady &&
              owner.loadTimer(0,deadline).code == Code::NotReady &&
              owner.enableTimer(deadline).code == Code::NotReady &&
              owner.stopTimer(deadline).code == Code::NotReady && chip.log.empty(), "closed");
        check(owner.startup(deadline,{1,1,1}).detail.code == Code::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
    }
};

void countdown(Part p, Word load) {
    Rig r(p);
    auto& m = r.chip;
    auto& c = r.owner;
    unsigned samples{};
    m.hooks.observing = [&] { ++samples; };
    for (auto reg : {SystemRegister::FreeRun,SystemRegister::GptCfg,SystemRegister::GptCnt})
        check(c.readField(reg,deadline,1).detail.code == Code::InvalidRequest, "named access only");
    check(c.loadTimer(65536,deadline).code == Code::InvalidRequest &&
          c.loadTimer(0xFFFFFFFFu,deadline).code == Code::InvalidRequest &&
          !samples && m.log.empty(), "invalid preload is silent");
    m.hooks.observing = {};
    check(c.loadTimer(load,deadline).code == Code::Success, "stage while stopped");
    m.advanceTimers(25000);
    auto t = c.readTimer(deadline).snapshot;
    check(t && !t->enabled && !t->pending && !t->ticksToWrap() && t->load == load &&
          t->count == load && t->generation == m.generation, "stopped count and generation");
    check(c.enableTimer(deadline).code == Code::Success, "start");
    t = c.readTimer(deadline).snapshot;
    check(t && t->enabled && t->count == load && t->ticksToWrap() == load + 1 &&
          *t->ticksToWrap() * t->tickUs == (load + 1) * 100, "first interval");
    m.advanceTimers((load + 1) * 2500 - 1);
    t = c.readTimer(deadline).snapshot;
    check(t && !t->pending && !t->count && t->ticksToWrap() == 1, "zero precedes underflow");
    check(c.enableTimer(deadline).code == Code::Busy && !m.count && c.state() == State::Ready,
          "no implicit reload");
    m.advanceTimers(1);
    t = c.readTimer(deadline).snapshot;
    check(t && t->pending && !m.enabled && t->load == load && t->count == 65535 &&
          t->ticksToWrap() == 65536 && t->wrapTicks * t->tickUs == 6553600, "masked first expiry");
    check(c.clearIrq(irq::timer,deadline).code == Code::Success, "clear first");
    m.advanceTimers(65536u * 2500 - 1);
    t = c.readTimer(deadline).snapshot;
    check(t && !t->pending && t->count == 0, "no auto reload");
    m.advanceTimers(1);
    t = c.readTimer(deadline).snapshot;
    check(t && t->pending && t->enabled && t->count == 65535 && t->load == load, "second expiry");
    check(c.stopTimer(deadline).code == Code::Success, "stop");
    m.advanceTimers(5000);
    t = c.readTimer(deadline).snapshot;
    check(t && t->pending && !t->enabled && t->load == 65535 && t->count == 65535,
          "stop presets load without acknowledgement");
    check(c.loadTimer(3,deadline).code == Code::Success && c.stopTimer(deadline).code == Code::Success &&
          m.preload == 65535 && !m.running, "explicit stop while stopped");
}

void interrupts(Part p) {
    Rig r(p);
    auto& c = r.owner;
    auto& m = r.chip;
    check(c.enableTimer(deadline).code == Code::Success &&
          c.configureIrq(IrqPin::OpenDrainLow,true,0,false,deadline).code == Code::Success &&
          c.setIrqSources(irq::timer,deadline).code == Code::Success, "route only GPT");
    // Load one clock before a divider edge. The model preserves the
    // partial tick on a live load, pending bench verification.
    m.advanceTimers(9999);
    check(c.loadTimer(1,deadline).code == Code::Success && m.count == 1 && m.running &&
          m.log.back().requested == Bytes{2,Byte(p.map.pdi == 0x82 ? 0x30 : 0),140,1,0,0,32}, "new running load");
    m.advanceTimers(1);
    check(!m.asserted() && m.count == 0, "live load preserves phase, no IRQ at zero");
    // A wrap between the count and status reads leaves two distinct observations.
    m.hooks.selected = [&] { if (m.log.back().requested[2] == 88) m.advanceTimers(2500); };
    const auto t = c.readTimer(deadline).snapshot;
    m.hooks.selected = {};
    check(t && t->count == 0 && t->pending && m.count == 65535 && m.asserted(), "split sample");
    m.latched |= 0x80020000;
    m.setPhy(0x0C000000);
    check(m.requestAl(8), "concurrent AL cause");
    // Before W1C a second expiry coalesces. An expiry after W1C survives.
    m.advanceTimers(65535u * 2500);
    m.hooks.selected = [&] { m.advanceTimers(2500); };
    check(c.clearIrq(irq::timer,deadline).code == Code::Success &&
          m.log.back().requested == Bytes{2,Byte(p.map.pdi == 0x82 ? 0x30 : 0),88,0,0,8,0} && m.count == 65535 &&
          m.status() == 0xCC020001 && !m.asserted(), "coalesced timer only");
    m.hooks.selected = {};
    m.advanceTimers(65535u * 2500);
    const auto prior = m.log.size();
    bool injected{};
    m.hooks.observing = [&] {
        if (!injected && m.log.size() > prior && !m.bus.selected && m.log.back().requested[0] == 2 && m.count == 0) {
            injected = true;
            m.advanceTimers(2500);
        }
    };
    check(c.clearIrq(irq::timer,deadline).code == Code::Success && injected && m.asserted() &&
          m.status() == 0xCC0A0001, "new expiry survives clear");
    m.hooks.observing = {};
    const auto status = c.readIrq(deadline).snapshot;
    check(status && status->pending() == 0x80000 && status->status == 0xCC0A0001, "recheck IRQ");
}

void counters(Part p) {
    Rig r(p), peer(p);
    auto& c = r.owner;
    auto& m = r.chip;
    m.systemNs = 42;
    const auto first = c.readFreeRun(deadline).sample;
    m.advanceTimers(0xFFFFFFFFu);
    // Cross zero after the DWORD transfer but before publication.
    unsigned observations{};
    m.hooks.observing = [&] { if (++observations == 3) m.advanceTimers(3); };
    const auto top = c.readFreeRun(deadline).sample;
    m.hooks.observing = {};
    const auto after = c.readFreeRun(deadline).sample;
    const auto other = peer.owner.readFreeRun(deadline).sample;
    check(first && top && after && other, "counter samples");
    if (!first || !top || !after || !other) return;
    const auto longSpan = top->elapsedSince(*first);
    const auto shortSpan = after->elapsedSince(*top);
    check(first->ticks == 0 && first->generation == m.generation && top->ticks == 0xFFFFFFFFu &&
          longSpan && !longSpan->wrapped && longSpan->nanoseconds() == 171798691800ULL &&
          after->ticks == 2 && shortSpan && shortSpan->wrapped && shortSpan->ticks == 3 &&
          shortSpan->nanoseconds() == 120 && after->wrapNs == 171798691840ULL &&
          !other->elapsedSince(*after) && !other->ticks && m.systemNs == 42 && m.status() == 0x40000000,
          "wide conversion, rollover and independent chips, clocks and IRQ");
    // Outside elapsedSince's domain, a full turn aliases the previous reading.
    m.advanceTimers(std::uint64_t{1} << 32);
    const auto alias = c.readFreeRun(deadline).sample;
    check(alias && alias->ticks == after->ticks && alias->generation == after->generation &&
          m.status() == 0x40000000, "a full FREE_RUN turn leaves no trace");
    m.hooks.selected = [&] {
        check(c.stopTimer(deadline).code == Code::Busy && c.readFreeRun(deadline).detail.code == Code::Busy,
              "reentry rejected");
    };
    check(c.readTimer(deadline).detail.code == Code::Success, "outer read");
    m.hooks.selected = {};
    const auto calls = m.log.size();
    m.elapsed = 0;
    check(c.readTimer(m.bus.nowUs).detail.code == Code::Deadline &&
          m.log.size() == calls && !m.running, "expired deadline while stopped");
    m.fault(calls + 1).lateAfter = 1;
    const auto late = c.readTimer(deadline);
    check(late.detail.code == Code::Deadline && late.detail.attempt.lateReturn() && !late.snapshot &&
          m.log.size() == calls + 1 && !m.running && m.freeRun == 2, "stopped timer cannot stall timeout");
}

void resetScopes(Part p) {
    for (auto scope : {ResetScope::Chip,ResetScope::Digital,ResetScope::EtherCatCore}) {
        Rig r(p);
        auto& m = r.chip;
        auto& c = r.owner;
        check(c.enableTimer(deadline).code == Code::Success, "run before reset");
        m.advanceTimers(2500);
        const auto before = c.readFreeRun(deadline).sample;
        if (p.map.pdi == 0x82) m.hooks.observing = [&] { m.bus.advance(1); };
        Controller::Reset reset(c);
        auto result = reset.start(scope,deadline,2);
        for (int step = 0; step < 24 && result.detail.code == Code::Pending; ++step) {
            if (result.checkAfterUs) m.bus.nowUs = *result.checkAfterUs;
            result = reset.check();
        }
        check(result.detail.code == Code::Success, "reset complete");
        ++m.generation;
        check(c.startup(deadline,{1,1,1}).detail.code == Code::Success, "revalidate");
        const auto after = c.readFreeRun(deadline).sample;
        const auto t = c.readTimer(deadline).snapshot;
        const bool kept = scope == ResetScope::EtherCatCore;
        check(before && after && t && !after->elapsedSince(*before) && after->generation == m.generation &&
              after->ticks == (kept ? 2500u : 0u) && t->enabled == kept &&
              t->count == (kept ? 65534 : 65535) && t->generation == m.generation, "reset domains");
    }
}

using Frames = std::vector<Bytes>;
Frames wire(Part p, Word hz, Op op) {
    const Byte hi = p.map.pdi == 0x82 ? 0x30 : 0;
    const auto read = [&](Byte lo) {
        const bool newer = p.map.part != 0x9252;
        if (p.rate.configure) return configuredRead(hi,lo);
        if (hz <= 30000000) return Bytes{3,hi,lo,0,0,0,Byte(newer ? 255 : 0)};
        return newer ? Bytes{11,0,lo,4,0,0,0,0,0} : Bytes{11,0,lo,0,0,0,0,0};
    };
    if (op == Op::FreeRunRead) return {read(156)};
    if (op == Op::TimerRead) return {read(140),read(144),read(88)};
    if (op == Op::TimerLoad) return {read(140),{2,hi,140,0xCD,0xAB,0,32}};
    if (op == Op::TimerEnable) return {read(140),{2,hi,140,0x34,0x12,0,32}};
    if (op == Op::TimerStop) return {{2,hi,140,255,255,0,0}};
    return {{2,hi,88,0,0,8,0}};
}

void prepare(Rig& r, Op op) {
    r.chip.running = op != Op::TimerEnable;
    r.chip.preload = 0x1234;
    r.chip.count = 0x1233;
    r.chip.freeRun = 0xFEDCBA98;
    r.chip.latched |= 0x80000;
}

OperationResult run(Rig& r, Op op, std::int64_t until = deadline) {
    auto& c = r.owner;
    if (op == Op::FreeRunRead) {
        const auto result = c.readFreeRun(until);
        check(result.detail.code == Code::Success ? result.sample && result.sample->ticks == 0xFEDCBA98 :
              !result.sample, "free counter publication");
        return result.detail;
    }
    if (op == Op::TimerRead) {
        const auto result = c.readTimer(until);
        const auto& t = result.snapshot;
        check(result.detail.code == Code::Success ? t && t->load == 0x1234 && t->count == 0x1233 &&
              t->pending && t->enabled : !t, "timer publication");
        return result.detail;
    }
    if (op == Op::TimerLoad) return c.loadTimer(0xABCD,until);
    if (op == Op::TimerEnable) return c.enableTimer(until);
    if (op == Op::TimerStop) return c.stopTimer(until);
    return c.clearIrq(irq::timer,until);
}

bool effect(const IrqModel& m, Op op) {
    if (op == Op::TimerLoad) return m.running && m.count == 0xABCD && m.preload == 0xABCD;
    if (op == Op::TimerEnable) return m.running && m.count == 0x1234 && m.preload == 0x1234;
    if (op == Op::TimerStop) return !m.running && m.preload == 65535;
    if (op == Op::IrqClear) return m.status() == 0x40000000;
    return m.status() == 0x40080000 && m.count == 0x1233 && m.freeRun == 0xFEDCBA98;
}

bool flags(const OpenConditions& o, bool write = false, bool release = false) {
    return o.writePossiblyCommitted == write && o.busNotReleased == release &&
           !o.csrCommandOutstanding && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.transferNotRetired && !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           !o.miiClaimUnresolved && !o.miiCommandOutstanding;
}

void exchanges(Part p, Word hz, Op op) {
    const auto frames = wire(p,hz,op);
    Rig good(p,hz);
    prepare(good,op);
    auto& m = good.chip;
    std::int64_t bytes{};
    for (const auto& frame : frames) bytes += static_cast<std::int64_t>(frame.size());
    const auto cost = (bytes * 8000000 + hz - 1) / hz;
    m.elapsed = 0;
    check(run(good,op,m.bus.nowUs + cost).code == Code::Deadline && m.log.empty(),
          "reserve all clocks before CS");
    const auto until = m.bus.nowUs + cost + 1;
    const auto done = run(good,op,until);
    check(done.code == Code::Success && done.operation == op && flags(done.open) &&
          done.sent == bytes && done.received == bytes && done.attempts == frames.size() &&
          m.log.size() == frames.size() && m.bus.sessions == frames.size() && effect(m,op),
          "maximum calls and chip effect");
    std::size_t previous{};
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const auto n = frames[i].size();
        const bool write = frames[i][0] == 2;
        if (i < m.log.size()) {
            const auto& f = m.log[i];
            check(f.requested == frames[i] && f.miso.size() == n && f.released &&
                  f.deadline == until && f.error == Error::None, "exact MOSI RX CS");
        }
        enum FaultKind { Refusal, Short, Lost, Late, Reset, Release, Combined, Floating };
        for (auto fault : {Refusal, Short, Lost, Late, Reset, Release, Combined, Floating}) {
            if (fault == Floating && (write || op == Op::FreeRunRead)) continue;
            Rig bad(p,hz);
            prepare(bad,op);
            auto& chip = bad.chip;
            auto& f = chip.fault(i + 1);
            Code code{};
            switch (fault) {
            case Refusal: f.refuse = true; code = Code::TransferError; break;
            case Short: f.stopAfter = n-1; code = Code::LengthMismatch; break;
            case Lost: f.loseAfter = 0; code = Code::LengthMismatch; break;
            case Late: f.lateAfter = n; code = Code::Deadline; break;
            case Reset: f.resetAfter = n; code = Code::Invalidated; break;
            case Release: f.releaseAfter = n; code = Code::CleanupError; break;
            case Combined:
                f.releaseAfter = f.lateAfter = n;
                f.report = SpiTransfer{0,0,-5,-6,ClockActivity::Unknown};
                code = Code::TransferError;
                break;
            case Floating: f.corruptReply = 0xFFFFFFFFu; code = Code::FloatingBus; break;
            }
            const auto d = run(bad,op);
            const bool refused = fault == Refusal;
            const bool held = fault == Release || fault == Combined;
            const auto sent = refused || fault == Combined ? 0 : fault == Short ? n-1 : n;
            const auto expected = fault == Reset ? State::Closed : refused && !i ? State::Ready : State::Uncertain;
            check(d.code == code && d.operation == op && d.offset == 256u*frames[i][1]+frames[i][2] &&
                  d.sent == previous + sent && d.received == previous + (fault == Lost ? 0 : sent) &&
                  d.attempt.requested == n && d.deviceEffectPossible == (!refused || i != 0) &&
                  d.phase == (write ? OperationPhase::SystemWrite : OperationPhase::SystemRead) &&
                  d.attempts == i+1 && chip.log.size() == i+1 && chip.bus.sessions == (refused ? i : i+1) &&
                  d.nativeError == (refused ? -9 : fault == Combined ? -5 : 0) &&
                  d.cleanupError == (held ? -6 : 0) && d.attempt.lateReturn() == (fault == Late || fault == Combined) &&
                  d.attempt.generationChanged == (fault == Reset) && flags(d.open,write && !refused,held) &&
                  bad.owner.state() == expected, "failure, progress, obligations and closure");
            if (write && fault == Short)
                check(chip.log.back().systemWriteUncertain == (p.map.pdi == 0x82),
                      "direct partial system write risks corruption");
            if (write && fault != Reset)
                check(effect(chip,op) == (!refused && fault != Short), "uncertain versus committed");
            if (held) chip.release();
            if (expected != State::Ready)
                check(bad.owner.readTimer(deadline).detail.code == Code::NotReady && chip.log.size() == i+1,
                      "no replay without startup");
        }
        previous += n;
    }
    for (bool reset : {false,true}) {
        for (std::size_t at = 4; at <= 2 * frames.size() + 2; at += 2) {
            Rig stopped(p,hz);
            prepare(stopped,op);
            unsigned observations{};
            stopped.chip.hooks.observing = [&] {
                if (++observations != at) return;
                if (reset) ++stopped.chip.generation;
                else stopped.chip.bus.nowUs = deadline;
            };
            const auto d = run(stopped,op);
            const bool final = at == 2 * frames.size() + 2;
            check(d.code == (reset ? Code::Invalidated : Code::Deadline) &&
                  d.attempts == at / 2 - 1 && d.attempt.deadlineAfterReturn == (!reset && final) &&
                  flags(d.open,final && frames.back()[0] == 2) && stopped.chip.log.size() == d.attempts,
                  "stop between frames or at publication");
        }
    }
}

void recover(Part p) {
    Rig r(p);
    auto& m = r.chip;
    auto& c = r.owner;
    if (p.map.pdi == 0x82) m.hooks.observing = [&] { m.bus.advance(1); };
    m.fault(1).corruptReply = 0xDFFF1234;
    check(c.enableTimer(deadline).code == Code::Success && m.running && m.preload == 0x1234,
          "reserved config bits never replayed");
    m.fault(3).corruptReply = 0xFFFF1234;
    m.fault(4).loseAfter = 0;
    const auto d = c.loadTimer(1,deadline);
    check(d.code == Code::LengthMismatch && flags(d.open,true) && m.running && m.preload == 1 &&
          m.log.size() == 4 && c.state() == State::Uncertain, "accepted live load with lost reply");
    m.advanceTimers(2500);
    check(c.startup(deadline,{1,1,1}).detail.code == Code::Success, "revalidate after loss");
    const auto current = c.readTimer(deadline).snapshot;
    check(current && current->load == 1 && current->enabled && current->count == 0 &&
          !current->pending, "readback without restarting countdown");

    m.advanceTimers(2500);
    check(c.loadTimer(0,deadline).code == Code::Success && m.status() == 0x40080000,
          "live reload leaves an earlier expiry pending");
    const auto clear = m.log.size() + 1;
    m.fault(clear).loseAfter = 0;
    const auto lost = c.clearIrq(irq::timer,deadline);
    check(lost.code == Code::LengthMismatch && flags(lost.open,true) &&
          c.state() == State::Uncertain && m.log.size() == clear && m.status() == 0x40000000,
          "lost acknowledgement reply after W1C");
    m.advanceTimers(2500);
    check(c.startup(deadline,{1,1,1}).detail.code == Code::Success, "revalidate after lost W1C");
    const auto next = c.readTimer(deadline).snapshot;
    check(next && next->pending && next->count == 65535 && next->load == 0 &&
          m.status() == 0x40080000, "no replay of W1C over a new expiry");
}
} // namespace

int main() {
    const auto exercise = [](Part p, std::initializer_list<Word> rates) {
        for (Word load : {0u,1u,65535u}) countdown(p,load);
        interrupts(p);
        counters(p);
        resetScopes(p);
        recover(p);
        for (Word hz : rates)
            for (auto op : {Op::FreeRunRead,Op::TimerRead,Op::TimerLoad,Op::TimerEnable,Op::TimerStop,Op::IrqClear})
                exchanges(p,hz,op);
    };
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},Part{Device::Lan9254,compat54}})
        exercise(p,{20000000u,30000000u,30000001u,40000000u,80000000u});
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (auto op : {Op::FreeRunRead,Op::TimerRead,Op::TimerLoad,Op::TimerEnable,Op::TimerStop,Op::IrqClear})
                exchanges(q,q.rate.hz,op);
        });
        exercise(p,{10000000u,12000000u});
    }
#endif
    return failures ? 1 : 0;
}
