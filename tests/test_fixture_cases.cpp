#include "FixtureCases.h"
#include "support/IrqModel.h"

#include <cstdio>
#include <vector>

namespace {
using namespace lan925x;
using namespace lan925x::examples;
using fixture::Byte;
using fixture::Bytes;
using fixture::IrqModel;
using Frames = std::vector<Bytes>;
using E = Effect;
using O = Outcome;

unsigned failures{};
void check(bool valid, const char* message) {
    if (!valid && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device part;
    fixture::Map map;
    bool first() const { return part == Device::Lan9252; }
    Setup setup(unsigned hz = 40'000'000) const {
        return {{part, SpiPdi::Compatibility, 0x1234, 3, hz, 40'000'000, true},
                first() ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0},
                true, false, true, true};
    }
};
constexpr Part parts[]{{Device::Lan9252,fixture::compat52}, {Device::Lan9253,fixture::compat53},
                       {Device::Lan9254,fixture::compat54}};

// Independent commands in wire order for a cold, two-port board.
struct Wire {
    bool first, fast;
    Bytes read(Byte hi, Byte lo) const {
        if (!fast) return {3,hi,lo,0,0,0,Byte(first ? 0 : 255)};
        return first ? Bytes{11,hi,lo,0,0,0,0,0} : Bytes{11,hi,lo,4,0,0,0,0,0};
    }
    void core(Frames& frames, unsigned address, Byte width) const {
        frames.insert(frames.end(), {read(3,4), {2,3,4,Byte(address),Byte(address >> 8),width,192},
                                     read(3,4), read(3,0)});
    }
    Frames startup() const {
        Frames f{read(0,100),read(0,100),read(0,116),read(0,80)};
        core(f,0x140,1); core(f,0x141,1);
        if (!first) core(f,0x150,1);
        core(f,0x110,2); core(f,0x502,2); core(f,0,1); core(f,1,1); core(f,2,2);
        core(f,4,1); core(f,5,1); core(f,6,1); core(f,0xE00,2); core(f,0xE04,2);
        return f;
    }
    Frames diagnostics() const {
        Frames f{read(0,80),read(0,88)};
        core(f,0x140,1); core(f,0x110,2); core(f,0,1); core(f,1,1); core(f,2,2);
        core(f,4,1); core(f,5,1); core(f,6,1); core(f,7,1); core(f,8,2);
        core(f,0xE00,4); core(f,0xE04,4); core(f,0xE08,4);
        core(f,0x130,2); core(f,0x134,2); core(f,0x200,2); core(f,0x210,2);
        core(f,0x204,4); core(f,0x220,4); core(f,0x30C,1); core(f,0x30D,1);
        if (!first) core(f,0x30E,1);
        core(f,0x300,2); core(f,0x308,1); core(f,0x310,1);
        core(f,0x302,2); core(f,0x309,1); core(f,0x311,1); core(f,0x110,2);
        return f;
    }
    Frames scratch() const {
        Frames f;
        core(f,0xFFC,4);
        for (const Bytes& data : {Bytes{2,3,0,0x5A,0xED,0xCB,0xA9}, Bytes{2,3,0,0xA5,0x12,0x34,0x56}}) {
            f.insert(f.end(), {read(3,4), data, {2,3,4,252,15,4,128}, read(3,4)});
            core(f,0xFFC,4);
        }
        return f;
    }
};

bool clear(const OpenConditions& o) {
    return !o.busNotReleased && !o.transferNotRetired && !o.csrCommandOutstanding &&
           !o.fifoEngineActive && !o.bufferPossiblyOpened && !o.writePossiblyCommitted &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           !o.miiClaimUnresolved && !o.miiCommandOutstanding;
}

void baseline(Part p, unsigned hz) {
    IrqModel m(p.map);
    m.reset();
    CaseBus bus;
    unsigned observations{};
    m.hooks.observing = [&] { ++observations; };
    FixtureCases runner(bus,Source::Model,m.port(),p.setup(hz));
    const Wire w{p.first(), hz > 30'000'000};
    for (const auto& c : cases)
        check(findCase(c.name) == &c && !c.expected.empty() && c.pdi == SpiPdi::Compatibility,
              "unique named case with observation and PDI");
    const auto cached = runner.run("resources",E::Cached);
    check(cached.outcome == O::Cached && cached.value == (p.first() ? 4096u : 8192u) &&
          !cached.calls && !observations && m.log.empty(), "silent construction, listing and cache");
    check(runner.run("timer",E::Passive).reason == Reason::NotReady && m.log.empty(), "closed");
    const auto run = [&](std::string_view name, E effect, const Frames& wire, Range range = {}) {
        const auto start = m.bus.nowUs;
        const auto sessions = m.bus.sessions;
        m.log.clear();
        const auto r = runner.run(name,effect,range);
        check(r.outcome == O::Simulated && r.reason == Reason::None && r.test &&
              r.detail.code == OperationCode::Success && clear(r.detail.open) &&
              r.generation == m.generation && r.calls == wire.size() && r.calls <= r.test->maxCalls &&
              r.deadlineUs == start + r.test->budgetUs && m.bus.nowUs < r.deadlineUs &&
              m.log.size() == wire.size() && m.bus.sessions == sessions + wire.size() &&
              !bus.stopped && !bus.active, name.data());
        for (std::size_t i = 0; i < m.log.size() && i < wire.size(); ++i) {
            const auto& s = m.log[i];
            check(s.requested == wire[i] && s.clocked == wire[i].size() && s.miso.size() == s.clocked &&
                  s.reported.received == s.clocked && s.reported.sent == s.clocked && s.released &&
                  s.deadline == r.deadlineUs && s.error == fixture::Error::None, "exact MOSI/RX/CS");
        }
        return r;
    };
    run("startup",E::Passive,w.startup());
    m.advanceTimers(177);
    check(run("free-run",E::Passive,{w.read(0,156)}).value == 177, "free counter");
    check(run("timer",E::Passive,{w.read(0,140),w.read(0,144),w.read(0,88)}).value == 65535,
          "stopped countdown");
    check(run("irq",E::Passive,{w.read(0,84),w.read(0,92),w.read(0,88)}).value == m.status(), "IRQ");
    Frames link;
    w.core(link,7,1); w.core(link,16,2); w.core(link,18,2); w.core(link,256,4); w.core(link,272,2);
    check(run("link",E::Passive,link).value == 1, "loaded link status");
    check(m.requestAl(0x13), "peer AL request");
    m.pdiError(0x28);
    check(run("diagnostics",E::Passive,w.diagnostics()).value == 1, "pending AL request");
    if (p.first()) {
        const auto prior = observations;
        const auto skipped = runner.run("pdi-error",E::Passive);
        check(skipped.outcome == O::Skipped && skipped.reason == Reason::Unsupported &&
              prior == observations && !skipped.calls, "030E reserved on LAN9252");
    } else check(run("pdi-error",E::Passive,w.diagnostics()).value == 0x28, "53/54 error detail");
    check(m.core[0x220] == 1, "no passive event loss");
    Frames consume;
    w.core(consume,0x120,2);
    const auto al = run("consume-al",E::Consuming,consume);
    check(al.value == 0x13 && al.controlRead == CoreEffect::Completed && !m.core[0x220] &&
          m.log.size() == 4 && m.log[2].acknowledged == 1, "one AL acknowledgement");
    const auto idle = run("consume-al",E::Consuming,consume);
    check(idle.value == 0x13 && idle.controlRead == CoreEffect::Completed &&
          m.log.size() == 4 && !m.log[2].acknowledged, "read completes even without a request");
    m.core[0xFFC] = 0xA5; m.core[0xFFD] = 0x12; m.core[0xFFE] = 0x34; m.core[0xFFF] = 0x56;
    const auto before = m.core;
    const auto ram = run("scratch",E::Reversible,w.scratch(),{0xFFC,4});
    check(ram.value == 0xA9CBED5A && ram.original == 0x563412A5 &&
          ram.restore == Restore::Verified && m.core == before, "restore including adjacent bytes");
    const auto reset = run("digital-reset",E::Disruptive,
        {w.read(0,100),w.read(0,116),{2,1,248,1,0,0,0},w.read(0,100),w.read(0,100),w.read(0,116)});
    check(reset.advanceGeneration && !m.freeRun && m.core[0x140] == 0x80, "digital reset reload");
    ++m.generation;
    m.log.clear();
    check(runner.run("link",E::Passive).reason == Reason::NotReady && m.log.empty(), "reset closes");
    check(runner.run("startup",E::Passive).outcome == O::Simulated, "owner advances then validates");
    m.log.clear();
    check(runner.run("scratch",E::Reversible).reason == Reason::Range && m.log.empty(),
          "startup cannot reassign scratch after reset");
}

void refusals(Part p) {
    IrqModel m(p.map);
    CaseBus bus;
    unsigned samples{};
    m.hooks.observing = [&] { ++samples; };
    FixtureCases invalid(bus,static_cast<Source>(42),m.port(),p.setup());
    check(invalid.run("startup",E::Passive).reason == Reason::Declaration, "unknown evidence source");
    const auto refuse = [&](Setup s, Reason reason) {
        FixtureCases runner(bus,Source::Model,m.port(),s);
        const auto r = runner.run("startup",E::Passive);
        check(r.outcome == O::Blocked && r.reason == reason && !r.calls, "preflight");
    };
    auto s = p.setup(); s.profile.revision.reset(); refuse(s,Reason::Declaration);
    s = p.setup(); s.board.siliconRevision.reset(); refuse(s,Reason::Declaration);
    s = p.setup(); s.profile.device = {}; refuse(s,Reason::Declaration);
    s = p.setup(); s.profile.externalEepromDefaults = false; refuse(s,Reason::Declaration);
    s = p.setup(); s.profile.pdi = SpiPdi::Direct; refuse(s,Reason::Declaration);
    s = p.setup(); s.pinConflict = true; refuse(s,Reason::Pins);
    s = p.setup(); s.pinsVerified = false; refuse(s,Reason::Pins);
    for (Range range : {Range{}, Range{0xFFC,5}, Range{0xFFFFFFFCu,4}, Range{0x1000,4}}) {
        s = p.setup();
        s.isolatedPeer = s.resetIsolated = false;
        FixtureCases runner(bus,Source::Model,m.port(),s);
        check(runner.run("scratch",E::Reversible,range).reason == Reason::Range &&
              runner.run("digital-reset",E::Disruptive).reason == Reason::Equipment &&
              runner.run("consume-al",E::Consuming).reason == Reason::Equipment &&
              runner.run("consume-al",E::Passive).reason == Reason::EffectMismatch &&
              runner.run("sweep",E::Passive).outcome == O::Skipped, "equipment and case limits");
    }
    check(!samples && !m.bus.sessions && m.log.empty(), "no callbacks for bad declarations");
}

void faults(Part p) {
    for (unsigned fault = 0; fault < 10; ++fault) {
        IrqModel m(p.map), other(fixture::compat52);
        CaseBus bus;
        FixtureCases runner(bus,Source::Model,m.port(),p.setup());
        FixtureCases peer(bus,Source::Model,other.port(),parts[0].setup());
        check(runner.run("startup",E::Passive).outcome == O::Simulated, "fault setup");
        m.log.clear();
        m.hooks.selected = [&] {
            check(peer.run("startup",E::Passive).reason == Reason::Busy &&
                  runner.run("irq",E::Passive).reason == Reason::Busy, "one active case");
            if (fault == 0 && m.log.size() == 8) runner.cancel();
        };
        const auto original = m.core;
        const bool al = fault >= 7;
        if (al) check(m.requestAl(0x12), "seed consuming case");
        switch (fault) {
        case 0: break;
        case 1: m.fault(1).refuse = true; break;
        case 2: m.fault(7).loseAfter = 0; break; // Write CMD accepted.
        case 3: m.fault(8).lateAfter = 1; break;
        case 4: m.fault(15).releaseAfter = 1; break; // Restore CMD.
        case 5: m.fault(20).corruptReply = 42; break;
        case 6: m.fault(9).resetAfter = 1; break;
        case 7: m.fault(4).loseAfter = 0; break; // AL already released.
        case 8: m.fault(2).stopAfter = 3; break;
        case 9: m.fault(3).releaseAfter = 1; break;
        }
        const auto r = al ? runner.run("consume-al",E::Consuming) :
                            runner.run("scratch",E::Reversible,{0xFFC,4});
        constexpr unsigned counts[]{16,1,7,8,15,20,9,4,2,3};
        check(r.calls == counts[fault] && m.log.size() == r.calls && !bus.active, "stop at fault");
        if (!fault) {
            check(r.outcome == O::Cancelled && r.restore == Restore::Verified && m.core == original &&
                  !bus.stopped && !r.value, "cancel after write, only restore and verify");
            continue;
        }
        if (fault == 1) {
            check(r.outcome == O::Failed && r.detail.nativeError == -9 && clear(r.detail.open) &&
                  !bus.stopped && peer.run("startup",E::Passive).outcome == O::Simulated &&
                  m.log.size() == 1, "first pre-CS refusal leaves peer usable");
            continue;
        }
        check(r.outcome == O::Failed && !r.value && bus.stopped &&
              runner.run("startup",E::Passive).reason == Reason::Stopped &&
              peer.run("startup",E::Passive).reason == Reason::Stopped &&
              other.log.empty() && m.log.size() == r.calls, "uncertain bus stops without replay");
        if (!al && fault > 1) check(r.restore == Restore::Unverified, "unresolved scratch");
        if (fault == 2) check(r.detail.open.csrCommandOutstanding && r.detail.open.writePossiblyCommitted &&
                              m.busy(), "lost command reply");
        if (fault == 3) check(r.detail.attempt.lateReturn() && r.reason == Reason::Clock, "late");
        if (fault == 4 || fault == 9)
            check(r.detail.cleanupError == -6 && r.detail.open.busNotReleased, "cleanup retained");
        if (fault == 5) check(r.reason == Reason::Mismatch, "failed restoration readback");
        if (fault == 6) check(r.reason == Reason::Generation, "reset invalidation");
        if (fault == 7) check(r.controlRead == CoreEffect::Completed && !m.core[0x220], "lost AL");
        if (fault == 8) check(r.detail.attempt.lengthMismatch, "short");
    }
}

// Use one selected point per operation, including the first accepted write
// or consuming command. Never run this fault matrix against a physical port.
void interruptions(Part p) {
    for (const auto& c : cases) {
        if (c.effect == E::Cached || (p.first() && c.id == CaseId::PdiError)) continue;
        for (unsigned fault = 0; fault < 6; ++fault) {
            IrqModel m(p.map);
            CaseBus bus;
            FixtureCases runner(bus,Source::Model,m.port(),p.setup());
            if (c.needsStartup)
                check(runner.run("startup",E::Passive).outcome == O::Simulated, "interrupt setup");
            m.log.clear();
            m.bus.sessions = 0;
            unsigned at = 1;
            if (fault) {
                if (c.id == CaseId::Scratch) at = 7;
                if (c.id == CaseId::DigitalReset) at = 3;
                if (c.id == CaseId::ConsumeAl || c.id == CaseId::Link) at = 2;
                if (c.id == CaseId::Startup) at = 5;
                if (c.id == CaseId::Diagnostics || c.id == CaseId::PdiError) at = 4;
            }
            auto& f = m.fault(at);
            switch (fault) {
            case 0: f.refuse = true; break;
            case 1: f.stopAfter = 2; break;
            case 2: f.lateAfter = 2; break;
            case 3: f.loseAfter = 0; break;
            case 4: f.resetAfter = 2; break;
            case 5: f.releaseAfter = 2; break;
            }
            const auto r = runner.run(c.name,c.effect,{0xFFC,4});
            check(r.outcome == O::Failed && !r.value && r.calls == at && m.log.size() == at &&
                  m.bus.sessions == (fault ? at : 0u) && bus.stopped == (fault != 0), c.name.data());
            if (fault == 0) check(!r.advanceGeneration && clear(r.detail.open), "attempt refused");
            if (fault == 2) check(r.detail.attempt.lateReturn(), "late completion");
            if (fault == 4) check(r.reason == Reason::Generation, "changed generation");
            if (fault == 5) check(r.detail.open.busNotReleased, "failed CS release");
            if (fault == 3 && c.id == CaseId::DigitalReset)
                check(r.advanceGeneration && r.detail.open.writePossiblyCommitted && m.log.back().reset,
                      "lost digital reset reply");
        }
    }
}
} // namespace

int main() {
    for (auto part : parts) {
        baseline(part,20'000'000);
        baseline(part,40'000'000);
        refusals(part);
        faults(part);
        interruptions(part);
    }
    return failures ? 1 : 0;
}
