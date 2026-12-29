#include "PramEngine.h"
#include "support/ChipModel.h"

#include <cstdio>
#include <limits>

namespace lan925x {
// Reach the private engine only after actual compatibility startup.
struct ControllerTest { using Engine = Controller::PramEngine; };
} // namespace lan925x

namespace {
using namespace fixture;
using namespace lan925x;
using Engine = ControllerTest::Engine;
using C = OperationCode;
using P = OperationPhase;
using A = AccessState;
using E = CoreEffect;
using D = SmDirection;
using Abort = Controller::FifoAbort;
constexpr std::int64_t deadline = 1000000;
unsigned failures{};
void check(bool pass, const char* message) {
    if (!pass && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    bool first() const { return map.part == 0x9252; }
    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (!first()) b.spiConfiguration = 0;
        return b;
    }
};

struct Rig {
    ChipModel chip;
    Controller owner;
    std::array<Byte, 128> bytes{};
    explicit Rig(Part p, Word hz = 20000000) : chip(p.map),
        // Force one DWORD per grant at every rate for the engine bounds.
        owner(chip.port(9), {p.device, SpiPdi::Compatibility, 0x1234, 3, hz, 80000000, true}, p.board()) {
        chip.elapsed = 0;
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
        for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = static_cast<Byte>(0xA0 + i);
    }
    RamBuffer buffer(bool write) {
        return {write ? nullptr : bytes.data(), write ? bytes.data() : nullptr, bytes.size()};
    }
    detail::PramReply start(Engine& work, bool write, std::size_t length = 4,
                            std::uint16_t limit = 1, std::size_t address = 0x1000) {
        const ManagerSpan sm{0,write ? D::PdiWrite : D::PdiRead,SmMode::Mailbox,
                             static_cast<Word>(address),static_cast<Word>(length)};
        const auto token = owner.bindMapping(sm);
        check(bool(token), "manager binding");
        if (!token) return {};
        return work.start(ImageWindow(*token, sm), {address,length,buffer(write)}, limit);
    }
};

bool flags(const OpenConditions& o, bool fifo, bool buffer, bool write, bool bus = false) {
    return o.fifoEngineActive == fifo && o.bufferPossiblyOpened == buffer &&
           o.writePossiblyCommitted == write && o.busNotReleased == bus &&
           !o.csrCommandOutstanding && !o.transferNotRetired;
}

Bytes readFrame(Part p, bool fast, Byte high, Byte low) {
    if (!fast) return {3,high,low,0,0,0,static_cast<Byte>(p.first() ? 0 : 255)};
    if (p.first()) return {11,high,low,0,0,0,0,0};
    return {11,high,low,4,0,0,0,0,0};
}

void frames(Part p, Word hz, bool write) {
    Rig rig(p,hz);
    auto& chip = rig.chip;
    for (unsigned i = 1; i < 6; ++i) chip.ram[i] = static_cast<Byte>(10 + i);
    const bool fast = hz > 30000000;
    const Byte cmd = write ? 20 : 12;
    const auto status = readFrame(p,fast,3,cmd);
    const auto data = readFrame(p,fast,0,0);
    const Bytes expected[]{
        status, {2,3,static_cast<Byte>(cmd-4),1,16,5,0}, {2,3,cmd,0,0,0,128},
        status, write ? Bytes{2,0,32,0,160,161,162} : data,
        status, write ? Bytes{2,0,32,163,164,0,0} : data, status};
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,write,5,1,0x1001);
    check(r.detail.code == C::Pending && r.detail.phase == P::FifoLaunch &&
          flags(r.detail.open,true,!write,false) && r.hostBytes == 0 && !r.coreBytes &&
          r.possibleBytes == (write ? 0u : 5u) && chip.bus.sessions == 3, "launch and bounds");
    for (unsigned i = 1; i <= 2; ++i) {
        r = work.check();
        check(r.detail.code == C::Pending && flags(r.detail.open,true,true,write) &&
              r.detail.phase == P::FifoData && r.hostWords == i && r.hostBytes == (i == 1 ? 3u : 5u) &&
              r.coreBytes == (write ? (i == 1 ? 0u : 3u) : 5u) &&
              chip.bus.sessions == 3 + 2*i, "fresh status then one DWORD");
    }
    r = work.check();
    check(r.detail.code == C::Success && r.detail.phase == P::FifoComplete &&
          r.detail.operation == (write ? Operation::PramWrite : Operation::PramRead) &&
          r.address == 0x1001 && r.length == 5 && r.coreBytes == 5 && r.hostBytes == 5 &&
          r.opened == E::Completed && r.closed == E::Completed && flags(r.detail.open,false,false,false) &&
          r.lastCommand == (write ? 0x1001u : 0u) && rig.owner.state() == A::Ready &&
          r.detail.attempts == 8 && chip.bus.sessions == 8 && chip.log.size() == 8, "confirmed idle");
    if (chip.log.size() != 8) return;
    std::size_t total{};
    for (unsigned i = 0; i < 8; ++i) {
        const auto& s = chip.log[i];
        total += expected[i].size();
        check(s.requested == expected[i] && s.miso.size() == expected[i].size() &&
              s.reported.received == s.miso.size() && s.clocked == s.miso.size() && s.released &&
              s.error == Error::None && s.deadline == deadline && s.launched == (i == 2) &&
              s.staged == (i == 1) && s.completed == (i == 6), "exact MOSI, RX and CS");
    }
    check(r.detail.sent == total && r.detail.received == total && chip.ram[0] == 4 &&
          chip.ram[6] == 4 && rig.bytes[5] == 165, "framing totals and guards");
    for (unsigned i = 0; i < 5; ++i)
        check(write ? chip.ram[i+1] == 160+i : rig.bytes[i] == 11+i, "valid byte lanes");
}

void credits(Part p) {
    Rig rig(p);
    auto& chip = rig.chip;
    auto& f = chip.reader;
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,false,72,2);
    check(f.coreBytes == 64 && !r.hostBytes && r.opened == E::Possible &&
          r.closed == E::None, "prefetch stops before last byte");
    f.stall = true;
    for (unsigned i = 0; i < 16; ++i) {
        r = work.check();
        check(r.detail.code == C::Pending && r.hostWords == i+1 &&
              r.lastCommand == (0x80001001u - 256*i), "sixteen through one");
    }
    r = work.check();
    check(r.lastCommand == 0x80000000u && r.detail.phase == P::FifoCredits &&
          r.detail.code == C::Pending && chip.bus.sessions == 36 && f.hostWords == 16,
          "zero credits never pop");
    f.stall = false;
    r = work.check();
    check(r.lastCommand == 0x80000201u && r.hostWords == 17 && r.coreBytes == 72 &&
          r.closed == E::Completed, "two credits after stall");
    check(work.check().hostWords == 18 && work.check().detail.code == C::Success &&
          chip.bus.sessions == 41, "completion after last pop");
}

void reject(Part p, bool write) {
    Rig rig(p);
    auto& chip = rig.chip;
    Engine work(rig.owner,deadline);
    const ScratchWindow region{0x1000,4096,write ? D::PdiWrite : D::PdiRead};
    const auto b = rig.buffer(write);
    constexpr auto big = (std::numeric_limits<std::size_t>::max)();
    for (auto span : {RamSpan{0xFFF,1,b},RamSpan{0x1000,0,b},RamSpan{0x1FFF,2,b},
                      RamSpan{0x1000,big,b},RamSpan{big,4,b},RamSpan{0x1000,4,rig.buffer(!write)}})
        check(work.start(region,span,1).detail.code == C::InvalidRequest, "invalid span");
    // Include the attempted span in the declaration to exercise the FIFO limit.
    for (auto span : {RamSpan{0x1FFF,2,b},RamSpan{0x2000,1,b}})
        check(work.start(ScratchWindow{span.address,span.length,region.direction},span,1).detail.code ==
              C::InvalidRequest, "lower window stops before 2000");
    for (auto span : {RamSpan{0x2FFF,2,b},RamSpan{0x3000,1,b},RamSpan{0x2000,big,b}}) {
        const ScratchWindow upper{span.address,span.length,region.direction,FifoWindow::ExtendedUnverified};
        check(work.start(upper,span,1).detail.code == C::InvalidRequest, "invalid extended window");
    }
    check(!fitsFifoWindow(p.device,FifoWindow::ExtendedUnverified,0x2000,big),
          "overflow refused independently of buffer capacity");
    check(work.start(region,{0x1000,4,b},0).detail.code == C::InvalidRequest &&
          Abort(rig.owner).start(deadline,1).detail.code == C::InvalidRequest &&
          chip.log.empty() && !chip.bus.sessions, "no polls or unresolved engine, no traffic");
    // Six full-duplex seven-byte frames at 20 MHz require 16.8 us.
    Engine shortTime(rig.owner,chip.bus.nowUs + 17);
    check(shortTime.start(region,{0x1000,4,b},1).detail.code == C::Deadline &&
          chip.log.empty() && rig.owner.state() == A::Ready, "reserve through completion before CS");
    for (Word bad : {0x80001101u,0x80001F01u,0x80000100u,0x80000001u,
                     0x40000000u,0u,0x1001u,0x80000201u}) {
        Rig other(p);
        other.chip.fault(4).corruptReply = bad;
        Engine invalid(other.owner,deadline);
        (void)other.start(invalid,write);
        const auto r = invalid.check();
        check(r.detail.code == C::Invalidated && r.detail.open.fifoEngineActive &&
              r.lastCommand == bad && other.chip.bus.sessions == 4 &&
              !other.chip.reader.hostWords && !other.chip.writer.hostWords,
              "impossible count, flag, idle space or lost BUSY");
    }
}

void unowned(Part p, bool write) {
    for (bool atEntry : {true,false}) {
        for (Word status : {0x101u,0x80000000u,0xC0000000u,0xFFFFFFFFu}) {
            if (!atEntry && !(status & 0x40000000u)) continue; // Unexpected ABORT only.
            Rig rig(p);
            auto& chip = rig.chip;
            const auto exchanges = atEntry ? 1u : 4u;
            chip.fault(exchanges).corruptReply = status;
            Engine work(rig.owner,deadline);
            auto r = rig.start(work,write);
            if (!atEntry) r = work.check();
            check(r.detail.code == (atEntry && status != 0x101u ? C::Busy : C::Invalidated) &&
                  r.lastCommand == status && r.detail.open.fifoEngineActive &&
                  chip.bus.sessions == exchanges && !chip.log.front().staged,
                  "unexpected command at entry or abort during transfer");
            check(Abort(rig.owner).start(deadline,1).detail.code == C::InvalidRequest &&
                  rig.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
                  chip.log.size() == exchanges, "no abort or restart with unknown ownership");
            chip.reset();
            check(rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success,
                  "external reset restores discovery");
        }
    }
}

void abandonedAbort(Part p, bool write) {
    Rig rig(p);
    {
        Engine work(rig.owner,deadline);
        check(rig.start(work,write).detail.code == C::Pending, "abandon after launch");
    }
    {
        Abort abort(rig.owner);
        check(abort.start(deadline,1).detail.code == C::Pending, "abandon before idle confirmation");
    }
    check(Abort(rig.owner).start(deadline,1).detail.code == C::InvalidRequest &&
          rig.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
          rig.chip.log.size() == 4, "no replay or discovery after abandoned abort");
    rig.chip.reset();
    check(rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success,
          "external reset after abandoned abort");
}

void backwardProgress(Part p, bool write) {
    Rig rig(p);
    auto& chip = rig.chip;
    const auto at = write ? 8u : 6u;
    chip.fault(at).corruptReply = write ? 0x80000E01u : 0x80000101u;
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,write,12);
    r = work.check();
    if (write) r = work.check();
    check(r.coreBytes == (write ? 4u : 12u), "known progress before inconsistent count");
    r = work.check();
    check(r.detail.code == C::Invalidated && r.detail.phase == P::FifoCredits &&
          r.detail.open.fifoEngineActive && r.coreBytes == (write ? 4u : 12u) &&
          r.hostWords == (write ? 2u : 1u) && chip.bus.sessions == at,
          "plausible credits cannot reverse a prior core transfer");
}

void lostPop(Part p) {
    Rig rig(p);
    auto& chip = rig.chip;
    chip.fault(5).loseAfter = 0;
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,false,64,1,0x1001);
    check(chip.reader.coreBytes == 63 && r.possibleBytes == 63 && r.closed == E::None,
          "unaligned prefill stops one byte short");
    r = work.check();
    check(r.detail.code == C::LengthMismatch && r.detail.phase == P::FifoData &&
          !r.hostBytes && r.coreBytes == 63 && r.possibleBytes == 64 &&
          r.opened == E::Completed && r.closed == E::Possible &&
          flags(r.detail.open,true,true,false) && chip.reader.hostWords == 1 &&
          chip.reader.coreBytes == 64 && chip.bus.sessions == 5,
          "lost pop permits refill and possible last-byte access");
    Abort abort(rig.owner);
    check(abort.start(deadline,1).detail.code == C::Pending, "abort after lost pop");
    const auto done = abort.check();
    check(done.detail.code == C::Success && flags(done.detail.open,false,true,false) &&
          chip.bus.sessions == 7 && chip.reader.coreBytes == 64, "abort preserves refill effects");
}

void frozen(Part p, bool write) {
    Rig rig(p);
    auto& chip = rig.chip;
    auto& f = write ? chip.writer : chip.reader;
    f.stall = true;
    f.holdCompletion = true;
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,write,write ? 68 : 4,3);
    if (write) {
        for (unsigned i = 0; i < 16; ++i) r = work.check();
        check(f.words.size() == 16 && !f.coreBytes && r.hostBytes == 64, "queued writes");
    }
    const auto at = chip.bus.sessions;
    for (unsigned i = 1; i <= 3; ++i) {
        r = work.check();
        check(r.detail.code == (i == 3 ? C::NotReady : C::Pending) &&
              r.lastCommand == 0x80000000u && r.detail.attempts == at+i,
              "three zero credit polls");
    }
    check(chip.bus.nowUs == 10 && chip.bus.sessions == (write ? 38u : 6u) &&
          work.check().detail.code == C::InvalidRequest && chip.log.size() == at+3,
          "fixed ceiling on frozen clock");

    // Force the last permitted poll for both data and completion. A
    // write initially has all 16 slots, so stall only its completion.
    Rig other(p);
    auto& model = other.chip;
    auto& q = write ? model.writer : model.reader;
    q.stall = !write;
    q.holdCompletion = true;
    Engine second(other.owner,deadline);
    r = other.start(second,write,4,3);
    if (!write) {
        (void)second.check();
        (void)second.check();
        q.stall = false;
    }
    r = second.check();
    check(r.hostBytes == 4 && r.detail.code == C::Pending, "last host word cannot finish");
    for (unsigned i = 0; i < 3; ++i) r = second.check();
    check(r.detail.code == C::NotReady && r.detail.phase == P::FifoComplete &&
          r.detail.attempts == (write ? 8u : 10u) && r.detail.open.fifoEngineActive &&
          model.bus.sessions == r.detail.attempts, "completed data with BUSY stuck");
    q.holdAbort = true;
    Abort abort(other.owner);
    auto a = abort.start(deadline,3);
    for (unsigned i = 0; i < 3; ++i) a = abort.check();
    check(a.detail.code == C::NotReady && a.detail.attempts == 4 && a.detail.open.fifoEngineActive &&
          model.bus.sessions == (write ? 12u : 14u) && q.aborting, "abort never self clears");
    check(abort.start(deadline,3).detail.code == C::InvalidRequest &&
          other.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
          model.bus.sessions == (write ? 12u : 14u), "no replay or bypass after failed abort");
    model.reset();
    check(other.owner.startup(deadline,{2,1,1}).detail.code == C::Success, "reset and revalidate");
}

void recovery(Part p, bool write) {
    Rig rig(p), peer(p);
    auto& chip = rig.chip;
    const auto lost = write ? 5u : 3u;
    chip.fault(lost).loseAfter = 0;
    chip.fault(lost).report = SpiTransfer{0,0,-5,0,ClockActivity::Unknown};
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,write,64);
    if (write) r = work.check();
    check(r.detail.code == C::TransferError && r.detail.attempts == lost &&
          r.detail.nativeError == -5 && r.detail.attempt.received == 0 &&
          !r.hostBytes && !r.coreBytes && r.possibleBytes == (write ? 4u : 64u) &&
          r.opened == E::Possible && r.closed == (write ? E::None : E::Possible) &&
          flags(r.detail.open,true,true,true) && chip.bus.sessions == lost,
          "lost system write, possible first or last access, zero known payload");
    check(write ? chip.writer.coreBytes == 4 && chip.ram[0] == 160 :
                  chip.reader.coreBytes == 64 && !chip.reader.hostWords, "effect independent of reply");
    check(peer.owner.state() == A::Ready && !peer.chip.bus.sessions &&
          rig.owner.state() == A::Uncertain &&
          rig.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
          rig.owner.readUserRam(0,1,deadline,1).detail.code == C::NotReady &&
          chip.bus.sessions == lost, "binding closed and peer unaffected");
    Abort abort(rig.owner);
    const auto a = abort.start(deadline,1);
    check(a.detail.code == C::Pending && a.detail.attempts == 1 &&
          a.direction == (write ? FifoDirection::Write : FifoDirection::Read) &&
          flags(a.detail.open,true,true,true), "abort chosen by failed direction");
    const auto done = abort.check();
    const Byte cmd = write ? 20 : 12;
    check(done.detail.code == C::Success && flags(done.detail.open,false,true,true) &&
          done.detail.operation == Operation::FifoAbort && done.detail.phase == P::FifoAbort &&
          done.detail.attempts == 2 && done.detail.received == 14 && done.detail.sent == 14 &&
          chip.bus.sessions == lost+2 && chip.log[lost].requested == Bytes{2,3,cmd,0,0,0,64} &&
          chip.log.back().requested == readFrame(p,false,3,cmd) && !chip.writer.busy &&
          !chip.reader.busy && chip.reader.words.empty() && rig.owner.state() == A::Uncertain,
          "verified abort clears only FIFO flag");
    check(write ? chip.ram[0] == 160 && chip.ram[3] == 163 && chip.ram[4] == 4 :
                  chip.reader.coreBytes == 64, "abort cannot undo a transfer");
    check(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success, "new startup after abort");
}

void maximumWait(Part p, bool write) {
    Rig rig(p);
    auto& chip = rig.chip;
    auto& fifo = write ? chip.writer : chip.reader;
    fifo.stall = true;
    fifo.holdCompletion = true;
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,write,68,3);
    fixture::Session step{};
    for (unsigned word = 1; word <= 17; ++word) {
        if (!write || word > 16) {
            for (unsigned i = 0; i < 2; ++i) {
                r = work.check();
                check(r.detail.code == C::Pending && r.detail.phase == P::FifoCredits &&
                      r.hostWords == word-1, "no credit until third poll");
            }
            fifo.stall = false;
            chip.advanceFifo(write,step,1);
            fifo.stall = true;
        }
        r = work.check();
        check(r.detail.code == C::Pending && r.hostWords == word, "one grant per word");
    }
    for (unsigned i = 0; i < 3; ++i) r = work.check();
    check(r.detail.code == C::NotReady && r.detail.phase == P::FifoComplete &&
          chip.bus.nowUs == 10 && chip.bus.sessions == (write ? 42u : 74u) &&
          r.detail.attempts == chip.bus.sessions && r.hostBytes == 68 &&
          r.coreBytes == (write ? 4u : 68u), "tight 17-word frozen-clock bound");
}

enum class FaultKind { Refuse, Short, Lost, Late, Reset, Release, Combined };
void inject(Fault& f, FaultKind kind) {
    switch (kind) {
    case FaultKind::Refuse: f.refuse = true; break;
    case FaultKind::Short: f.stopAfter = 6; break;
    case FaultKind::Lost: f.loseAfter = 0; break;
    case FaultKind::Late: f.lateAfter = 7; break;
    case FaultKind::Reset: f.resetAfter = 7; break;
    case FaultKind::Release: f.releaseAfter = 7; break;
    case FaultKind::Combined:
        f.loseAfter = 0;
        f.report = SpiTransfer{0,0,-5,-6,ClockActivity::Unknown};
        f.releaseAfter = f.lateAfter = f.resetAfter = 7;
        break;
    }
}

void faults(Part p, bool write, bool aborting) {
    for (unsigned i = 1; i <= (aborting ? 2u : 6u); ++i) {
        for (auto k : {FaultKind::Refuse,FaultKind::Short,FaultKind::Lost,FaultKind::Late,
                       FaultKind::Reset,FaultKind::Release,FaultKind::Combined}) {
            Rig rig(p);
            auto& chip = rig.chip;
            const auto prior = aborting ? 3u : 0u;
            inject(chip.fault(prior+i),k);
            OperationResult d{};
            if (aborting) {
                {
                    Engine abandoned(rig.owner,deadline);
                    (void)rig.start(abandoned,write);
                    check(Abort(rig.owner).start(deadline,1).detail.code == C::Busy,
                          "no abort while owned");
                }
                Abort abort(rig.owner);
                d = abort.start(deadline,1).detail;
                if (d.code == C::Pending) d = abort.check().detail;
                check(abort.check().detail.code == C::InvalidRequest, "abort terminated");
            } else {
                Engine work(rig.owner,deadline);
                d = rig.start(work,write).detail;
                for (unsigned n = 0; n < 2 && d.code == C::Pending; ++n) d = work.check().detail;
                check(work.check().detail.code == C::InvalidRequest, "operation terminated");
            }
            const bool refused = k == FaultKind::Refuse;
            const bool both = k == FaultKind::Combined;
            const bool launched = i > 3 || (i == 3 && !refused);
            const bool pushed = write && (i > 5 || (i == 5 && !refused));
            const bool systemWrite = !refused && (aborting ? i == 1 : i == 2 || i == 3);
            const bool release = both || k == FaultKind::Release;
            const auto code = refused || both ? C::TransferError :
                k == FaultKind::Reset ? C::Invalidated : release ? C::CleanupError :
                k == FaultKind::Late ? C::Deadline : C::LengthMismatch;
            check(d.code == code && d.attempts == i && chip.log.size() == prior+i &&
                  chip.bus.sessions == prior+i-(refused ? 1u : 0u) &&
                  d.nativeError == (refused ? -9 : both ? -5 : 0) && d.cleanupError == (release ? -6 : 0) &&
                  d.attempt.lateReturn() == (both || k == FaultKind::Late) &&
                  d.attempt.generationChanged == (both || k == FaultKind::Reset) &&
                  flags(d.open,aborting || launched,write ? pushed : aborting || launched,
                        systemWrite || pushed,release), "fault stops at first failure with all flags");
            if (release) chip.release();
        }
    }
}

void scratch(Part p, bool write) {
    for (unsigned base : {0x1FFFu,0x2000u,0x2FFFu}) {
        Rig rig(p);
        auto& chip = rig.chip;
        Engine work(rig.owner,deadline);
        const bool upper = base >= 0x2000;
        const ScratchWindow region{base,1,write ? D::PdiWrite : D::PdiRead,
            upper ? FifoWindow::ExtendedUnverified : FifoWindow::Lower};
        if (!write) chip.ram.at(base-0x1000) = 0x5C;
        auto r = work.start(region,{base,1,rig.buffer(write)},1);
#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
        const bool allowed = !p.first();
#else
        const bool allowed = false;
#endif
        if (upper && !allowed) {
            check(r.detail.code == C::InvalidRequest && chip.log.empty(), "upper window gate");
            continue;
        }
        check(r.detail.code == C::Pending && flags(r.detail.open,true,false,false), "scratch launch");
        r = work.check();
        check(r.hostBytes == 1 && flags(r.detail.open,true,false,write), "single scratch byte");
        r = work.check();
        check(r.detail.code == C::Success && chip.bus.sessions == 6 &&
              r.opened == E::None && r.closed == E::None &&
              chip.ram[base-0x1001] == 4 && (write ? chip.ram[base-0x1000] == 160 : rig.bytes[0] == 0x5C),
              "scratch at window limit without handshake");
    }
}

void delayedWrite(Part p) {
    Rig rig(p);
    auto& chip = rig.chip;
    chip.writer.stall = true;
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,true,4,2);
    r = work.check();
    check(r.hostBytes == 4 && r.coreBytes == 0 && chip.ram[0] == 4 &&
          r.closed == E::Possible, "FIFO accepted but core unchanged");
    r = work.check();
    check(r.lastCommand == 0x80000F01 && r.detail.code == C::Pending && !r.coreBytes,
          "one queued write despite free space");
    chip.writer.stall = false;
    r = work.check();
    check(r.detail.code == C::Success && r.coreBytes == 4 && chip.ram[0] == 160 &&
          chip.bus.sessions == 7, "final core transfer releases BUSY");
}

void restart(Part p, bool closed) {
    Rig rig(p);
    auto& owner = rig.owner;
    const ManagerSpan sm{0,D::PdiWrite,SmMode::Mailbox,0x1000,4};
    const auto token = owner.bindMapping(sm);
    check(bool(token), "restart binding");
    if (!token) return;
    const ImageWindow window(*token, sm);
    const RamSpan first{0x1000,closed ? 4u : 1u,rig.buffer(true)};
    Engine prior(owner,deadline);
    check(prior.start(window,first,1).detail.code == C::Pending &&
          prior.check().hostWords == 1 && prior.check().detail.code == C::Success, "initial span");
    const auto next = owner.planSpan(window,first);
    check(bool(next), "successor");
    if (!next) return;
    const RamSpan whole{0x1000,4,rig.buffer(true)};
    rig.chip.fault(7).refuse = true;
    Engine refused(owner,deadline);
    const auto stopped = refused.start(*next,whole,1);
    check(stopped.detail.code == C::TransferError &&
          flags(stopped.detail.open,false,!closed,false), "restart refusal retains previous obligation");
    {
        Engine abandoned(owner,deadline);
        const auto started = abandoned.start(*next,whole,1);
        check(started.detail.code == C::Pending && flags(started.detail.open,true,!closed,false),
              "restart before first push");
    }
    Abort abort(owner);
    auto a = abort.start(deadline,1);
    check(a.detail.code == C::Pending && !a.lastCommand, "first abort");
    a = abort.check();
    check(a.detail.code == C::Success && flags(a.detail.open,false,!closed,false) &&
          a.lastCommand == 0x1001, "abort preserves prior buffer state");
    check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "revalidate after write abort");
    {
        Engine read(owner,deadline);
        (void)rig.start(read,false);
    }
    a = abort.start(deadline,1);
    check(a.detail.code == C::Pending && !a.lastCommand && a.direction == FifoDirection::Read,
          "second abort starts with no sample");
    rig.chip.fault(rig.chip.log.size()+1).loseAfter = 0;
    a = abort.check();
    check(a.detail.code == C::LengthMismatch && !a.lastCommand && flags(a.detail.open,true,true,false),
          "no stale write sample after read abort poll failure");
}

void invalidation(Part p, bool write) {
    Rig rig(p);
    auto& chip = rig.chip;
    Engine work(rig.owner,deadline);
    auto r = rig.start(work,write);
    chip.hooks.observing = [&] {
        if (chip.bus.sessions == 4) rig.owner.revokeMappings();
        check(work.check().detail.code == C::Busy, "no reentry");
    };
    r = work.check();
    chip.hooks.observing = {};
    check(r.detail.code == C::Invalidated && chip.bus.sessions == 4 &&
          !r.hostWords && rig.owner.state() == A::Uncertain, "remap stops before data");
    chip.reset();
    Abort abort(rig.owner);
    check(abort.start(deadline,1).detail.code == C::Invalidated && chip.bus.sessions == 4,
          "never abort across reset");
}

} // namespace

int main() {
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        credits(p);
        lostPop(p);
        delayedWrite(p);
        restart(p,false);
        restart(p,true);
        for (bool write : {false,true}) {
            for (Word hz : {20000000u,40000000u,80000000u}) frames(p,hz,write);
            scratch(p,write);
            reject(p,write);
            unowned(p,write);
            abandonedAbort(p,write);
            backwardProgress(p,write);
            frozen(p,write);
            maximumWait(p,write);
            recovery(p,write);
            faults(p,write,false);
            faults(p,write,true);
            invalidation(p,write);
        }
    }
    return failures ? 1 : 0;
}
