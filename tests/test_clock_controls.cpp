#include <LAN925x/Controller.h>
#include "support/SpiVectors.h"

#include <cstdio>
#include <cstdlib>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using A = AccessState;
using Effect = CoreEffect;
using U64 = std::uint64_t;
constexpr std::int64_t deadline = 100000;

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#test); std::abort(); } } while (false)

template<class T, class = void> struct HasClock : std::false_type {};
template<class T> struct HasClock<T,std::void_t<typename T::ClockControls>> : std::true_type {};
template<class T, class = void> struct HasStart : std::false_type {};
template<class T> struct HasStart<T,std::void_t<typename T::SyncStart>> : std::true_type {};
#if defined(LAN925X_ENABLE_CLOCK_CONTROLS) && LAN925X_ENABLE_CLOCK_CONTROLS
#define TEST_CLOCK 1
#else
#define TEST_CLOCK 0
#endif
#if defined(LAN925X_ENABLE_SYNC_START) && LAN925X_ENABLE_SYNC_START
#define TEST_START 1
#else
#define TEST_START 0
#endif
static_assert(HasClock<Controller>::value == TEST_CLOCK);
static_assert(HasStart<Controller>::value == TEST_START);

struct Part {
    Device device;
    Map map;
    unsigned column;
    RateCase rate{};
    bool first() const { return column == 0; }
};
constexpr Part parts[]{{Device::Lan9252,compat52,0},{Device::Lan9253,compat53,1},{Device::Lan9254,compat54,2}};

// Independent PDI write columns, 52 pp.278-285, 53 pp.349-356, 54 pp.371-378.
struct Field {
    unsigned address, bytes;
    U64 value;
    bool allowed[3];
    bool sync() const { return address == 0x990; }
};
constexpr Field fields[]{
    {0x910,4,0xF2345678,{false,true,true}},
    {0x920,8,0xFEDCBA9876543210ULL,{false,true,true}},
    {0x928,4,0x87654321,{false,true,true}},
    {0x930,2,0x1234,{false,true,true}},
    {0x934,1,7,{false,true,true}},
    {0x935,1,15,{false,true,true}},
    {0x990,8,0xA1234567FFFFFFFEULL,{true,true,true}}
};

struct Rig {
    ChipModel chip;
    ParitySetup setup;
    Controller owner;
    explicit Rig(Part p, Word hz = 0) : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz),
              p.first() ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0}),
        owner(setup.port,setup.spi,setup.board) {
        chip.elapsed = 0;
        CHECK(owner.startup(deadline,{1,1,1}).detail.code == C::Success);
        CHECK(!chip.clockWrites);
        chip.log.clear();
        chip.bus.sessions = 0;
        if (p.map.pdi == 0x82) chip.hooks.observing = [this] { chip.bus.advance(1); };
        chip.core[0x980] = 0x30;
        chip.core[0x981] = 6;
        chip.systemNs = 0x8877665544332211ULL;
        chip.latchLevel(0,true,0x1111222233334444ULL);
        chip.core[0x92C] = 42;
        chip.core[0x932] = 17;
    }
    U64 read(unsigned address, unsigned bytes) const {
        U64 value{};
        for (unsigned i = 0; i < bytes; ++i) value |= U64{chip.core[address+i]} << (8*i);
        return value;
    }
};

void ordinaryPaths(Part p) {
    Rig rig(p);
    const Byte bytes[8]{};
    for (auto f : fields) {
        const auto r = rig.owner.writeSpan({f.address,f.bytes,{nullptr,bytes,8}},deadline,1);
        CHECK(r.detail.code == C::InvalidRequest && rig.chip.log.empty());
    }
    Controller::DcRead dc(rig.owner);
    auto r = dc.start(DcSource::System,deadline,1);
    for (unsigned i = 0; i < 4 && r.detail.code == C::Pending; ++i) r = dc.check();
    CHECK(r.sample && !rig.chip.clockWrites && !rig.chip.comparison);
    for (const auto& frame : rig.chip.log) CHECK(!frame.coreWrite);
}

#if TEST_CLOCK || TEST_START
#if TEST_CLOCK
using Setting = ClockSetting;
ClockWriteResult start(Controller::ClockControls& work, Field f, bool declared,
                       std::int64_t until, std::uint16_t limit) {
    Setting setting{};
    switch (f.address) {
    case 0x910: setting = Setting::CompareLatch0; break;
    case 0x920: setting = Setting::TimeOffset; break;
    case 0x928: setting = Setting::TimeDelay; break;
    case 0x930: setting = Setting::SpeedStart; break;
    case 0x934: setting = Setting::TimeFilter; break;
    case 0x935: setting = Setting::SpeedFilter; break;
    default: std::abort();
    }
    return work.start(setting,f.value,declared,until,limit);
}
#endif
#if TEST_START
ClockWriteResult start(Controller::SyncStart& work, Field f, bool declared,
                       std::int64_t until, std::uint16_t limit) {
    return work.start(f.value,declared,until,limit);
}
#endif

template<class Work>
ClockWriteResult run(Work& work, Rig& rig, Field f, std::uint16_t limit = 1,
                     std::int64_t until = deadline) {
    auto r = start(work,f,true,until,limit);
    CHECK(r.detail.attempts <= 3);
    for (unsigned i = 0; i < 80 && r.detail.code == C::Pending; ++i) {
        CHECK(rig.owner.state() == A::Validating);
        Work competitor(rig.owner);
        CHECK(start(competitor,f,true,until,limit).detail.code == C::Busy);
        CHECK(start(work,f,true,until,limit).detail.code == C::Busy);
        if (r.discardObservations()) CHECK(r.detail.open.writePossiblyCommitted);
        const auto prior = r.detail.attempts;
        r = work.check();
        CHECK(r.detail.attempts - prior <= 3);
    }
    CHECK(r.detail.code != C::Pending && work.check().detail.code == C::InvalidRequest);
    return r;
}

struct Command { unsigned address; Byte width; bool write; };
std::vector<Command> commands(Field f) {
    if (f.sync()) {
        // Check the two guards before each half and after verification.
        return {{0x980,1,false},{0x981,1,false},{0x990,4,true},
                {0x980,1,false},{0x981,1,false},{0x994,4,true},
                {0x980,1,false},{0x981,1,false},{0x990,4,false},
                {0x980,1,false},{0x981,1,false},{0x994,4,false},
                {0x980,1,false},{0x981,1,false}};
    }
    if (f.bytes == 8) return {{0x920,4,true},{0x924,4,true}};
    return {{f.address,Byte(f.bytes),true}};
}

std::vector<Bytes> wire(Part p, Field f, Word hz, unsigned polls) {
    std::vector<Bytes> frames;
    auto read = [&](Byte lo) {
        if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    for (auto cmd : commands(f)) {
        if (p.map.pdi == 0x82) {
            const auto v = f.value >> (cmd.address == f.address ? 0 : 32);
            const Byte data[]{Byte(v),Byte(v>>8),Byte(v>>16),Byte(v>>24)};
            frames.push_back(directFrame(cmd.address,cmd.width,cmd.write ? data : nullptr));
            continue;
        }
        frames.push_back(read(4));
        if (cmd.write) {
            const auto v = f.value >> (cmd.address == f.address ? 0 : 32);
            frames.push_back({2,3,0,Byte(v),Byte(v>>8),Byte(v>>16),Byte(v>>24)});
        }
        frames.push_back({2,3,4,Byte(cmd.address),9,cmd.width,Byte(cmd.write ? 128 : 192)});
        for (unsigned i = 0; i < polls; ++i) frames.push_back(read(4));
        if (!cmd.write) frames.push_back(read(0));
    }
    return frames;
}

void flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool cs = false) {
    CHECK(o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
          o.busNotReleased == cs && !o.transferNotRetired && !o.fifoEngineActive &&
          !o.bufferPossiblyOpened && !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
          !o.miiClaimUnresolved && !o.miiCommandOutstanding);
}

template<class Work>
void transcript(Part p, Field f, Word hz) {
    Rig rig(p,hz);
    Work w(rig.owner);
    auto& m = rig.chip;
    m.busyReads = 1;
    m.hooks.selected = [&]() { CHECK(w.check().detail.code == C::Busy); };
    const auto r = run(w,rig,f,2);
    const auto& d = r.detail;
    const auto frames = wire(p,f,hz,2);
    CHECK(d.code == C::Success && d.attempts == frames.size() && m.log.size() == frames.size());
    CHECK(m.bus.sessions == frames.size() && r.generation == m.generation &&
          r.address == commands(f).back().address && rig.owner.state() == A::Ready);
    CHECK(p.map.pdi == 0x82 ? !r.lastCommand : r.lastCommand && r.address == (*r.lastCommand & 65535));
    CHECK(d.operation == (f.sync() ? Operation::SyncStartWrite : Operation::ClockWrite));
    CHECK(r.discardObservations() && r.low == Effect::Completed &&
          r.high == (f.bytes == 8 ? Effect::Completed : Effect::None));
    flags(d.open);
    std::size_t bytes{};
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const auto& s = m.log[i];
        bytes += frames[i].size();
        CHECK(s.requested == frames[i] && s.clocked == frames[i].size() && s.miso.size() == s.clocked &&
              s.reported.received == s.clocked && s.released && s.deadline == deadline && s.error == Error::None);
    }
    CHECK(d.sent == bytes && d.received == bytes && m.clockWrites == (f.bytes == 8 ? 2u : 1u));
    CHECK(m.systemNs == 0x8877665544332211ULL && !m.systemLatches && !m.edgeReads[0]);
    if (f.address == 0x910) {
        CHECK(m.comparison && m.comparison->supplied == f.value && m.comparison->risingLow == 0x33334444);
    } else CHECK(!m.comparison && rig.read(f.address,f.bytes) == f.value);
    CHECK(rig.read(0x92C,4) == (f.address == 0x930 || f.address == 0x934 ? 0u : 42u));
    CHECK(rig.read(0x932,2) == (f.address == 0x930 ? 0u : 17u));
    CHECK(m.speedFilterResets == unsigned(f.address == 0x935));
    CHECK(m.core[0x981] == 6 && m.core[0x980] == 0x30 && !m.pulses[0] && !m.pulses[1]);
}

template<class Work>
void faults(Part p, Field f) {
    const auto seq = commands(f);
    const bool direct = p.map.pdi == 0x82;
    const auto frames = wire(p,f,40000000,1);
    constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                        C::Invalidated,C::CleanupError,C::TransferError};
    for (unsigned k = 0; k < 7; ++k) for (unsigned n = 1; n <= frames.size(); ++n) {
        Rig rig(p);
        Work work(rig.owner);
        auto& m = rig.chip;
        auto& fault = m.fault(n);
        if (!k) fault.refuse = true;
        if (k == 1) fault.stopAfter = direct && frames[n-1][0] == 2 ? 3 : frames[n-1].size()-1;
        if (k == 2) fault.loseAfter = 0;
        if (k == 3) fault.lateAfter = 1;
        if (k == 4) fault.resetAfter = frames[n-1].size();
        if (k >= 5) fault.releaseAfter = 1;
        if (k == 6) fault.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        const auto r = run(work,rig,f);
        const auto& d = r.detail;
        const auto cmd = seq[direct ? n-1 : (n-1)/4];
        const auto pos = direct ? 0 : (n-1)%4;
        const bool launch = k && pos == (cmd.write ? 2u : 1u);
        const bool poll = pos == (cmd.write ? 3u : 2u);
        const bool stage = k && cmd.write && pos == 1;
        const auto effect = [=](unsigned at) {
            if (n > at+unsigned(!direct)) return Effect::Completed;
            return n > at || (n == at && k) ? Effect::Possible : Effect::None;
        };
        const auto low = direct ? (f.sync() ? 3u : 1u) : (f.sync() ? 11u : 3u);
        const auto high = direct ? (f.sync() ? 6u : 2u) : (f.sync() ? 23u : 7u);
        CHECK(d.code == codes[k] && d.attempts == n && m.log.size() == n && m.bus.sessions == n-(!k));
        CHECK(r.address == cmd.address && r.low == effect(low) &&
              r.high == (f.bytes == 8 ? effect(high) : Effect::None));
        CHECK(r.discardObservations() == (effect(low) != Effect::None));
        flags(d.open,launch || poll,stage || launch || r.discardObservations(),k >= 5);
        CHECK(d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9));
        CHECK(d.attempt.lateReturn() == (k == 3) && d.attempt.generationChanged == (k == 4));
        if (n == 1 && !k) {
            CHECK(rig.owner.state() == A::Ready);
            continue;
        }
        CHECK(rig.owner.state() == (k == 4 ? A::Closed : A::Uncertain));
        CHECK(start(work,f,true,deadline,1).detail.code == C::NotReady && m.log.size() == n);
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
            CHECK(completion.error == Error::None);
        }
        const auto accepted = [=](unsigned at) { return n > at || (n == at && k >= 2); };
        const unsigned changed = unsigned(accepted(low)) + unsigned(f.bytes == 8 && accepted(high));
        CHECK(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success);
        CHECK(m.clockWrites == (k == 4 ? 0u : changed));
    }
}

template<class Work>
void exercise(Part p, Field f) {
    static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
    Rig rig(p);
    Work w(rig.owner);
    auto& m = rig.chip;
    unsigned observations{};
    m.hooks.observing = [&]() { ++observations; };
    CHECK(start(w,f,false,deadline,1).detail.code == C::InvalidRequest);
    CHECK(start(w,f,true,deadline,0).detail.code == C::InvalidRequest);
    CHECK(!observations && m.log.empty());
    if (!f.allowed[p.column]) {
        CHECK(start(w,f,true,deadline,1).detail.code == C::InvalidRequest);
        CHECK(!observations && m.log.empty());
        return;
    }
    if (p.map.pdi == 0x82) {
        for (Word hz : {10000000u,12000000u}) transcript<Work>(p,f,hz);
        faults<Work>(p,f);
        if (f.bytes == 8) {
            Rig abandoned(p);
            {
                Work pending(abandoned.owner);
                auto r = start(pending,f,true,deadline,1);
                while (r.detail.code == C::Pending && !r.discardObservations()) r = pending.check();
                CHECK(r.detail.code == C::Pending && r.low == Effect::Completed);
                flags(r.detail.open,false,true);
            }
            CHECK(abandoned.owner.state() == A::Uncertain && abandoned.chip.clockWrites == 1);
        }
        return;
    }
    Rig abandoned(p);
    {
        Work pending(abandoned.owner);
        auto launched = start(pending,f,true,deadline,1);
        for (unsigned i = 0; i < 4 && !launched.discardObservations(); ++i)
            launched = pending.check();
        CHECK(launched.detail.code == C::Pending && launched.low == Effect::Possible);
        flags(launched.detail.open,true,true);
    }
    CHECK(abandoned.owner.state() == A::Uncertain && abandoned.chip.busy());
    CHECK(abandoned.chip.log.size() == (f.sync() ? 11u : 3u));
    for (Word hz : {20000000u,40000000u,80000000u}) transcript<Work>(p,f,hz);
    faults<Work>(p,f);
    std::int64_t bytes{};
    for (const auto& frame : wire(p,f,40000000,1)) bytes += static_cast<std::int64_t>(frame.size());
    const auto minimum = (bytes+4)/5;
    CHECK(start(w,f,true,m.bus.nowUs+minimum,1).detail.code == C::Deadline && m.log.empty());
    CHECK(run(w,rig,f,1,m.bus.nowUs+minimum+1).detail.code == C::Success);
    m.busyReads = 2;
    const auto r = run(w,rig,f,2);
    CHECK(r.detail.code == C::NotReady && r.detail.attempts == (f.sync() ? 4u : 5u));
    flags(r.detail.open,true,!f.sync());
    CHECK(rig.owner.state() == A::Uncertain);
    Rig other(p);
    Work second(other.owner);
    CHECK(start(second,f,true,deadline,1).detail.code == C::Pending);
    CHECK(rig.owner.state() == A::Uncertain);
    other.chip.reset();
    CHECK(second.check().detail.code == C::Invalidated && other.owner.state() == A::Closed);
}
#endif

#if TEST_CLOCK
void adjustments(Part p) {
    using Work = Controller::ClockControls;
    for (auto f : fields) if (!f.sync()) exercise<Work>(p,f);
    if (p.first()) return;
    Rig rig(p);
    Work w(rig.owner);
    const auto invalid = [&](Setting s,U64 v) {
        CHECK(w.start(s,v,true,deadline,1).detail.code == C::InvalidRequest && rig.chip.log.empty());
    };
    invalid(Setting(255),0);
    invalid(Setting::SpeedStart,127);
    invalid(Setting::SpeedStart,0x4000);
    invalid(Setting::SpeedStart,0x8080);
    invalid(Setting::CompareLatch0,0x100000000ULL);
    invalid(Setting::TimeDelay,0x100000000ULL);
    invalid(Setting::TimeFilter,16);
    invalid(Setting::SpeedFilter,16);
    for (auto f : fields) {
        if (f.sync()) continue;
        // Neither the SYNC assignment nor either LATCH assignment
        // grants a clock adjustment. The declaration is independent.
        rig.chip.core[0x980] = 0;
        f.value = f.address == 0x930 ? 128u : 0u;
        CHECK(run(w,rig,f).detail.code == C::Success);
        rig.chip.core[0x980] = 0x31;
        f.value = f.address == 0x930 ? 16383u : f.bytes == 1 ? 15u : f.bytes == 4 ? UINT32_MAX : UINT64_MAX;
        CHECK(run(w,rig,f).detail.code == C::Success);
    }
    Rig other(p);
    Work second(other.owner);
    auto low = start(w,fields[1],true,deadline,1);
    CHECK(low.detail.code == C::Pending);
    if (p.map.pdi == 0x80) low = w.check();
    CHECK(low.address == 0x920 && low.low == Effect::Completed && low.detail.code == C::Pending);
    CHECK(p.map.pdi == 0x82 ? !low.lastCommand : low.lastCommand == 0x40920);
    CHECK(run(second,other,fields[2]).detail.code == C::Success);
    const auto high = w.check();
    CHECK(high.address == 0x924 && high.low == Effect::Completed);
    if (p.map.pdi == 0x82) CHECK(high.high == Effect::Completed && high.detail.code == C::Success);
    else CHECK(high.high == Effect::Possible && high.detail.code == C::Pending &&
               w.check().detail.code == C::Success);
    CHECK(rig.read(0x920,8) == fields[1].value && other.read(0x920,8) == 0);
}

void staleDifference(Part p) {
    if (p.first()) return;
    for (auto f : {fields[3],fields[4]}) for (unsigned n : {3u,4u}) {
        Rig rig(p);
        auto& m = rig.chip;
        Controller::ClockControls w(rig.owner);
        Controller::DcRead dc(rig.owner);
        auto read = [&](DcSource source) {
            CHECK(dc.start(source,deadline,1).detail.code == C::Pending);
            auto sample = dc.check().sample;
            CHECK(sample && sample->source == source);
            return sample;
        };
        auto cached = read(DcSource::TimeDifference);
        CHECK(std::get<SystemTimeDifference>(cached->value).raw == 42);
        m.log.clear();
        m.fault(n).loseAfter = 0;
        const auto r = run(w,rig,f);
        CHECK(r.detail.code == C::LengthMismatch && r.low == Effect::Possible && r.discardObservations());
        flags(r.detail.open,true,true);
        if (r.discardObservations()) cached.reset();
        const auto closed = dc.start(DcSource::TimeDifference,deadline,1);
        CHECK(!cached && !closed.sample && closed.detail.code == C::NotReady && m.log.size() == n);
        Session completion{};
        m.advanceCsr(completion);
        CHECK(m.clockWrites == 1 && !rig.read(0x92C,4));
        CHECK(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success);
        CHECK(std::get<SystemTimeDifference>(read(DcSource::TimeDifference)->value).raw == 0);
        CHECK(std::get<SpeedDifference>(read(DcSource::SpeedDifference)->value).raw ==
              (f.address == 0x930 ? 0u : 17u));
        CHECK(m.clockWrites == 1);
    }
}
#endif

#if TEST_START
void guards(Part p) {
    using Work = Controller::SyncStart;
    const auto f = fields[6];
    exercise<Work>(p,f);
    const bool direct = p.map.pdi == 0x82;
    for (unsigned completed : {0u,12u,24u,36u,48u}) {
        Rig rig(p);
        Work w(rig.owner);
        if (!completed) rig.chip.core[0x981] |= 1;
        auto r = start(w,f,true,deadline,1);
        for (unsigned i = 0; i < 30 && r.detail.code == C::Pending; ++i) {
            if (r.detail.attempts == (direct ? completed/4 : completed)) rig.chip.core[0x981] |= 1;
            r = w.check();
        }
        CHECK(r.detail.code == C::ConfigurationMismatch && r.detail.attempts == (direct ? (completed+8)/4 : completed+8));
        CHECK(rig.chip.clockWrites == unsigned(completed>=12)+unsigned(completed>=24));
        CHECK(rig.owner.state() == (completed ? A::Uncertain : A::Ready));
    }
    for (unsigned n : {4u,8u,16u,20u,28u,32u,40u,44u,52u,56u}) {
        for (Word bits : {1u,8u,16u,255u}) {
            if (n%12 == 4 && (bits == 8 || bits == 16)) continue;
            Rig rig(p);
            Work w(rig.owner);
            rig.chip.fault(direct ? n/4 : n).corruptReply = bits;
            const auto r = run(w,rig,f);
            CHECK(r.detail.code == (bits == 255 ? C::FloatingBus : C::ConfigurationMismatch));
            CHECK(rig.chip.log.size() == (direct ? n/4 : n) && rig.chip.clockWrites == unsigned(n>11)+unsigned(n>23));
            CHECK(r.discardObservations() == (n>11));
            flags(r.detail.open,false,n>11);
            CHECK(rig.owner.state() == (n>11 || bits == 255 ? A::Uncertain : A::Ready));
        }
    }
    for (unsigned n : {36u,48u}) {
        Rig rig(p);
        Work w(rig.owner);
        rig.chip.fault(direct ? n/4 : n).corruptReply = 0;
        const auto r = run(w,rig,f);
        CHECK(r.detail.code == C::Invalidated && r.low == Effect::Completed && r.high == Effect::Completed);
        CHECK(rig.owner.state() == A::Uncertain && rig.chip.log.size() == (direct ? n/4 : n) && rig.chip.clockWrites == 2);
        flags(r.detail.open,false,true);
    }
    if (direct) return; // No CMD echo on this map.
    Rig conflict(p);
    Work w(conflict.owner);
    conflict.chip.fault(13).corruptReply = 0x40010981;
    const auto r = run(w,conflict,f);
    CHECK(r.detail.code == C::Invalidated && r.low == Effect::Completed && r.high == Effect::None);
    flags(r.detail.open,false,true);
    for (U64 value : {U64{0},U64{UINT32_MAX},U64{UINT64_MAX}}) {
        auto edge = f;
        edge.value = value;
        transcript<Work>(p,edge,40000000);
    }
}
#endif
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (Part p : {Part{Device::Lan9253,direct53,1},Part{Device::Lan9254,direct54,2}}) {
        eachRate(p,[](Part q) {
            ordinaryPaths(q);
#if TEST_CLOCK
            for (auto f : fields) if (!f.sync()) transcript<Controller::ClockControls>(q,f,q.rate.hz);
#endif
#if TEST_START
            transcript<Controller::SyncStart>(q,fields[6],q.rate.hz);
#endif
        });
        ordinaryPaths(p);
#if TEST_CLOCK
        adjustments(p);
#endif
#if TEST_START
        guards(p);
#endif
    }
#endif
    for (auto p : parts) {
        ordinaryPaths(p);
#if TEST_CLOCK
        adjustments(p);
        staleDifference(p);
#endif
#if TEST_START
        guards(p);
#endif
    }
}
