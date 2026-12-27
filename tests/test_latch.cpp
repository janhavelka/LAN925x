#include <LAN925x/Controller.h>
#include "support/IrqModel.h"
#include "support/SpiVectors.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using Ch = LatchChannel;
using Edge = LatchEdge;
using Mode = LatchMode;
using Route = LatchRoute;
using Work = Controller::LatchCapture;
using Op = Operation;
using C = OperationCode;
using A = AccessState;
using Effect = CoreEffect;
constexpr std::int64_t deadline = 100000;
constexpr LatchInput zero{Ch::Latch0,Route::SharedPad,true}, one{Ch::Latch1,Route::SharedPad,true};
constexpr auto single = Mode::SingleEvent, continuous = Mode::Continuous;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr,"FAIL: %s\n",message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    unsigned extra() const { return map.part != 0x9252; }
};
constexpr Part parts[]{{Device::Lan9252,compat52},{Device::Lan9253,compat53},{Device::Lan9254,compat54}};

// Independent low and high addresses, selected status mask and system ns.
// 52 pp.288-290, 53 pp.359-361, 54 pp.381-383.
struct Vector {
    LatchInput input;
    Edge edge;
    Byte control, status, low, high, mask;
    std::uint64_t ns;
};
constexpr Vector vectors[]{
    {zero,Edge::Rising, 0xA8,0xAE,0xB0,0xB4,1,0x0123456789ABCDEFULL},
    {zero,Edge::Falling,0xA8,0xAE,0xB8,0xBC,2,0x1020304050607080ULL},
    {one, Edge::Rising, 0xA9,0xAF,0xC0,0xC4,1,0x8877665544332211ULL},
    {one, Edge::Falling,0xA9,0xAF,0xC8,0xCC,2,0xFEDCBA9876543210ULL}
};
constexpr Op ops[]{Op::LatchConfigure,Op::LatchStatusRead,Op::LatchConsume};

struct Rig {
    IrqModel m;
    ParitySetup setup;
    Controller owner;
    Work work{owner};
    explicit Rig(Part p, Word hz = 0) : m(p.map),
        setup(m,p.rate,testSpi(p.device,p.map,hz),
              p.extra() ? StartupBoard{0x5678,0,1,0} : StartupBoard{0x5678,0,1}),
        owner(setup.port,setup.spi,setup.board) {
        m.elapsed = 0;
        check(work.startStatus(zero,deadline,1).detail.code == C::NotReady && m.log.empty(),"closed");
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success,"startup");
        m.log.clear();
        m.bus.sessions = 0;
        if (p.map.pdi == 0x82) m.hooks.observing = [this] { m.bus.advance(1); };
        m.core[0x980] = 0x30;
    }
    void pending() {
        m.core[0x9A8] = m.core[0x9A9] = 3;
        for (auto v : vectors) m.latchLevel(v.input.channel == Ch::Latch1,v.mask == 1,v.ns);
        m.core[0x220] |= 12;
    }
    LatchResult start(Op op, Vector v, std::uint16_t limit = 1, std::int64_t until = deadline) {
        if (op == Op::LatchStatusRead) return work.startStatus(v.input,until,limit);
        if (op == Op::LatchConfigure)
            return work.startConfigure(v.input,v.mask == 1 ? LatchModes{single,continuous} :
                                                             LatchModes{continuous,single},until,limit);
        return work.startConsume(v.input,v.edge,until,limit);
    }
    LatchResult finish(LatchResult r) {
        for (unsigned i = 0; i < 64 && r.detail.code == C::Pending; ++i) {
            Work other(owner);
            check(!r.time && !r.status && owner.state() == A::Validating &&
                  other.startStatus(zero,deadline,1).detail.code == C::Busy &&
                  work.startStatus(one,deadline,1).detail.code == C::Busy,"exclusive pending");
            const auto prior = r.detail.attempts;
            r = work.check();
            check(r.detail.attempts-prior <= 3,"bounded check");
        }
        check(r.detail.code != C::Pending,"bounded operation");
        return r;
    }
    LatchResult run(Op op, Vector v, std::uint16_t limit = 1) {
        const auto r = start(op,v,limit);
        check(r.detail.attempts <= 2,"bounded start");
        return finish(r);
    }
};

std::vector<Bytes> wire(Part p, Word hz, Op op, Vector v, unsigned polls) {
    std::vector<Bytes> out;
    auto read = [&](Byte lo, Byte hi = 3) {
        if (p.rate.configure) return configuredRead(hi,lo);
        if (hz <= 30000000) return Bytes{3,hi,lo,0,0,0,Byte(p.extra() ? 255 : 0)};
        return p.extra() ? Bytes{11,hi,lo,4,0,0,0,0,0} : Bytes{11,hi,lo,0,0,0,0,0};
    };
    auto csr = [&](Byte lo, Byte hi, Byte width, bool write = false) {
        if (p.map.pdi == 0x82) {
            out.push_back(write ? directFrame(256u*hi+lo,1,&v.mask) :
                                  directFrame(256u*hi+lo,width));
            return;
        }
        out.push_back(read(4));
        if (write) out.push_back({2,3,0,v.mask,0,0,0});
        out.push_back({2,3,4,lo,hi,width,Byte(write ? 128 : 192)});
        for (unsigned i = 0; i < polls; ++i) out.push_back(read(4));
        if (!write) out.push_back(read(0));
    };
    if (p.extra()) out.push_back(read(0x84,p.map.pdi == 0x82 ? 0x30 : 0));
    csr(0x51,1,1);
    csr(0x80,9,1);
    csr(v.control,9,1,op == Op::LatchConfigure);
    if (op != Op::LatchConfigure) csr(v.status,9,1);
    if (op == Op::LatchConsume) {
        csr(v.low,9,4);
        csr(v.high,9,4);
    }
    return out;
}

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           !o.miiClaimUnresolved && !o.miiCommandOutstanding &&
           o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == cs;
}

void transcript(Part p, Word hz, Op op, Vector v) {
    Rig rig(p,hz);
    auto& m = rig.m;
    const bool consume = op == Op::LatchConsume, write = op == Op::LatchConfigure;
    if (!write) rig.pending();
    m.busyReads = 1;
    const auto r = rig.run(op,v,2);
    const auto frames = wire(p,hz,op,v,2);
    const auto& d = r.detail;
    check(d.operation == op && d.code == C::Success && d.attempts == frames.size() &&
          m.bus.sessions == frames.size() && m.log.size() == frames.size() && flags(d.open) &&
          r.generation == m.generation && r.input.channel == v.input.channel &&
          r.address == 0x900 + (write ? v.control : consume ? v.high : v.status) &&
          (p.map.pdi == 0x82 ? !r.lastCommand :
           r.lastCommand && r.address == (*r.lastCommand & 65535)),"target and CS bound");
    std::size_t n{}, bytes{};
    for (const auto& frame : frames) {
        if (n >= m.log.size()) break;
        const auto& s = m.log[n++];
        bytes += frame.size();
        check(s.requested == frame && s.miso.size() == frame.size() && s.clocked == frame.size() &&
              s.reported.received == frame.size() && s.released && s.deadline == deadline &&
              s.error == Error::None,"exact MOSI, CS and RX");
    }
    check(d.sent == bytes && d.received == bytes && r.controlWrite == (write ? Effect::Completed : Effect::None) &&
          r.timeRead == (consume ? Effect::Completed : Effect::None) &&
          r.possibleEventMask == (consume ? v.mask : 0) && !r.overwriteRisk() &&
          r.time.has_value() == consume && r.edge.has_value() == consume,"progress and effects");
    if (write) {
        check(!r.status && m.core[0x900 + v.control] == v.mask &&
              !m.core[v.control == 0xA8 ? 0x9A9 : 0x9A8],"selected mode write");
    } else {
        check(r.status && !r.status->pinHigh && r.status->risingPending && r.status->fallingPending &&
              r.status->modes.rising == single && r.status->modes.falling == single &&
              m.core[0x900 + v.status] == (consume ? 3-v.mask : 3) &&
              m.core[v.status == 0xAE ? 0x9AF : 0x9AE] == 3 && m.core[0x220] == 14,"independent flags");
        if (consume) check(r.time && r.time->ns == v.ns && r.edge == v.edge,"selected coherent time");
    }
}

void faults(Part p, Op op, Vector v) {
    const bool direct = p.map.pdi == 0x82;
    const auto frames = wire(p,direct ? 12000000 : 40000000,op,v,1);
    const auto count = frames.size();
    for (std::size_t n = 1; n <= count; ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        if (op != Op::LatchConfigure) rig.pending();
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = frames[n-1].size()-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        const auto r = rig.run(op,v);
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const auto left = count-n;
        const bool write = op == Op::LatchConfigure && left < (direct ? 1u : 4u);
        const bool pm = n == 1 && p.extra();
        const bool launch = !direct && !pm && k && (write ? left == 1 : left%4 == 2);
        const bool poll = !direct && !pm && (write ? !left : left%4 == 1);
        const bool stage = write && k && (direct || left == 2);
        const auto low = op != Op::LatchConsume ? Effect::None :
                         direct ? (!left ? Effect::Completed : left == 1 && k ? Effect::Possible : Effect::None) :
                         left > 6 ? Effect::None :
                         left <= 4 ? Effect::Completed : left == 5 || k ? Effect::Possible : Effect::None;
        const auto control = write && (launch || poll || (direct && k)) ? Effect::Possible : Effect::None;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.status && !r.time &&
              r.timeRead == low && r.possibleEventMask == (low == Effect::None ? 0 : v.mask) &&
              r.controlWrite == control && m.bus.sessions == n - (k ? 0u : 1u) &&
              flags(d.open,launch || poll,launch || stage || (write && poll),k >= 5) &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3) && rig.work.check().detail.code == C::InvalidRequest,
              "failure and obligations");
        if (n == 1 && !k) {
            check(rig.owner.state() == A::Ready,"first CS refused");
            continue;
        }
        check(rig.owner.state() == (k == 4 ? A::Closed : A::Uncertain) &&
              rig.run(op,v).detail.code == C::NotReady && m.log.size() == n,"no replay");
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
        }
        check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success,
              "bounded revalidation");
        if (k == 4) continue;
        if (op == Op::LatchConfigure) {
            const bool accepted = direct ? !left && k >= 2 : !left || (left == 1 && k >= 2);
            check(m.core[0x900 + v.control] == (accepted ? v.mask : 0),"uncertain write");
        } else {
            const bool consumed = op == Op::LatchConsume &&
                                  (direct ? !left || (left == 1 && k) : left < 6 || (left == 6 && k >= 2));
            const unsigned index = (v.low - 0xB0u)/8;
            check(m.core[0x900 + v.status] == (consumed ? 3-v.mask : 3) && m.core[0x220] == 14 &&
                  m.core[v.status == 0xAE ? 0x9AF : 0x9AE] == 3 && m.edgeReads[index] == unsigned(consumed),
                  "selective consumption without replay");
        }
    }
}

void intervening(Part p, Vector v) {
    const unsigned i = v.input.channel == Ch::Latch1;
    const auto last = 0x900u + v.status;
    for (bool once : {false,true}) {
        Rig rig(p), other(p);
        auto& m = rig.m;
        const LatchModes modes = once ? LatchModes{single,single} : LatchModes{};
        check(rig.finish(rig.work.startConfigure(v.input,modes,deadline,1)).controlWrite == Effect::Completed,
              "configure both modes");
        const auto pair = [&](std::uint64_t time) {
            m.latchLevel(i,true,v.mask == 1 ? time : 3);
            m.latchLevel(i,false,v.mask == 2 ? time : 4);
        };
        pair(v.ns);
        pair(0xFFFFFFFFFFFFFFFFULL);
        if (!once) pair(v.ns);
        m.hooks.selected = [&] { check(rig.work.check().detail.code == C::Busy,"reentry"); };
        auto r = rig.start(Op::LatchConsume,v);
        for (unsigned step = 0; step < 32 && r.detail.code == C::Pending && r.timeRead != Effect::Completed; ++step)
            r = rig.work.check();
        check(r.detail.code == C::Pending && !r.time && !r.status &&
              m.core[last] == (once ? 3-v.mask : 0) &&
              other.run(Op::LatchStatusRead,v).status.has_value(),"low held exclusively");
        pair(0xABCDEF0199887766ULL);
        r = rig.finish(rig.work.check());
        check(r.time && r.time->ns == v.ns && r.overwriteRisk() == !once &&
              r.possibleEventMask == (once ? v.mask : 0) && r.status && !r.status->pinHigh &&
              r.status->risingPending == once && r.status->fallingPending == once &&
              m.core[last] == (once ? 3 : 0) && m.core[0x220] == (once ? 2 : 0),
              "intervening edge cannot tear time or clear a later flag");
        const auto next = rig.run(Op::LatchConsume,v);
        check(next.time && next.time->ns == 0xABCDEF0199887766ULL,"new request sees later capture");
    }

    // No pending flag at the status read. The low command can still consume an edge.
    Rig late(p);
    late.m.core[0x900 + v.control] = v.mask;
    auto r = late.start(Op::LatchConsume,v);
    for (unsigned step = 0; step < 32 && r.detail.code == C::Pending && r.timeRead == Effect::None; ++step)
        r = late.work.check();
    late.m.latchLevel(i,true,v.ns);
    if (v.mask == 2) late.m.latchLevel(i,false,v.ns);
    r = late.finish(r);
    check(r.time && r.time->ns == v.ns && r.status && !r.status->risingPending &&
          !r.status->fallingPending && r.possibleEventMask == v.mask && !late.m.core[0x220],
          "status is earlier than the low access");

    for (bool reset : {false,true}) {
        Rig conflict(p);
        conflict.pending();
        auto t = conflict.start(Op::LatchConsume,v);
        for (unsigned step = 0; step < 32 && t.detail.code == C::Pending && t.timeRead != Effect::Completed; ++step)
            t = conflict.work.check();
        const auto n = conflict.m.log.size();
        if (reset) conflict.m.reset();
        else conflict.m.fault(n+1).corruptReply = 0x40010980;
        t = conflict.finish(conflict.work.check());
        check(t.detail.code == C::Invalidated && !t.time && !t.status && flags(t.detail.open) &&
              t.timeRead == Effect::Completed && t.possibleEventMask == v.mask &&
              conflict.m.log.size() == n + (reset ? 0u : 1u),"between halves invalidation");
    }
}

void recovery(Part p, Vector v) {
    Rig rig(p);
    auto& m = rig.m;
    rig.pending();
    m.fault(20+p.extra()).loseAfter = 0; // Low DATA after confirmed command completion.
    const auto r = rig.run(Op::LatchConsume,v);
    check(r.detail.code == C::LengthMismatch && flags(r.detail.open) && !r.time &&
          r.timeRead == Effect::Completed && r.possibleEventMask == v.mask &&
          rig.owner.state() == A::Uncertain,"lost low DATA");
    const unsigned i = v.input.channel == Ch::Latch1;
    m.latchLevel(i,true,100);
    m.latchLevel(i,false,200);
    check(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success,"recover before status");
    const auto status = rig.run(Op::LatchStatusRead,v).status;
    check(status && status->risingPending && status->fallingPending &&
          m.edgeReads[(v.low-0xB0u)/8] == 1 && m.core[0x220] == 14,"replacement preserved");

    Rig busy(p);
    busy.pending();
    busy.m.fault(17+p.extra()).corruptReply = 0xC0010980;
    const auto b = busy.run(Op::LatchConsume,v);
    check(b.detail.code == C::Busy && flags(b.detail.open,true) && b.timeRead == Effect::None &&
          !b.possibleEventMask && busy.m.log.size() == 17+p.extra() &&
          busy.m.core[0x9AE] == 3 && busy.m.core[0x9AF] == 3,"busy before consuming command");
}

void routes(Part p, Vector v) {
    const unsigned i = v.input.channel == Ch::Latch1;
    const Byte output = i ? 64 : 4;
    for (auto op : ops) {
        Rig rig(p);
        auto& m = rig.m;
        auto invalid = v;
        unsigned observations{};
        m.hooks.observing = [&] { ++observations; };
        for (auto route : {Route::HeldLow,Route::Unavailable,Route(99),Route::AlternatePad}) {
            if (route == Route::AlternatePad && p.device == Device::Lan9254) continue;
            invalid.input.route = route;
            check(rig.run(op,invalid).detail.code == C::InvalidRequest,"known unavailable pad");
        }
        invalid.input = v.input;
        invalid.input.pdiOwned = false;
        check(rig.run(op,invalid).detail.code == C::InvalidRequest,"known ECAT ownership");
        invalid.input = {Ch(2),Route::SharedPad,true};
        check(rig.run(op,invalid).detail.code == C::InvalidRequest &&
              rig.run(op,v,0).detail.code == C::InvalidRequest &&
              rig.work.startConsume(v.input,Edge(2),deadline,1).detail.code == C::InvalidRequest &&
              rig.work.startConfigure(v.input,{Mode(2),single},deadline,1).detail.code == C::InvalidRequest &&
              rig.work.startConfigure(v.input,{single,Mode(2)},deadline,1).detail.code == C::InvalidRequest &&
              !observations && m.log.empty(),"bad arguments before callbacks");
        m.hooks.observing = {};
        rig.pending();
        m.core[0x980] = i ? 17 : 33;
        auto r = rig.run(op,v);
        check(r.detail.code == C::ConfigurationMismatch && r.detail.attempts == p.extra()+8 &&
              r.timeRead == Effect::None && r.controlWrite == Effect::None,"live ownership");
        m.core[0x980] = i ? 32 : 16;
        m.core[0x151] = output;
        r = rig.run(op,v);
        check(r.detail.code == C::ConfigurationMismatch && r.detail.attempts == p.extra()+4 &&
              m.core[0x9AE] == 3 && m.core[0x9AF] == 3 && rig.owner.state() == A::Ready,"live SYNC");
        if (p.device == Device::Lan9254) {
            auto alt = v;
            alt.input.route = Route::AlternatePad;
            check(rig.run(op,alt).detail.code == C::Success,"SPI alternate input");
            m.core[0x151] = 0;
            check(rig.run(op,alt).detail.code == C::ConfigurationMismatch,"missing alternate input");
        }
        m.core[0x151] = i ? 12 : 192;
        if (p.extra()) {
            for (Word pin : {3u+i,5u,6u,7u}) {
                m.power = pin << 7;
                r = rig.run(op,v);
                check(r.detail.code == C::ConfigurationMismatch && r.detail.attempts == (pin < 5 ? 5u : 1u),
                      "PME takes pad or reserved");
            }
            m.power = (4u-i) << 7;
        }
        check(rig.run(op,v).detail.code == C::Success,"other channel independent");
        if (p.extra()) {
            m.power = 0x200000;
            r = rig.run(op,v);
            check(r.detail.code == C::NotReady && r.detail.attempts == 1 &&
                  rig.owner.state() == A::Closed,"core clock disabled");
        }
    }
}

void mixedModes(Part p, Vector v) {
    Rig rig(p);
    auto& m = rig.m;
    const unsigned i = v.input.channel == Ch::Latch1;
    check(rig.run(Op::LatchConfigure,v).controlWrite == Effect::Completed,"mixed control");
    for (unsigned n : {1u,2u}) {
        m.latchLevel(i,true,n*100);
        m.latchLevel(i,false,n*100 + 50);
    }
    const bool rising = v.edge == Edge::Rising;
    const auto other = vectors[2*i + unsigned(rising)];
    auto r = rig.run(Op::LatchConsume,other);
    check(r.status && r.status->risingPending == rising && r.status->fallingPending != rising &&
          r.overwriteRisk() && !r.possibleEventMask && r.time && r.time->ns == (rising ? 250u : 200u) &&
          m.core[0x220] == 2,"continuous edge updates while single edge stays pending");

    // A short DATA reply for the continuous edge must not implicate the
    // opposite single event, even after a successful pair on this workspace.
    m.latchLevel(i,true,300);
    m.latchLevel(i,false,350);
    const auto lowData = m.log.size() + 20 + p.extra();
    m.fault(lowData).stopAfter = 7; // FASTREAD with only part of the low DWORD.
    r = rig.run(Op::LatchConsume,other);
    check(r.detail.code == C::LengthMismatch && flags(r.detail.open) && m.log.size() == lowData &&
          r.timeRead == Effect::Completed && !r.possibleEventMask && !r.time && !r.status &&
          m.core[0x900 + v.status] == v.mask && m.core[0x220] == 2 &&
          rig.owner.state() == A::Uncertain,"short continuous read preserves opposite event");
    check(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success &&
          m.edgeReads[(other.low-0xB0u)/8] == 2,"revalidation does not replay the continuous read");
    r = rig.run(Op::LatchConsume,v);
    check(!r.overwriteRisk() && r.time && r.time->ns == (rising ? 100u : 150u) &&
          !m.core[0x220] && r.possibleEventMask == v.mask,"first single edge held");
}

void eventDrain(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    rig.pending();
    m.config = 256;
    m.enabled = 1;
    m.core[0x204] = 2;
    for (auto v : vectors) {
        check(m.asserted(),"pending LATCH IRQ");
        const auto r = rig.run(Op::LatchConsume,v);
        check(r.time && r.time->ns == v.ns,"drain selected edge");
    }
    check(!m.asserted() && m.core[0x220] == 12 && !m.core[0x9AE] && !m.core[0x9AF],
          "last assigned edge clears only AL bit 1");
    m.latchLevel(1,true,23);
    auto r = rig.run(Op::LatchStatusRead,vectors[2]);
    check(r.status && r.status->pinHigh && r.status->risingPending && !r.status->fallingPending &&
          m.asserted(),"pin separate from both flags");
    Controller::SyncPulses sync(rig.owner);
    m.core[0x980] = 32;
    m.core[0x151] = 4;
    auto s = sync.startSnapshot(deadline,1);
    for (unsigned k = 0; k < 32 && s.detail.code == C::Pending; ++k) s = sync.check();
    check(s.snapshot && !s.snapshot->latchInput(Ch::Latch0).pdiOwned &&
          s.snapshot->latchInput(Ch::Latch1).pdiOwned &&
          rig.work.startStatus(s.snapshot->latchInput(Ch::Latch0),deadline,1).detail.code == C::InvalidRequest &&
          rig.finish(rig.work.startStatus(s.snapshot->latchInput(Ch::Latch1),deadline,1)).status,
          "reuse observed routing");
}

void limits(Part p) {
    Rig rig(p,20000000);
    auto& m = rig.m;
    for (auto op : ops) {
        const auto us = (wire(p,20000000,op,vectors[1],1).size()*7*8 + 19)/20;
        check(rig.start(op,vectors[1],1,m.bus.nowUs + static_cast<std::int64_t>(us)).detail.code ==
              C::Deadline && m.log.empty(),"aggregate admission");
    }
    for (auto reg : {EscRegister::DcLatchRisingTime,EscRegister::DcLatchFallingTime})
        check(rig.owner.readField(reg,deadline,1).detail.code == C::InvalidRequest &&
              m.log.empty(),"generic consumption denied");
    m.busyReads = 2;
    auto r = rig.run(Op::LatchConsume,vectors[0],2);
    check(r.detail.code == C::NotReady && m.log.size() == 4+p.extra() &&
          flags(r.detail.open,true) && rig.owner.state() == A::Uncertain,"frozen clock poll bound");
    for (unsigned n : {8u,12u,16u}) {
        Rig floating(p);
        floating.m.fault(n+p.extra()).corruptReply = 0xFFFFFFFF;
        r = floating.run(Op::LatchConsume,vectors[0]);
        check(r.detail.code == C::FloatingBus && r.timeRead == Effect::None &&
              floating.m.log.size() == n+p.extra(),"all-high guard");
    }
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (auto v : vectors)
                for (auto op : ops) transcript(q,q.rate.hz,op,v);
        });
        for (auto v : vectors)
            for (auto op : ops) {
                for (Word hz : {10000000u,12000000u}) transcript(p,hz,op,v);
                faults(p,op,v);
            }
    }
#endif
    for (auto p : parts) {
        limits(p);
        eventDrain(p);
        for (auto v : vectors) {
            for (auto op : ops) {
                for (Word hz : {20000000u,30000000u,30000001u,40000000u,80000000u}) transcript(p,hz,op,v);
                faults(p,op,v);
            }
            intervening(p,v);
            mixedModes(p,v);
            recovery(p,v);
            routes(p,v);
        }
    }
    return failures ? 1 : 0;
}
