#include <LAN925x/Controller.h>
#include "support/SpiVectors.h"

#include <cstdio>
#include <functional>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using S = DcSource;
using C = OperationCode;
using A = AccessState;
using Effect = CoreEffect;
using Work = Controller::DcRead;
using Local32 = LocalTime<Word>;
using Local64 = LocalTime<std::uint64_t>;
using System32 = SystemTime<Word>;
using System64 = SystemTime<std::uint64_t>;
using Event = ChipModel::BufferEvent;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
static_assert(!std::is_invocable_v<std::minus<>, Local32, System32> &&
              !std::is_invocable_v<std::minus<>, System64, Local64> &&
              !std::is_invocable_v<std::plus<>, Local64, System32>);
static_assert(sizeof(Local32::ns) == 4 && sizeof(System32::ns) == 4);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool first() const { return map.part == 0x9252; }
};

struct Rig {
    ChipModel chip;
    ParitySetup setup;
    Controller owner;
    Work work{owner};
    explicit Rig(Part p, Word hz = 0) : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz),
              p.first() ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0}),
        owner(setup.port,setup.spi,setup.board) {
        chip.elapsed = 0;
        check(work.start(S::System,deadline,1).detail.code == C::NotReady && chip.log.empty(), "closed");
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
    }

    DcResult finish(DcResult r) {
        for (unsigned i = 0; i < 32 && r.detail.code == C::Pending; ++i) {
            const auto prior = r.detail.attempts;
            Work competitor(owner);
            check(!r.sample && owner.state() == A::Validating &&
                  work.start(S::System,deadline,1).detail.code == C::Busy &&
                  competitor.start(S::SystemLow,deadline,1).detail.code == C::Busy,
                  "exclusive without partial samples");
            r = work.check();
            check(r.detail.attempts - prior <= 2, "bounded check");
        }
        check(r.detail.code != C::Pending, "bounded operation");
        return r;
    }

    DcResult run(S source, std::uint16_t limit = 1) {
        auto r = work.start(source,deadline,limit);
        check(r.detail.attempts <= 2, "bounded start");
        return finish(r);
    }
};

template<class T>
bool timeIs(const DcResult& r, std::uint64_t ns) {
    const auto* t = r.sample ? std::get_if<T>(&r.sample->value) : nullptr;
    return t && t->ns == ns;
}

struct Vector {
    S source;
    Byte offsets[3];
    unsigned commands{1};
    Byte width{4};
    bool snapshot{};
};
constexpr Vector vectors[]{
    {S::System,{0x10,0x14},2,4,true}, {S::SystemLow,{0x10},1,4,true},
    {S::Receive0,{0}}, {S::Receive1,{4}}, {S::Receive2,{8}},
    {S::Processing,{0x1C,0x18,0x1C},3},
    {S::EcatBufferChange,{0xF0},1,4,true}, {S::PdiBufferStart,{0xF8},1,4,true},
    {S::PdiBufferChange,{0xFC},1,4,true}, {S::TimeDifference,{0x2C}},
    {S::SpeedDifference,{0x32},1,2}
};

std::vector<Bytes> wire(Part p, Word hz, Vector v, unsigned polls) {
    const auto read = [&](Byte lo) {
        if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    std::vector<Bytes> frames;
    for (unsigned i = 0; i < v.commands; ++i) {
        if (p.map.pdi == 0x82) {
            frames.push_back(directFrame(0x900u+v.offsets[i],v.width));
            continue;
        }
        frames.push_back(read(4));
        frames.push_back({2,3,4,v.offsets[i],9,v.width,192});
        for (unsigned j = 0; j < polls; ++j) frames.push_back(read(4));
        frames.push_back(read(0));
    }
    return frames;
}

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == cs;
}

void transcript(Part p, Word hz, Vector v) {
    Rig rig(p,hz);
    auto& m = rig.chip;
    m.busyReads = 1;
    m.systemNs = 0xFEDCBA9876543210ULL;
    m.captureReceive({0xFFFF0001,2,0x80000003},0xCDAB000400000005ULL);
    check(m.activateManager(1,0xC1), "peer activates both latch routes");
    m.bufferEvent(1,Event::EcatChange,0xFF000006);
    m.bufferEvent(1,Event::PdiStart,0xFF000007);
    m.bufferEvent(1,Event::PdiChange,0xFF000008);
    const auto r = rig.run(v.source,2);
    const auto& d = r.detail;
    const auto frames = wire(p,hz,v,2);
    check(d.operation == Operation::DcRead && d.code == C::Success && d.attempts == frames.size() &&
          m.bus.sessions == frames.size() && m.log.size() == frames.size() && flags(d.open) &&
          r.address == 0x900 + v.offsets[v.commands-1] &&
          (p.map.pdi == 0x82 ? !r.lastCommand : r.lastCommand == (0x40000000u | (Word{v.width} << 16) | r.address)) &&
          r.snapshotRead == (v.snapshot ? Effect::Completed : Effect::None) &&
          r.sample && r.sample->source == v.source && r.sample->generation == m.generation,
          "source, generation, target and maximum CS count");
    std::size_t n{}, bytes{};
    for (const auto& frame : frames) {
        if (n >= m.log.size()) break;
        const auto& s = m.log[n++];
        bytes += frame.size();
        check(s.requested == frame && s.miso.size() == frame.size() && s.clocked == frame.size() &&
              s.reported.received == frame.size() && s.released && s.deadline == deadline &&
              s.error == Error::None && !s.coreWrite && !s.acknowledged, "exact frame and RX");
    }
    check(d.sent == bytes && d.received == bytes && m.changedManagers == 2 && m.core[0x220] == 16 &&
          m.systemLatches == (v.offsets[0] == 16 ? 1u : 0u), "aggregate bytes and latch effects");
    switch (v.source) {
    case S::System: check(timeIs<System64>(r,m.systemNs), "full time"); break;
    case S::SystemLow: check(timeIs<System32>(r,0x76543210), "low word only"); break;
    case S::Receive0: check(timeIs<Local32>(r,0xFFFF0001), "port 0"); break;
    case S::Receive1: check(timeIs<Local32>(r,2), "port 1"); break;
    case S::Receive2: check(timeIs<Local32>(r,0x80000003), "port 2"); break;
    case S::Processing: check(timeIs<Local64>(r,0xCDAB000400000005ULL), "processing"); break;
    case S::EcatBufferChange: check(timeIs<Local32>(r,0xFF000006), "ECAT change"); break;
    case S::PdiBufferStart: check(timeIs<Local32>(r,0xFF000007), "PDI start"); break;
    case S::PdiBufferChange: check(timeIs<Local32>(r,0xFF000008), "PDI change"); break;
    default: break; // Decoded below with both signs.
    }
}

void differences(Part p) {
    Rig rig(p);
    for (Word sign : {0u,0x80000000u}) for (Word magnitude : {0u,0x12345678u,0x7FFFFFFFu}) {
        const auto bits = sign | magnitude;
        for (unsigned i = 0; i < 4; ++i) rig.chip.core[0x92C+i] = Byte(bits >> (8*i));
        const auto r = rig.run(S::TimeDifference);
        const auto* diff = r.sample ? std::get_if<SystemTimeDifference>(&r.sample->value) : nullptr;
        check(diff && diff->raw == bits && diff->magnitudeNs() == magnitude &&
              diff->localCopySmaller == (sign ? p.first() : !p.first()), "part-specific sign");
    }
    for (int counts : {-32768,-1,0,1,32767}) {
        const auto bits = static_cast<std::uint16_t>(counts);
        rig.chip.core[0x932] = Byte(bits);
        rig.chip.core[0x933] = Byte(bits >> 8);
        const auto r = rig.run(S::SpeedDifference);
        const auto* diff = r.sample ? std::get_if<SpeedDifference>(&r.sample->value) : nullptr;
        check(diff && diff->raw == bits && diff->counts() == counts, "signed counts");
    }
}

void buffers(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    const unsigned last = p.first() ? 3 : 7;
    const auto inject = [&](unsigned i, Word t) {
        m.bufferEvent(i,Event::EcatChange,t);
        m.bufferEvent(i,Event::PdiStart,t+1);
        m.bufferEvent(i,Event::PdiChange,t+2);
    };
    check(m.configureBuffer(0,0x1000,2,false,true) && m.configureBuffer(last,0x1010,2,false,false),
          "two different managers");
    inject(0,10);
    check(timeIs<Local32>(rig.run(S::EcatBufferChange),0) &&
          timeIs<Local32>(rig.run(S::PdiBufferStart),0) &&
          timeIs<Local32>(rig.run(S::PdiBufferChange),0), "both routes off by default");
    check(m.activateManager(0,0x41) && m.activateManager(last,0x81), "independent latch bits");
    inject(0,20);
    check(timeIs<Local32>(rig.run(S::PdiBufferStart),0) &&
          timeIs<Local32>(rig.run(S::PdiBufferChange),0), "ECAT enable leaves both PDI times alone");
    inject(last,30);
    check(timeIs<Local32>(rig.run(S::EcatBufferChange),20) &&
          timeIs<Local32>(rig.run(S::PdiBufferStart),31) &&
          timeIs<Local32>(rig.run(S::PdiBufferChange),32) && m.core[0x220] == 16, "shared registers");
    auto a = rig.owner.consumeActivation(0,deadline,1).activation;
    auto b = rig.owner.consumeActivation(last,deadline,1).activation;
    check(a && a->latchEcat() && !a->latchPdi() && b && !b->latchEcat() && b->latchPdi(),
          "explicit activation capture");
    check(m.activateManager(0,0xC1), "second PDI source");
    inject(0,40);
    check(m.activateManager(0,1), "disable both");
    inject(0,50);
    check(timeIs<Local32>(rig.run(S::PdiBufferStart),41) &&
          timeIs<Local32>(rig.run(S::PdiBufferChange),42) &&
          timeIs<Local32>(rig.run(S::EcatBufferChange),40), "disabled routes retain history");
}

void faults(Part p, Vector v) {
    const auto frames = wire(p,40000000,v,1);
    for (std::size_t n = 1; n <= frames.size(); ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p);
        auto& m = rig.chip;
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = frames[n-1].size()-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        const auto r = rig.run(v.source);
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const bool direct = p.map.pdi == 0x82;
        const auto step = direct ? 0 : (n-1)%4;
        const bool launch = step == 1 && k;
        const bool outstanding = step == 2 || launch;
        const auto effect = !v.snapshot ? Effect::None :
                            direct ? (n > 1 ? Effect::Completed : k ? Effect::Possible : Effect::None) :
                            n >= 4 ? Effect::Completed :
                            outstanding ? Effect::Possible : Effect::None;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.sample &&
              r.address == 0x900 + v.offsets[direct ? n-1 : (n-1)/4] && r.snapshotRead == effect &&
              m.bus.sessions == n - (k ? 0u : 1u) &&
              flags(d.open,outstanding,launch,k >= 5) && d.cleanupError == (k >= 5 ? -6 : 0) &&
              d.nativeError == (k == 6 ? -12 : k ? 0 : -9) && d.attempt.lateReturn() == (k == 3) &&
              rig.work.check().detail.code == C::InvalidRequest, "failure and obligations");
        if (n == 1 && !k) {
            check(rig.owner.state() == A::Ready, "first CS refused");
            continue;
        }
        check(rig.owner.state() == (k == 4 ? A::Closed : A::Uncertain) &&
              rig.run(v.source).detail.code == C::NotReady && m.log.size() == n, "no replay");
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
        }
        const auto count = m.systemLatches;
        const bool accepted = direct ? (n > 1 || k) : n > 2 || (n == 2 && k >= 2);
        check(count == (v.offsets[0] == 0x10 && accepted && k != 4 ? 1u : 0u),
              "lost launch can latch exactly once unless reset");
        check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success &&
              m.systemLatches == count, "revalidate without relatching");
    }
}

void rollover(Part p) {
    Rig rig(p), other(p);
    auto& m = rig.chip;
    auto& w = rig.work;
    m.systemNs = 0x7FFFFFFF0ULL;
    m.hooks.selected = [&]() {
        check(w.check().detail.code == C::Busy && w.start(S::SystemLow,deadline,1).detail.code == C::Busy,
              "callback reentry");
    };
    auto low = w.start(S::System,deadline,1);
    check(low.detail.code == C::Pending, "low launch");
    if (p.map.pdi == 0x80) low = w.check();
    m.systemNs += 32;
    check(low.detail.code == C::Pending && !low.sample && low.snapshotRead == Effect::Completed &&
          m.systemLatches == 1 && timeIs<System64>(other.run(S::System),0), "low held independently");
    auto first = rig.finish(low);
    check(timeIs<System64>(first,0x7FFFFFFF0ULL) && timeIs<System64>(rig.run(S::System),0x800000010ULL)
          && m.systemLatches == 2, "rollover between halves");
    m.hooks.selected = {};
    m.reset();
    check(!rig.run(S::System).sample && rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success,
          "changed generation closes old session");
    auto fresh = rig.run(S::System);
    check(first.sample && fresh.sample && first.sample->generation == 4 && fresh.sample->generation == 5 &&
          timeIs<System64>(first,0x7FFFFFFF0ULL) && timeIs<System64>(fresh,0), "retain original generation");
}

void limits(Part p) {
    Rig rig(p,20000000);
    auto& m = rig.chip;
    auto& w = rig.work;
    unsigned observations{};
    m.hooks.observing = [&]() { ++observations; };
    for (unsigned i = 11; i < 256; ++i)
        check(w.start(static_cast<S>(i),deadline,1).detail.code == C::InvalidRequest, "invalid source");
    check(w.start(S::System,deadline,0).detail.code == C::InvalidRequest &&
          rig.owner.readField(EscRegister::DcSystemTime,deadline,1).detail.code == C::InvalidRequest &&
          !observations && m.log.empty(), "silent refusals");
    const auto now = m.bus.nowUs;
    check(w.start(S::System,now+23,1).detail.code == C::Deadline &&
          w.start(S::Processing,now+34,1).detail.code == C::Deadline && m.log.empty(), "full wire budget");
    check(rig.finish(w.start(S::System,now+24,1)).sample.has_value(), "56 bytes before 24 us");
    m.stuck = true;
    auto end = rig.run(S::System,3);
    check(end.detail.code == C::NotReady && end.detail.attempts == 5 && flags(end.detail.open,true) &&
          end.snapshotRead == Effect::Possible && !end.sample, "frozen clock");

    enum class Gap { Expiry, Reset, ReportedRelatch, BadPoll, ByteRelatch };
    for (auto fault : {Gap::Expiry, Gap::Reset, Gap::ReportedRelatch, Gap::BadPoll, Gap::ByteRelatch}) {
        Rig lost(p);
        auto& chip = lost.chip;
        auto& work = lost.work;
        check(work.start(S::System,deadline,1).detail.code == C::Pending &&
              work.check().detail.code == C::Pending, "reach pair gap");
        if (fault == Gap::Expiry) chip.bus.nowUs = deadline;
        if (fault == Gap::Reset) chip.reset();
        if (fault == Gap::ReportedRelatch || fault == Gap::ByteRelatch) {
            // An identical CMD needs explicit notification. A byte read
            // also replaces the shadow but leaves a different idle echo.
            chip.systemNs = 0x100000001ULL;
            const auto port = chip.port();
            const Byte width = fault == Gap::ReportedRelatch ? 4 : 1;
            const Byte launch[]{2,3,4,0x10,9,width,0xC0};
            Byte rx[7]{};
            const auto tx = port.exchange(port.context,launch,rx,7,deadline);
            Session completion{};
            chip.advanceCsr(completion);
            check(tx.sent == 7 && completion.coreRead && chip.systemLatches == 2, "foreign relatch");
            if (fault == Gap::ReportedRelatch) ++chip.generation;
        }
        if (fault == Gap::BadPoll) chip.fault(7).corruptReply = 0x40040910;
        auto r = lost.finish(work.check());
        if (fault == Gap::ByteRelatch) {
            check(r.detail.code == C::Invalidated && !r.sample && r.detail.attempts == 5 &&
                  r.detail.phase == OperationPhase::CsrIdle && r.lastCommand == 0x40010910 &&
                  r.address == 0x914 && r.snapshotRead == Effect::Completed && flags(r.detail.open) &&
                  chip.log.size() == 6 && lost.owner.state() == A::Uncertain,
                  "reject visible relatch before launching high read");
            ++chip.generation;
            check(lost.run(S::System).detail.code == C::NotReady && chip.log.size() == 6 &&
                  lost.owner.startup(deadline,{1,1,1}).detail.code == C::Success &&
                  timeIs<System64>(lost.run(S::System),chip.systemNs) && chip.systemLatches == 3,
                  "revalidate ownership and take a new pair");
            continue;
        }
        check(r.detail.code == (fault == Gap::Expiry ? C::Deadline : C::Invalidated) && !r.sample &&
              r.detail.attempts == (fault == Gap::BadPoll ? 7u : 4u) && flags(r.detail.open,fault == Gap::BadPoll),
              "discard expired, reset or contested pair");
    }
    Rig reserved(p);
    reserved.chip.fault(5).corruptReply = 0x7FFC0910;
    check(timeIs<System64>(reserved.run(S::System),0), "ignore reserved idle bits");
    for (unsigned idle : {5u,9u}) {
        Rig contested(p);
        contested.chip.fault(idle).corruptReply = 0x40040910;
        const auto r = contested.run(S::Processing);
        check(r.detail.code == C::Invalidated && !r.sample && r.detail.attempts == idle &&
              r.detail.phase == OperationPhase::CsrIdle && flags(r.detail.open) &&
              r.snapshotRead == Effect::None, "reject changed command between processing reads");
    }
    Rig changed(p);
    check(changed.work.start(S::Processing,deadline,1).detail.code == C::Pending &&
          changed.work.check().detail.code == C::Pending, "read processing high");
    changed.chip.captureReceive({},0x100000002ULL);
    const auto torn = changed.finish(changed.work.check());
    check(torn.detail.code == C::Invalidated && !torn.sample && torn.detail.attempts == 12 &&
          flags(torn.detail.open), "changed processing high, no retry");
    Rig abandoned(p);
    {
        Work work(abandoned.owner);
        check(work.start(S::System,deadline,1).snapshotRead == Effect::Possible, "possible latch");
    }
    check(abandoned.owner.state() == A::Uncertain && abandoned.chip.log.size() == 2, "abandonment");
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (auto v : vectors) {
                transcript(q,q.rate.hz,v);
                faults(q,v);
            }
            rollover(q);
        });
        for (auto v : vectors) {
            for (Word hz : {10000000u,12000000u}) transcript(p,hz,v);
            faults(p,v);
        }
        rollover(p);
        buffers(p);
        differences(p);
    }
#endif
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},Part{Device::Lan9254,compat54}}) {
        for (auto v : vectors) {
            for (Word hz : {20000000u,30000000u,30000001u,40000000u,80000000u}) transcript(p,hz,v);
            faults(p,v);
        }
        rollover(p);
        buffers(p);
        differences(p);
        limits(p);
    }
    return failures ? 1 : 0;
}
