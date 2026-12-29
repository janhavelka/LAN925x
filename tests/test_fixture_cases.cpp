#include "FixtureCases.h"
#include "StartupCapture.h"
#include "support/IrqModel.h"
#include "support/SpiVectors.h"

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

constexpr std::size_t caseStorageLimit = 512
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    + 32 // Port settings in the wrapper and controller.
#endif
#if defined(LAN925X_ENABLE_EEPROM_EMULATION) && LAN925X_ENABLE_EEPROM_EMULATION
    + 32 // Emulation declarations, selected endpoint and validated generation.
#endif
    ;
static_assert(sizeof(Record) <= 256 && sizeof(FixtureCases) <= caseStorageLimit);

unsigned failures{};
void check(bool valid, const char* message) {
    if (!valid && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device part;
    fixture::Map map;
    bool first() const { return part == Device::Lan9252; }
    bool direct() const { return map.pdi == 0x82; }
    Setup setup(unsigned hz = 0) const {
        if (!hz) hz = direct() ? 10'000'000u : 40'000'000u;
        return {{part, SpiPdi(map.pdi), 0x1234, 3, hz, 40'000'000, true},
                first() ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0},
                true, false, true, true, true, true, 64};
    }
};
constexpr Part parts[]{{Device::Lan9252,fixture::compat52}, {Device::Lan9253,fixture::compat53},
                       {Device::Lan9254,fixture::compat54}};

// Independent commands in wire order for a cold board.
struct Wire {
    bool first, fast, direct{};
    Bytes read(Byte hi, Byte lo) const {
        if (direct) return {3,0x30,lo,0,0,0,255};
        if (!fast) return {3,hi,lo,0,0,0,Byte(first ? 0 : 255)};
        return first ? Bytes{11,hi,lo,0,0,0,0,0} : Bytes{11,hi,lo,4,0,0,0,0,0};
    }
    void core(Frames& frames, unsigned address, Byte width) const {
        if (direct) return frames.push_back(fixture::directFrame(address,width));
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
    Frames diagnostics(bool third = false) const {
        Frames f{read(0,80),read(0,88)};
        core(f,0x140,1); core(f,0x110,2); core(f,0,1); core(f,1,1); core(f,2,2);
        core(f,4,1); core(f,5,1); core(f,6,1); core(f,7,1); core(f,8,2);
        core(f,0xE00,4); core(f,0xE04,4); core(f,0xE08,4);
        core(f,0x130,2); core(f,0x134,2); core(f,0x200,2); core(f,0x210,2);
        core(f,0x204,4); core(f,0x220,4); core(f,0x30C,1); core(f,0x30D,1);
        if (!first) core(f,0x30E,1);
        core(f,0x300,2); core(f,0x308,1); core(f,0x310,1);
        core(f,0x302,2); core(f,0x309,1); core(f,0x311,1);
        if (third) { core(f,0x304,2); core(f,0x30A,1); core(f,0x312,1); }
        core(f,0x110,2);
        return f;
    }
    Frames scratch() const {
        Frames f;
        core(f,0xFFC,4);
        for (const Bytes& data : {Bytes{2,3,0,0x5A,0xED,0xCB,0xA9}, Bytes{2,3,0,0xA5,0x12,0x34,0x56}}) {
            if (direct) f.push_back(fixture::directFrame(0xFFC,4,data.data()+3));
            else f.insert(f.end(), {read(3,4), data, {2,3,4,252,15,4,128}, read(3,4)});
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

// Simulate the owner's reservation and initialization in this generation.
Range initializeScratch(IrqModel& m) {
    m.core[0xFFC] = 0xA5; m.core[0xFFD] = 0x12; m.core[0xFFE] = 0x34; m.core[0xFFF] = 0x56;
    return {0xFFC,4};
}

void campaignStartup(Part p, unsigned hz) {
    const Wire wire{p.first(), hz == 40'000'000};
    for (bool stepped : {false,true}) for (bool mismatch : {false,true}) {
        IrqModel chip(p.map);
        chip.reset();
        auto setup = p.setup(hz);
        if (mismatch) setup.board.siliconRevision = 0x5679;
        StartupCapture trace;
        trace.run(chip.port(),setup.profile,setup.board,stepped,2000);
        auto frames = wire.startup();
        if (mismatch) frames.resize(frames.size()-4);
        check(!trace.invalid && trace.calls && (stepped == (trace.calls > 1)) &&
              trace.count == (p.first() ? 12u : 13u) - unsigned(mismatch) &&
              trace.result.validation.status == (mismatch ? StartupStatus::Mismatch : StartupStatus::Matched),
              "campaign startup result and per-call trace");
        check(chip.log.size() == frames.size(), "capture never rereads a field");
        check(trace.hostCount == 4 && trace.host[0].address == 100 && trace.host[0].raw != 0x87654321 &&
              trace.host[1].address == 100 && trace.host[1].raw == 0x87654321 &&
              trace.host[2].address == 116 && (trace.host[2].raw & 0x08000000) &&
              trace.host[3].address == 80 && trace.host[3].raw == (unsigned(p.map.part) << 16 | 0x1234),
              "preserve ignored first CS and all discovery samples");
        for (unsigned i = 0; i < frames.size() && i < chip.log.size(); ++i)
            check(chip.log[i].requested == frames[i], "startup command or early mismatch boundary");
        for (unsigned i = 0; i < trace.count; ++i) {
            const auto& f = trace.fields[i];
            const auto& command = frames[5 + 4*i];
            check(f.address == (command[3] | command[4] << 8) && f.width == command[5] &&
                  f.raw == (unsigned(chip.core[f.address]) |
                    (f.width == 2 ? unsigned(chip.core[f.address+1]) << 8 : 0u)), "raw little-endian field");
        }
    }
}

void baseline(Part p, unsigned hz, bool third = false) {
    IrqModel m(p.map);
    auto setup = p.setup(hz);
    if (third) {
        setup.board.chipMode = 2;
        m.setStrapInputs(p.first() ? 2 : 0xC2);
        m.readyLowReads = 1;
    }
    m.reset();
    CaseBus bus;
    unsigned observations{};
    m.hooks.observing = [&] {
        ++observations;
        if (p.direct() && !m.log.empty() && m.log.back().requested[0] == 2) m.bus.advance(1);
    };
    FixtureCases runner(bus,Source::Model,m.port(),setup);
    const Wire w{p.first(), hz > 30'000'000, p.direct()};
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
              r.test->pdi == setup.profile.pdi && (!p.direct() || !r.lastCommand) &&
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
    auto startup = w.startup();
    if (third) startup.insert(startup.begin()+3,w.read(0,116));
    run("startup",E::Passive,startup);
    m.advanceTimers(177);
    check(run("free-run",E::Passive,{w.read(0,156)}).value == 177, "free counter");
    check(run("timer",E::Passive,{w.read(0,140),w.read(0,144),w.read(0,88)}).value == 65535,
          "stopped countdown");
    check(run("irq",E::Passive,{w.read(0,84),w.read(0,92),w.read(0,88)}).value == m.status(), "IRQ");
    Frames link;
    w.core(link,7,1); w.core(link,16,2); w.core(link,18,2); w.core(link,256,4); w.core(link,272,2);
    check(run("link",E::Passive,link).value == 1, "loaded link status");
    check(m.requestAl(0x13), "peer AL request");
    m.pdiError(p.direct() ? 4 : 0x28);
    const auto snapshot = w.diagnostics(third);
    check(run("diagnostics",E::Passive,snapshot).value == 1, "pending AL request");
    if (p.first()) {
        const auto prior = observations;
        const auto skipped = runner.run("pdi-error",E::Passive);
        check(skipped.outcome == O::Skipped && skipped.reason == Reason::Unsupported &&
              prior == observations && !skipped.calls, "030E reserved on LAN9252");
    } else check(run("pdi-error",E::Passive,snapshot).value == (p.direct() ? 4u : 0x28u), "53/54 error detail");
    check(m.core[0x220] == 1, "no passive event loss");
    Frames consume;
    w.core(consume,0x120,2);
    const auto al = run("consume-al",E::Consuming,consume);
    check(al.value == 0x13 && al.controlRead == CoreEffect::Completed && !m.core[0x220] &&
          m.log.size() == consume.size() && m.log[p.direct() ? 0 : 2].acknowledged == 1, "one AL acknowledgement");
    const auto idle = run("consume-al",E::Consuming,consume);
    check(idle.value == 0x13 && idle.controlRead == CoreEffect::Completed &&
          m.log.size() == consume.size() && !m.log[p.direct() ? 0 : 2].acknowledged, "read completes even without a request");
    const auto reserved = initializeScratch(m);
    const auto before = m.core;
    const auto ram = run("scratch",E::Reversible,w.scratch(),reserved);
    check(ram.value == 0xA9CBED5A && ram.original == 0x563412A5 &&
          ram.restore == Restore::Verified && m.core == before, "restore including adjacent bytes");
    Frames resetWire{w.read(0,100),w.read(0,116),{2,Byte(p.direct() ? 0x31 : 1),248,1,0,0,0},w.read(0,100),w.read(0,100),w.read(0,116)};
    if (third) {
        m.fault(6).corruptReply = 0; // READY still low on the first recovery poll.
        resetWire.push_back(w.read(0,116));
    }
    const auto reset = run("digital-reset",E::Disruptive,resetWire);
    check(reset.advanceGeneration && !m.freeRun && m.core[0x140] == p.map.pdi, "digital reset reload");
    ++m.generation;
    m.log.clear();
    if (third) m.fault(6) = {};
    check(runner.run("link",E::Passive).reason == Reason::NotReady && m.log.empty(), "reset closes");
    check(runner.run("startup",E::Passive).outcome == O::Simulated, "owner advances then validates");
    m.log.clear();
    check(runner.run("scratch",E::Reversible).reason == Reason::Range && m.log.empty(),
          "startup cannot reassign scratch after reset");
}

void boundaries(Part p) {
    for (const auto time : {std::int64_t{-1}, (std::numeric_limits<std::int64_t>::max)() - 1999}) {
        IrqModel m(p.map);
        m.bus.nowUs = time;
        CaseBus bus;
        FixtureCases runner(bus,Source::Model,m.port(),p.setup());
        const auto r = runner.run("startup",E::Passive);
        check(r.outcome == O::Blocked && r.reason == Reason::Clock && !r.calls &&
              m.log.empty() && bus.stopped && !bus.active, "invalid clock or deadline overflow");
    }
    for (unsigned fault = 0; fault < 7; ++fault) {
        IrqModel m(p.map);
        CaseBus bus;
        FixtureCases runner(bus,Source::Model,m.port(),p.setup());
        unsigned observations{};
        if (!fault) {
            m.hooks.observing = [&] { if (++observations == 2) m.reset(); };
            const auto r = runner.run("startup",E::Passive);
            check(r.outcome == O::Failed && r.reason == Reason::Generation && bus.stopped &&
                  !r.calls && m.log.empty(), "reset before first admission");
            continue;
        }
        check(runner.run("startup",E::Passive).outcome == O::Simulated, "boundary setup");
        m.log.clear();
        const auto reserved = initializeScratch(m);
        const auto original = m.core;
        if (fault == 1) {
            m.bus.advance(10);
            m.hooks.observing = [&] { if (++observations == 2) m.bus.advance(-1); };
        } else if (fault <= 3) {
            m.hooks.observing = [&] {
                // Last DATA completion, driver publication, then case publication.
                if (m.log.size() == 20 && ++observations == 3) {
                    if (fault == 2) m.reset();
                    else m.bus.advance(-1);
                }
            };
        } else if (fault == 4) {
            m.hooks.selected = [&] { if (m.log.size() == 8) runner.cancel(); };
            m.fault(11).releaseAfter = 1;
        } else if (fault == 5) m.elapsed = 496; // Only 16 us left for four more operations.
        else m.fault(12).corruptReply = 42;
        const auto r = runner.run("scratch",E::Reversible,reserved);
        check(r.outcome == O::Failed && !r.value && bus.stopped && !bus.active, "stop at boundary");
        if (fault == 1) check(r.reason == Reason::Clock && m.log.empty(), "clock rollback before CS");
        else if (fault <= 3)
            check(r.calls == 20 && r.detail.code == OperationCode::Success &&
                  r.reason == (fault == 2 ? Reason::Generation : Reason::Clock) &&
                  r.restore == Restore::Unverified && r.original == 0x563412A5, "stale restoration verdict");
        else if (fault == 4)
            check(r.calls == 11 && r.original && r.restore == Restore::Unverified &&
                  r.detail.open.writePossiblyCommitted && r.detail.open.csrCommandOutstanding &&
                  r.detail.open.busNotReleased && r.detail.cleanupError == -6, "cleanup beats cancellation");
        else if (fault == 5)
            check(r.reason == Reason::Clock && r.calls == 4 && r.original &&
                  r.restore == Restore::None && m.core == original,
                  "insufficient time for cleanup, never start pattern write");
        else check(r.reason == Reason::Mismatch && r.calls == 12 && r.restore == Restore::Unverified &&
                   m.core != original, "unexpected pattern stops without a second write");
    }
}

void lostData(Part p) {
    // Drop DATA after the command has completed. Preserve both the physical
    // failure location and the independent core target, even on a lost AL word.
    struct Point {
        const char* name;
        Effect effect;
        unsigned call;
        std::uint32_t command;
    };
    constexpr Point points[]{
        {"startup",E::Passive,8,0x40010140},
        {"link",E::Passive,8,0x40020010},
        {"diagnostics",E::Passive,6,0x40010140},
        {"consume-al",E::Consuming,4,0x40020120},
        {"scratch",E::Reversible,4,0x40040FFC}
    };
    for (const auto& point : points) {
        IrqModel m(p.map);
        m.reset();
        CaseBus bus;
        FixtureCases runner(bus,Source::Model,m.port(),p.setup());
        if (std::string_view(point.name) != "startup")
            check(runner.run("startup",E::Passive).outcome == O::Simulated, "lost data setup");
        m.log.clear();
        m.fault(point.call).loseAfter = 0;
        const auto range = point.effect == E::Reversible ? initializeScratch(m) : Range{};
        const auto r = runner.run(point.name,point.effect,range);
        check(r.outcome == O::Failed && r.reason == Reason::Operation && bus.stopped &&
              !r.value && !r.original && r.calls == point.call && m.log.size() == point.call &&
              r.detail.phase == OperationPhase::CsrData && r.detail.offset == 0x300 &&
              r.lastCommand == point.command && r.escAddress == (point.command & 0xFFFFu) &&
              clear(r.detail.open), point.name);
    }
}

void refusals(Part p) {
    IrqModel m(p.map);
    CaseBus bus;
    unsigned samples{};
    m.hooks.observing = [&] { ++samples; };
    FixtureCases invalid(bus,static_cast<Source>(42),m.port(),p.setup());
    check(invalid.run("startup",E::Passive).reason == Reason::Declaration, "unknown evidence source");
    FixtureCases narrow(bus,Source::Model,m.port(p.first() ? 7 : 8),p.setup());
    check(narrow.run("startup",E::Passive).reason == Reason::Declaration && !bus.stopped,
          "port cannot carry FASTREAD");
    const auto refuse = [&](Setup s, Reason reason) {
        FixtureCases runner(bus,Source::Model,m.port(),s);
        const auto r = runner.run("startup",E::Passive);
        check(r.outcome == O::Blocked && r.reason == reason && !r.calls, "preflight");
    };
    auto s = p.setup(); s.profile.revision.reset(); refuse(s,Reason::Declaration);
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    s = p.setup(); s.profile.lanes = LaneFormat::QuadIo; refuse(s,Reason::Declaration);
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    s = p.setup(); s.profile.setConfig = true; refuse(s,Reason::Declaration);
    s = p.setup();
    s.profile.directWait = DirectWait::Pause;
    s.profile.segments = m.segments(WaitPin::None);
    refuse(s,Reason::Declaration);
#endif
    s = p.setup(); s.board.siliconRevision.reset(); refuse(s,Reason::Declaration);
    s = p.setup(); s.profile.device = {}; refuse(s,Reason::Declaration);
    s = p.setup(); s.profile.externalEepromDefaults = false; refuse(s,Reason::Declaration);
    s = p.setup(); s.profile.pdi = SpiPdi::Direct; s.profile.clockHz = 20'000'000;
    refuse(s,Reason::Declaration);
    s.profile.clockHz = 10'000'000;
    s.profile.device = Device::Lan9252;
    refuse(s,Reason::Declaration);
#if !defined(LAN925X_ENABLE_DIRECT_SPI) || !LAN925X_ENABLE_DIRECT_SPI
    s.profile.device = Device::Lan9253;
    refuse(s,Reason::Declaration);
#endif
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
        if (p.direct()) m.hooks.observing = [&] { m.bus.advance(1); };
        check(runner.run("startup",E::Passive).outcome == O::Simulated, "fault setup");
        m.log.clear();
        m.hooks.selected = [&] {
            check(peer.run("startup",E::Passive).reason == Reason::Busy &&
                  runner.run("irq",E::Passive).reason == Reason::Busy, "one active case");
            if (fault == 0 && m.log.size() == (p.direct() ? 2u : 8u)) runner.cancel();
        };
        const bool al = fault >= 7;
        constexpr unsigned csrCounts[]{16,1,7,8,15,20,9,4,2,3};
        constexpr unsigned directCounts[]{4,1,2,2,4,5,3,1,1,1};
        const auto at = p.direct() ? directCounts[fault] : csrCounts[fault];
        const auto range = al ? Range{} : initializeScratch(m);
        const auto original = m.core;
        if (al) check(m.requestAl(0x12), "seed consuming case");
        switch (fault) {
        case 0: break;
        case 1: m.fault(at).refuse = true; break;
        case 2: m.fault(at).loseAfter = 0; break; // Write CMD accepted.
        case 3: m.fault(at).lateAfter = 1; break;
        case 4: m.fault(at).releaseAfter = 1; break; // Restore CMD.
        case 5: m.fault(at).corruptReply = 42; break;
        case 6: m.fault(at).resetAfter = 1; break;
        case 7: m.fault(at).loseAfter = 0; break; // AL already released.
        case 8: m.fault(at).stopAfter = 3; break;
        case 9: m.fault(at).releaseAfter = 1; break;
        }
        const auto r = al ? runner.run("consume-al",E::Consuming) :
                            runner.run("scratch",E::Reversible,range);
        check(r.calls == at && m.log.size() == r.calls && !bus.active, "stop at fault");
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
        if (fault == 2) check(r.detail.open.csrCommandOutstanding == !p.direct() &&
                              r.detail.open.writePossiblyCommitted && m.busy() == !p.direct() &&
                              (!p.direct() || m.core[0xFFC] == 0x5A), "lost command reply");
        if (fault == 3) check(r.detail.attempt.lateReturn() && r.reason == Reason::Clock, "late");
        if (fault == 4 || fault == 9)
            check(r.detail.cleanupError == -6 && r.detail.open.busNotReleased, "cleanup retained");
        if (fault == 5) check(r.reason == Reason::Mismatch, "failed restoration readback");
        if (fault == 6) check(r.reason == Reason::Generation, "reset invalidation");
        if (fault == 7) check(r.controlRead == (p.direct() ? CoreEffect::Possible : CoreEffect::Completed) &&
                              !m.core[0x220], "lost AL");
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
                if (c.id == CaseId::Scratch) at = p.direct() ? 2 : 7;
                if (c.id == CaseId::DigitalReset) at = 3;
                if (!p.direct() && (c.id == CaseId::ConsumeAl || c.id == CaseId::Link)) at = 2;
                if (c.id == CaseId::Startup) at = 5;
                if (c.id == CaseId::Diagnostics || c.id == CaseId::PdiError) at = p.direct() ? 3 : 4;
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
            const auto range = c.id == CaseId::Scratch ? initializeScratch(m) : Range{};
            const auto r = runner.run(c.name,c.effect,range);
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
        campaignStartup(part,20'000'000);
        campaignStartup(part,40'000'000);
        baseline(part,20'000'000);
        baseline(part,40'000'000);
        baseline(part,40'000'000,true);
        boundaries(part);
        lostData(part);
        refusals(part);
        faults(part);
        interruptions(part);
    }
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto part : fixture::directParts<Part>) {
        baseline(part,10'000'000);
        baseline(part,12'000'000,true);
        refusals(part);
        faults(part);
        interruptions(part);
        IrqModel m(part.map);
        CaseBus bus;
        FixtureCases runner(bus,Source::Model,m.port(),part.setup());
        check(runner.run("startup",E::Passive).outcome == O::Simulated,"direct scratch setup");
        m.log.clear();
        // Exactly 30 us remain at 10 MHz for 32 bytes and four wait ticks.
        m.elapsed = 1970;
        const auto r = runner.run("scratch",E::Reversible,initializeScratch(m));
        check(r.reason == Reason::Clock && r.calls == 1 && r.original == 0x563412A5 &&
              r.restore == Restore::None && m.core[0xFFC] == 0xA5,"refuse before direct modification");
    }
#endif
    return failures ? 1 : 0;
}
