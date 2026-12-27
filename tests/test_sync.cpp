#include <LAN925x/Controller.h>
#include "support/IrqModel.h"
#include "support/SpiVectors.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using Ch = SyncChannel;
using C = OperationCode;
using A = AccessState;
using Effect = CoreEffect;
using Work = Controller::SyncPulses;
using Op = Operation;
constexpr Ch zero = Ch::Sync0, one = Ch::Sync1;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    Byte pin0, pin1;
    LatchRoute displaced;
    RateCase rate{};
    bool first() const { return map.part == 0x9252; }
};

// Table 3-1 SPI columns, not the reversed LAN9253 checklist.
constexpr Part parts[]{
    {Device::Lan9252,compat52,34,18,LatchRoute::Unavailable},
    {Device::Lan9253,compat53,34,18,LatchRoute::HeldLow},
    {Device::Lan9254,compat54,43,22,LatchRoute::AlternatePad}
};

struct Case {
    Op op;
    Ch channel{};
    Word value{};
    bool writes() const { return op == Op::SyncActivationWrite || op == Op::SyncCycleWrite; }
    bool power(Part p) const { return !p.first() && (op == Op::SyncRead || op == Op::SyncAcknowledge); }
};
constexpr Case cases[]{
    {Op::SyncRead}, {Op::SyncNext,zero}, {Op::SyncNext,one},
    {Op::SyncAcknowledge,zero}, {Op::SyncAcknowledge,one},
    {Op::SyncCycleWrite,zero,0}, {Op::SyncCycleWrite,one,0xF1234567},
    {Op::SyncActivationWrite,zero,0x86}
};

struct Rig {
    IrqModel chip;
    ParitySetup setup;
    Controller owner;
    Work work{owner};
    explicit Rig(Part p, Word hz = 0) : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz),
              p.first() ? StartupBoard{0x5678,0,1} : StartupBoard{0x5678,0,1,0}),
        owner(setup.port,setup.spi,setup.board) {
        chip.elapsed = 0;
        check(work.startSnapshot(deadline,1).detail.code == C::NotReady && chip.log.empty(), "closed");
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
        if (p.map.pdi == 0x82) chip.hooks.observing = [this] { chip.bus.advance(1); };
        chip.core[0x151] = 0xCC;
        chip.core[0x981] = 7;
        chip.core[0x9A0] = 22;
        chip.pulse(0);
        chip.pulse(1);
        chip.nextPulse(0,0xFEDCBA9876543210ULL);
        chip.nextPulse(1,0x12345678ABCDEF01ULL);
    }
    SyncResult start(Case v, std::uint16_t limit = 1, std::int64_t until = deadline) {
        switch (v.op) {
        case Op::SyncRead: return work.startSnapshot(until,limit);
        case Op::SyncNext: return work.startNext(v.channel,until,limit);
        case Op::SyncAcknowledge: return work.startAcknowledge(v.channel,until,limit);
        case Op::SyncCycleWrite: return work.startCycle(v.channel,v.value,until,limit);
        default: return work.startActivation(v.value,until,limit);
        }
    }
    SyncResult finish(SyncResult r) {
        for (unsigned i = 0; i < 64 && r.detail.code == C::Pending; ++i) {
            Work other(owner);
            check(!r.next && !r.snapshot && !r.wasAsserted && owner.state() == A::Validating &&
                  other.startSnapshot(deadline,1).detail.code == C::Busy &&
                  work.startCycle(one,0,deadline,1).detail.code == C::Busy, "exclusive pending");
            const auto prior = r.detail.attempts;
            r = work.check();
            check(r.detail.attempts - prior <= 3, "bounded check");
        }
        check(r.detail.code != C::Pending, "bounded operation");
        return r;
    }
    SyncResult run(Case v, std::uint16_t limit = 1) {
        auto r = start(v,limit);
        check(r.detail.attempts <= 2, "bounded start");
        return finish(r);
    }
};

std::vector<Bytes> wire(Part p, Word hz, Case v, unsigned polls) {
    std::vector<Bytes> out;
    auto read = [&](Byte lo, Byte hi = 3) {
        if (p.rate.configure) return configuredRead(hi,lo);
        if (hz <= 30000000) return Bytes{3,hi,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,hi,lo,0,0,0,0,0} : Bytes{11,hi,lo,4,0,0,0,0,0};
    };
    auto csr = [&](unsigned a, Byte width, bool write = false) {
        if (p.map.pdi == 0x82) {
            const Byte bytes[]{Byte(v.value),Byte(v.value>>8),Byte(v.value>>16),Byte(v.value>>24)};
            out.push_back(directFrame(a,width,write ? bytes : nullptr));
            return;
        }
        out.push_back(read(4));
        const auto data = v.value;
        if (write) out.push_back({2,3,0,Byte(data),Byte(data>>8),Byte(data>>16),Byte(data>>24)});
        out.push_back({2,3,4,Byte(a),Byte(a>>8),width,Byte(write ? 128 : 192)});
        for (unsigned i = 0; i < polls; ++i) out.push_back(read(4));
        if (!write) out.push_back(read(0));
    };
    if (v.power(p)) out.push_back(read(0x84,p.map.pdi == 0x82 ? 0x30 : 0));
    if (v.op == Op::SyncRead) {
        csr(0x151,1); csr(0x980,1); csr(0x981,1); csr(0x982,2);
        csr(0x984,1); csr(0x9A0,4); csr(0x9A4,4);
    } else if (v.op == Op::SyncNext) {
        const auto a = v.channel == zero ? 0x990u : 0x998u;
        csr(a+4,4); csr(a,4); csr(a+4,4);
    } else if (v.op == Op::SyncAcknowledge) {
        csr(0x151,1); csr(0x982,2); csr(v.channel == zero ? 0x98E : 0x98F,1);
    } else {
        csr(0x980,1);
        if (v.op == Op::SyncActivationWrite) csr(0x981,1,true);
        else csr(v.channel == zero ? 0x9A0 : 0x9A4,4,true);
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

void transcript(Part p, Word hz, Case v) {
    Rig rig(p,hz);
    auto& m = rig.chip;
    m.busyReads = 1;
    m.core[0x980] = v.writes() ? 1 : 0;
    const auto r = rig.run(v,2);
    const auto& d = r.detail;
    const auto frames = wire(p,hz,v,2);
    check(d.operation == v.op && d.code == C::Success && d.attempts == frames.size() &&
          m.bus.sessions == frames.size() && m.log.size() == frames.size() && flags(d.open) &&
          r.generation == m.generation && (p.map.pdi == 0x82 ? !r.lastCommand :
           r.lastCommand && r.address == (*r.lastCommand & 65535)) && !m.systemLatches, "target and maximum CS count");
    std::size_t n{}, bytes{};
    for (const auto& frame : frames) {
        if (n >= m.log.size()) break;
        const auto& s = m.log[n++];
        bytes += frame.size();
        check(s.requested == frame && s.miso.size() == frame.size() && s.clocked == frame.size() &&
              s.reported.received == frame.size() && s.released && s.deadline == deadline &&
              s.error == Error::None, "exact MOSI, CS and RX");
    }
    const bool ack = v.op == Op::SyncAcknowledge;
    check(d.sent == bytes && d.received == bytes && r.controlWrite == (v.writes() ? Effect::Completed : Effect::None) &&
          r.statusRead == (ack ? Effect::Completed : Effect::None) &&
          m.core[0x220] == (ack ? (v.channel == zero ? 8 : 4) : 12) &&
          m.releases[0] == unsigned(ack && v.channel == zero) &&
          m.releases[1] == unsigned(ack && v.channel == one), "aggregate progress and distinct effects");
    if (ack) check(r.wasAsserted == true && r.channel == v.channel, "selected level");
    if (v.op == Op::SyncNext)
        check(r.next && r.channel == v.channel &&
              r.next->ns == (v.channel == zero ? 0xFEDCBA9876543210ULL : 0x12345678ABCDEF01ULL), "next time");
    if (v.op == Op::SyncRead)
        check(r.snapshot && !r.snapshot->pdiOwned() && r.snapshot->interval0Ns == 22 &&
              r.snapshot->activation == 7 && r.snapshot->acknowledgeMode(), "snapshot");
    if (v.op == Op::SyncActivationWrite)
        check(m.core[0x981] == 0x86 && m.pulses[0] == 2 && m.pulses[1] == 2, "debug signals");
    if (v.op == Op::SyncCycleWrite)
        check(v.channel == zero ? !m.core[0x9A0] : m.core[0x9A4] == 0x67 && m.core[0x9A7] == 0xF1,
              "cycle data");
}

void faults(Part p, Case v) {
    const bool direct = p.map.pdi == 0x82;
    const auto frames = wire(p,direct ? 12000000 : 40000000,v,1);
    const auto count = frames.size();
    for (std::size_t n = 1; n <= count; ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p);
        auto& m = rig.chip;
        m.core[0x980] = 1;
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
        const auto left = count-n;
        const bool write = v.writes() && left < (direct ? 1u : 4u);
        const bool pm = n == 1 && v.power(p);
        const bool launch = !direct && !pm && k && (write ? left == 1 : left%4 == 2);
        const bool poll = !direct && !pm && (write ? !left : left%4 == 1);
        const bool stage = write && k && (direct || left == 2);
        const auto effect = direct ? (!left && k ? Effect::Possible : Effect::None) :
                            left >= 4 ? Effect::None : launch || poll ? Effect::Possible :
                            !left && !write ? Effect::Completed : Effect::None;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.snapshot &&
              !r.next && !r.wasAsserted && r.statusRead == (v.op == Op::SyncAcknowledge ? effect : Effect::None) &&
              r.controlWrite == (write ? effect : Effect::None) && m.bus.sessions == n - (k ? 0u : 1u) &&
              flags(d.open,launch || poll,launch || stage || (write && poll),k >= 5) &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3) && rig.work.check().detail.code == C::InvalidRequest,
              "failure and obligations");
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
        const unsigned cmd = v.writes() ? 1 : 2;
        // The modeled status fetch precedes the last RX byte. The
        // cycle register model only accepts a complete DWORD. Keep
        // the driver's possible write even for a rejected prefix.
        const bool accepted = direct ? !left && k && (k != 1 || !v.writes()) :
                              left < cmd || (left == cmd && k >= 2);
        check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success,
              "bounded revalidation");
        if (k == 4) continue;
        if (v.op == Op::SyncAcknowledge) {
            const unsigned i = v.channel == zero ? 0 : 1;
            check(m.releases[i] == unsigned(accepted) && !m.releases[1-i] &&
                  m.core[0x220] == (accepted ? (i ? 4 : 8) : 12), "recover without repeating release");
        }
        if (v.op == Op::SyncActivationWrite)
            check(m.pulses[0] == 1u + accepted && m.pulses[1] == 1u + accepted, "no second ping");
        if (direct && v.op == Op::SyncCycleWrite && !left && k == 1)
            check(m.log[n-1].error == Error::Rights && d.open.writePossiblyCommitted,
                  "short cycle write requires reconciliation");
        if (v.op == Op::SyncCycleWrite)
            check(v.channel == zero ? m.core[0x9A0] == (accepted ? 0 : 22) :
                  m.core[0x9A4] == (accepted ? 0x67 : 0), "uncertain cycle");
    }
}

void routing(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    for (Word cfg = 0; cfg < 256; ++cfg) {
        m.core[0x151] = Byte(cfg);
        const auto s = rig.run({Op::SyncRead}).snapshot;
        if (!s) { check(false,"route read"); return; }
        const auto a = s->sync0, b = s->sync1;
        check(a.packagePin == p.pin0 && b.packagePin == p.pin1 &&
              a.outputRouted() == bool(cfg & 4) && b.outputRouted() == bool(cfg & 64) &&
              a.mappedToAl == bool(cfg & 8) && b.mappedToAl == bool(cfg & 128) &&
              Byte(a.drive) == (cfg & 3) && Byte(b.drive) == ((cfg>>4) & 3) &&
              a.latch == ((cfg & 4) ? p.displaced : LatchRoute::SharedPad) &&
              b.latch == ((cfg & 64) ? p.displaced : LatchRoute::SharedPad), "ordered pad, map and latch");
        m.log.clear();
    }
    m.core[0x151] = 0x44;
    for (Word pin : {3u,4u}) {
        m.power = pin << 7;
        auto s = rig.run({Op::SyncRead}).snapshot;
        check(s && s->sync0.outputRouted() == (p.first() || pin != 3) &&
              s->sync1.outputRouted() == (p.first() || pin != 4), "PME overrides shared pad");
        if (!p.first())
            check(rig.run({Op::SyncAcknowledge,pin == 3 ? zero : one}).detail.code == C::ConfigurationMismatch,
                  "no path with PME");
    }
    if (!p.first()) for (Word pin : {5u,6u,7u}) {
        m.power = pin << 7;
        const auto bad = rig.run({Op::SyncRead});
        check(bad.detail.code == C::ConfigurationMismatch && !bad.snapshot &&
              bad.detail.attempts == 1, "reserved PME selection cannot establish routing");
        for (auto channel : {zero,one}) {
            const auto r = rig.run({Op::SyncAcknowledge,channel});
            check(r.detail.code == C::ConfigurationMismatch && r.detail.attempts == 1 &&
                  r.statusRead == Effect::None && !r.wasAsserted, "unknown pad, no release");
        }
    }
    m.power = 0;
    m.core[0x151] = 0;
    for (auto channel : {zero,one})
        check(rig.run({Op::SyncAcknowledge,channel}).detail.code == C::ConfigurationMismatch &&
              rig.owner.state() == A::Ready, "missing route");
    m.core[0x151] = 0x48; // SYNC0 event only, SYNC1 output only.
    m.core[0x98E] = m.core[0x98F] = 0;
    struct Duration { Word length, ns; };
    constexpr Duration durations[]{{1,10}, {256,2560}, {6554,65540}, {32768,327680}, {65535,655350}};
    for (auto [length,ns] : durations) {
        m.core[0x982] = Byte(length);
        m.core[0x983] = Byte(length>>8);
        m.pulse(1);
        const auto s = rig.run({Op::SyncRead}).snapshot;
        check(s && !s->acknowledgeMode() && s->pulseNs() == ns && m.remainingNs[1] == ns &&
              !m.core[0x98F], "10 ns units without narrow intermediate");
        m.elapsePulseTime(ns-1);
        for (auto channel : {zero,one})
            check(rig.run({Op::SyncAcknowledge,channel}).detail.code == C::ConfigurationMismatch &&
                  !m.releases[0] && !m.releases[1] && m.remainingNs[1] == 1, "timed signal held");
        m.elapsePulseTime(1);
        check(!m.remainingNs[1] && !m.core[0x98F], "timed signal ends without status read");
    }
    m.core[0x982] = m.core[0x983] = 0;
    m.core[0x220] = 0;
    m.pulse(0);
    m.pulse(1);
    m.core[0x204] = 8;
    m.config = 256;
    m.enabled = 1;
    Controller::EventRegisters events(rig.owner);
    auto e = events.startPoll(deadline,1);
    for (unsigned i = 0; i < 4 && e.detail.code == C::Pending; ++i) e = events.check();
    check(e.al && e.al->causes == 4 && !e.al->pending() && !m.asserted(), "masked AL without IRQ");
    check(rig.run({Op::SyncAcknowledge,one}).wasAsserted == true && m.core[0x220] == 4 &&
          rig.run({Op::SyncAcknowledge,zero}).wasAsserted == true && !m.core[0x220] &&
          rig.run({Op::SyncAcknowledge,zero}).wasAsserted == false, "pad and event independent");
}

void powerAndEvents(Part p) {
    if (p.first()) return;
    for (Case v : {Case{Op::SyncRead}, Case{Op::SyncAcknowledge,zero}, Case{Op::SyncAcknowledge,one}}) {
        Rig rig(p);
        auto& m = rig.chip;
        m.power = Word{1} << 21; // ECAT_DIS while READY is still high.
        const auto r = rig.run(v);
        check(r.detail.code == C::NotReady && r.detail.phase == OperationPhase::SystemRead &&
              r.detail.offset == 0x84 && r.detail.attempts == 1 && m.bus.sessions == 1 &&
              flags(r.detail.open) && !r.snapshot && !r.wasAsserted && r.statusRead == Effect::None &&
              m.core[0x220] == 12 && !m.releases[0] && !m.releases[1] && rig.owner.state() == A::Closed,
              "disabled EtherCAT clocks stop SYNC before CSR");
    }
    for (auto channel : {zero,one}) {
        Rig rig(p);
        auto& m = rig.chip;
        m.power = channel == zero ? 0x180 : 0x200;
        m.core[0x151] = 0x88;
        m.core[0x220] = m.core[0x98E] = m.core[0x98F] = 0;
        m.pulse(0);
        m.pulse(1);
        const auto s = rig.run({Op::SyncRead}).snapshot;
        check(s && !s->pdiOwned() && s->sync0.mappedToAl && s->sync1.mappedToAl &&
              !s->sync0.outputRouted() && !s->sync1.outputRouted() &&
              s->sync0.pmeSelected == (channel == zero) && s->sync1.pmeSelected == (channel == one) &&
              s->sync0.latch == (channel == zero ? LatchRoute::Unavailable : LatchRoute::SharedPad) &&
              s->sync1.latch == (channel == one ? LatchRoute::Unavailable : LatchRoute::SharedPad),
              "PME takes only the selected LATCH pad");
        check(rig.run({Op::SyncAcknowledge,channel}).wasAsserted == true &&
              m.core[0x220] == (channel == zero ? 8 : 4) &&
              rig.run({Op::SyncAcknowledge,channel == zero ? one : zero}).wasAsserted == true &&
              !m.core[0x220] && m.releases[0] == 1 && m.releases[1] == 1, "AL routing survives PME");
    }
}

void controls(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    m.core[0x980] = 0x30;
    for (auto v : cases) if (v.writes()) {
        m.log.clear();
        const auto r = rig.run(v);
        check(r.detail.code == C::ConfigurationMismatch && m.log.size() == 4 &&
              r.controlWrite == Effect::None && rig.owner.state() == A::Ready, "ECAT owns SYNC");
    }
    m.core[0x980] = 1;
    m.core[0x984] = 5;
    check(rig.run({Op::SyncCycleWrite,zero,0}).detail.code == C::Success &&
          rig.run({Op::SyncCycleWrite,one,32}).detail.code == C::Success, "single shot and offset");
    const auto s = rig.run({Op::SyncRead}).snapshot;
    check(s && s->singleShot() && s->offset1Ns == 32 && s->pdiOwned() && s->outsideHorizon() &&
          s->first0Pending() && !s->first1Pending(), "pending and plausibility");
    m.beginCycle(0xFFFFFFF0);
    auto t = rig.run({Op::SyncNext,one}).next;
    check(t && t->ns == 0x100000010ULL && !m.repeat0 && m.pulses[0] == 2 && m.core[0x984] == 4,
          "relative SYNC1 crosses low word");
    m.core[0x984] = 2;
    const auto pending = rig.run({Op::SyncRead}).snapshot;
    check(pending && !pending->first0Pending() && pending->first1Pending() &&
          !pending->outsideHorizon(), "only SYNC1 pending");
    check(rig.run({Op::SyncCycleWrite,zero,0xFFFFFFFF}).detail.code == C::Success, "full interval");
    m.beginCycle(2);
    t = rig.run({Op::SyncNext,zero}).next;
    check(t && t->ns == 0x100000001ULL && m.repeat0 == t->ns, "periodic SYNC0");
    using namespace syncActivation;
    static_assert(active == 1 && generate0 == 2 && generate1 == 4 && autoActivate == 8 &&
                  extendStart == 16 && checkStart == 32 && shortHorizon == 64 && debugPulse == 128);
    for (Word bits = 0; bits < 256; ++bits) {
        const auto before = m.pulses;
        const auto r = rig.run({Op::SyncActivationWrite,zero,bits});
        check(r.controlWrite == Effect::Completed && m.core[0x981] == bits &&
              m.pulses[0] == before[0] + ((bits & 130) == 130) &&
              m.pulses[1] == before[1] + ((bits & 132) == 132), "every activation and ping");
        m.log.clear();
    }
}

void limits(Part p) {
    Rig rig(p,20000000);
    auto& m = rig.chip;
    for (Case v : cases) {
        check(rig.run(v,0).detail.code == C::InvalidRequest, "zero polls");
        if (v.op != Op::SyncRead && v.op != Op::SyncActivationWrite) {
            v.channel = Ch(2);
            check(rig.run(v).detail.code == C::InvalidRequest, "absent channel");
        }
    }
    check(rig.work.startActivation(256,deadline,1).detail.code == C::InvalidRequest &&
          rig.owner.readField(EscRegister::DcSyncStatus,deadline,1).detail.code == C::InvalidRequest &&
          m.log.empty(), "no narrowing or generic release");
    for (auto v : cases) {
        const auto us = (wire(p,20000000,v,1).size()*7*8 + 19)/20;
        check(rig.start(v,1,m.bus.nowUs + static_cast<std::int64_t>(us)).detail.code == C::Deadline &&
              m.log.empty(), "aggregate wire admission");
    }
    m.busyReads = 2;
    check(rig.run({Op::SyncNext},2).detail.code == C::NotReady && m.log.size() == 4 &&
          rig.owner.state() == A::Uncertain, "poll limit on frozen clock");
    for (auto channel : {zero,one}) for (bool afterLow : {false,true}) {
        Rig rollover(p), other(p);
        auto& w = rollover.work;
        rollover.chip.nextPulse(channel == zero ? 0 : 1,0xFFFFFFF0);
        rollover.chip.hooks.selected = [&]() { check(w.check().detail.code == C::Busy,"reentry"); };
        check(w.startNext(channel,deadline,1).detail.code == C::Pending &&
              w.check().detail.code == C::Pending && other.run({Op::SyncRead}).snapshot,
              "separate controllers");
        if (afterLow)
            check(w.check().detail.code == C::Pending && w.check().detail.code == C::Pending,
                  "low collected before rollover");
        rollover.chip.nextPulse(channel == zero ? 0 : 1,0x100000010ULL);
        const auto r = rollover.finish(w.check());
        check(r.detail.code == C::Invalidated && !r.next && r.detail.attempts == 12 &&
              flags(r.detail.open), "changed high, no retry");
    }
    Rig conflict(p);
    auto& w = conflict.work;
    conflict.chip.core[0x980] = 1;
    check(w.startActivation(0x86,deadline,1).detail.code == C::Pending &&
          w.check().detail.code == C::Pending, "guard completed");
    conflict.chip.fault(5).corruptReply = 0x40010981;
    const auto r = w.check();
    check(r.detail.code == C::Invalidated && flags(r.detail.open) && r.controlWrite == Effect::None &&
          conflict.chip.log.size() == 5 && conflict.owner.state() == A::Uncertain, "intervening access");
    Rig floating(p);
    floating.chip.fault(4).corruptReply = 0xFFFFFFFF;
    check(floating.run({Op::SyncActivationWrite,zero,0x86}).detail.code == C::FloatingBus &&
          floating.chip.log.size() == 4, "all-high guard cannot grant ownership");
    if (!p.first()) {
        Rig power(p);
        power.chip.readyLowReads = 1;
        check(power.run({Op::SyncAcknowledge}).detail.code == C::NotReady &&
              power.owner.state() == A::Closed && power.chip.log.size() == 1, "low PMT ready");
    }
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : {parts[1],parts[2]}) {
        p.map = p.device == Device::Lan9253 ? direct53 : direct54;
        eachRate(p,[](Part q) {
            for (auto v : cases) transcript(q,q.rate.hz,v);
        });
        for (auto v : cases) {
            for (Word hz : {10000000u,12000000u}) transcript(p,hz,v);
            faults(p,v);
        }
    }
#endif
    for (auto p : parts) {
        for (auto v : cases) {
            for (Word hz : {20000000u,30000000u,30000001u,40000000u,80000000u}) transcript(p,hz,v);
            faults(p,v);
        }
        limits(p);
        routing(p);
        powerAndEvents(p);
        controls(p);
    }
    return failures ? 1 : 0;
}
