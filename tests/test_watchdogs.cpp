#include <LAN925x/Controller.h>
#include "support/SpiVectors.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using A = AccessState;
using Effect = CoreEffect;
using Status = ProcessWatchdogState;
using Work = Controller::Watchdogs;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
constexpr WatchdogSnapshot maximum{3,65535,65535,65535};
static_assert(maximum.tickNs() == 2621480 && maximum.pdiIntervalNs() == 171798691800ULL &&
              maximum.processIntervalNs() == 171798691800ULL);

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
        check(work.startSnapshot(deadline,1).detail.code == C::NotReady &&
              work.startConsumeProcessStatus(deadline,1).detail.code == C::NotReady &&
              chip.log.empty(), "closed");
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
    }

    WatchdogResult finish(WatchdogResult r) {
        check(r.detail.attempts <= 2, "bounded start");
        for (unsigned i = 0; i < 32 && r.detail.code == C::Pending; ++i) {
            check(!r.snapshot && !r.processStatus && owner.state() == A::Validating &&
                  work.startSnapshot(deadline,1).detail.code == C::Busy &&
                  owner.readLink(deadline,1).detail.code == C::Busy, "exclusive with no early values");
            const auto prior = r.detail.attempts;
            r = work.check();
            check(r.detail.attempts - prior <= 2, "bounded check");
        }
        check(r.detail.code != C::Pending, "bounded operation");
        return r;
    }

    WatchdogResult run(bool consume = false, std::uint16_t limit = 1) {
        return finish(consume ? work.startConsumeProcessStatus(deadline,limit)
                              : work.startSnapshot(deadline,limit));
    }
};

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == cs;
}

using Frames = std::vector<Bytes>;
Frames wire(Part p, Word hz, bool consume, unsigned polls) {
    const auto read = [&](Byte lo) {
        if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    Frames out;
    const auto field = [&](Byte lo, Byte hi, Byte width) {
        if (p.map.pdi == 0x82) {
            out.push_back(directFrame(256u*hi+lo,width));
            return;
        }
        out.push_back(read(4));
        out.push_back({2,3,4,lo,hi,width,192});
        for (unsigned i = 0; i < polls; ++i) out.push_back(read(4));
        out.push_back(read(0));
    };
    if (consume) field(0x40,4,1);
    else {
        field(0x10,1,2);
        field(0,4,2);
        field(0x10,4,2);
        field(0x20,4,2);
        field(0x42,4,1);
        field(0x43,4,1);
    }
    return out;
}

void transcript(Part p, Word hz, bool consume) {
    Rig rig(p,hz);
    auto& m = rig.chip;
    m.core[0x110] = m.core[0x111] = 255;
    m.core[0x220] = 0x71;
    m.core[0x440] = 0xFE;
    m.core[0x441] = 0xFF;
    m.core[0x442] = 211;
    m.core[0x443] = 127;
    auto expected = m.core;
    m.busyReads = 1;
    const auto r = rig.run(consume,2);
    const auto& d = r.detail;
    const auto frames = wire(p,hz,consume,2);
    check(d.operation == (consume ? Operation::ProcessWatchdogConsume : Operation::WatchdogRead) &&
          d.code == C::Success && d.attempts == frames.size() && flags(d.open) &&
          m.bus.sessions == frames.size() && m.log.size() == frames.size(), "CS count");
    std::size_t n{}, bytes{};
    for (const auto& frame : frames) {
        if (n >= m.log.size()) break;
        const auto& s = m.log[n++];
        bytes += frame.size();
        check(s.requested == frame && s.miso.size() == frame.size() && s.clocked == frame.size() &&
              s.reported.received == frame.size() && s.released && s.deadline == deadline &&
              s.error == Error::None, "exact frame and RX");
    }
    check(d.sent == bytes && d.received == bytes, "aggregate bytes");
    if (consume) {
        expected[0x220] = 0x31;
        check(!r.snapshot && r.statusRead == Effect::Completed && r.processStatus == Status::Expired &&
              (p.map.pdi == 0x82 ? !r.lastCommand : r.lastCommand == 0x40010440) && r.target == EscRegister::ProcessWatchdogStatus,
              "only the status bit from 0440");
    } else {
        const auto& s = r.snapshot;
        check(s && s->dlStatus == 0x3F77 && s->pdiReloaded() && s->divider == 2498 &&
              s->pdiTicks == 1000 && s->processTicks == 1000 && s->tickNs() == 100000 &&
              s->pdiIntervalNs() == 100000000 && s->processIntervalNs() == 100000000 &&
              s->processExpiries == 211 && s->pdiExpiries == 127 && !r.processStatus &&
              r.statusRead == Effect::None && (p.map.pdi == 0x82 ? !r.lastCommand : r.lastCommand == 0x40010443), "100 ms nominal");
    }
    check(m.core == expected && rig.work.check().detail.code == C::InvalidRequest, "only named effect");
}

void intervals(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    for (unsigned div : {0u,2498u,65535u})
    for (unsigned pdi : {0u,1u,65535u})
    for (unsigned process : {0u,2u,65535u}) {
        const auto put = [&](unsigned a, unsigned value) {
            m.core[a] = Byte(value);
            m.core[a+1] = Byte(value >> 8);
        };
        put(0x400,div);
        put(0x410,pdi);
        put(0x420,process);
        m.core[0x440] = 1;
        m.core[0x220] = 0x40;
        const auto s = rig.run().snapshot;
        const auto tick = 80ULL + 40ULL * div;
        check(s && s->divider == div && s->tickNs() == tick && !s->pdiReloaded() &&
              s->pdiTicks == pdi && s->processTicks == process &&
              (pdi ? s->pdiIntervalNs() == tick*pdi : !s->pdiIntervalNs()) &&
              (pdi && process ? s->processIntervalNs() == tick*process : !s->processIntervalNs()) &&
              m.core[0x220] == 0x40, "preserve raw counts and zero uncertainty");
        check(rig.run(true).processStatus == Status::ActiveOrDisabled && !m.core[0x220],
              "status cannot establish enable or freshness");
    }
}

void independent(Part p) {
    Rig rig(p);
    auto& m = rig.chip;
    for (unsigned i = 0; i < 3; ++i) {
        check(m.configureBuffer(i,0x1000+i*16,2,false,true), "network output manager");
        if (i != 1) m.core[0x804+i*8] |= 64;
    }
    Bytes image{1,2};
    const auto repeat = [&](unsigned index) {
        check(m.networkAccess(index,true,0,image), "repeat identical image");
    };
    constexpr Word half = 1250000; // 50 ms
    m.advanceWatchdogs(0);
    repeat(0);
    check(rig.run().snapshot.has_value(), "initial PDI reload");
    m.advanceWatchdogs(half);
    repeat(2);
    m.advanceWatchdogs(half);
    auto s = rig.run().snapshot;
    check(s && !s->pdiReloaded() && s->pdiExpiries == 1 && !s->processExpiries &&
          rig.run(true).processStatus == Status::ActiveOrDisabled, "shared timer outlives PDI");
    repeat(1);
    m.advanceWatchdogs(half-1);
    check(rig.run().snapshot.has_value() && !(m.core[0x220] & 64), "before process expiry");
    m.advanceWatchdogs(1);
    s = rig.run().snapshot;
    check(s && s->pdiReloaded() && s->pdiExpiries == 1 && s->processExpiries == 1 &&
          m.core[0x220] == 64, "diagnostics only reload PDI, unselected manager has no effect");
    repeat(0);
    check(rig.run(true).processStatus == Status::ActiveOrDisabled && !m.core[0x220],
          "reloaded since expiry, still acknowledge");
    for (unsigned i = 0; i < 260; ++i) {
        repeat(2);
        m.advanceWatchdogs(half*2);
        m.advanceWatchdogs(half*2);
        check(rig.owner.readField(EscRegister::DlStatus,deadline,1).value == 1, "one PDI expiry");
        if (!i) check(m.core[0x442] == 2 && m.core[0x443] == 2, "no recount without reload");
    }
    s = rig.run().snapshot;
    check(s && s->processExpiries == 255 && s->pdiExpiries == 255, "both counters saturate");
    for (unsigned address : {0x442u,0x443u}) {
        check(m.networkClearWatchdogs(address), "peer write");
        s = rig.run().snapshot;
        check(s && !s->processExpiries && !s->pdiExpiries && m.core[0x220] == 64 &&
              rig.run(true).processStatus == Status::Expired, "peer clears both, event remains");
        repeat(0);
        m.advanceWatchdogs(half*2);
        check(m.core[0x442] == 1 && m.core[0x443] == 1, "both restart");
    }
}

void unequalPeriods(Part p) {
    for (bool shortPdi : {false,true}) {
        Rig rig(p);
        auto& m = rig.chip;
        m.core[0x410] = shortPdi ? 1 : 3;
        m.core[0x420] = shortPdi ? 3 : 1;
        m.core[0x411] = m.core[0x421] = 0;
        check(m.configureBuffer(0,0x1000,2,false,true), "trigger manager");
        m.core[0x804] |= 64;
        m.advanceWatchdogs(0);
        Bytes image{1,2};
        check(m.networkAccess(0,true,0,image) && rig.run().snapshot.has_value(), "both running");
        m.advanceWatchdogs(2500);
        check(m.core[0x443] == shortPdi && m.core[0x442] == !shortPdi, "first timer only");
        if (shortPdi) {
            check(rig.run().snapshot.has_value(), "PDI reload during process countdown");
        } else {
            check(m.networkAccess(0,true,0,image), "process reload during PDI countdown");
        }
        m.advanceWatchdogs(4999);
        check(m.core[shortPdi ? 0x442 : 0x443] == 0, "long interval still running");
        m.advanceWatchdogs(1);
        const auto s = rig.run().snapshot;
        check(s && s->pdiExpiries == (shortPdi ? 2 : 1) && s->processExpiries == (shortPdi ? 1 : 2),
              "other reload did not shift expiry");

        // Expire again after capture but before publication. Direct has no DATA phase.
        check(m.networkAccess(0,true,0,image), "status reloaded");
        const bool direct = p.map.pdi == 0x82;
        const auto data = m.log.size() + (direct ? 1u : 4u);
        auto& hook = direct ? m.hooks.observing : m.hooks.selected;
        bool injected{};
        hook = [&]() {
            if (!injected && m.log.size() == data) {
                injected = true;
                check(!m.core[0x220], "old event acknowledged");
                m.advanceWatchdogs(7500);
            }
        };
        check(rig.run(true).processStatus == Status::ActiveOrDisabled &&
              m.core[0x220] == 64 && !m.core[0x440], "new expiry survives older reply");
        hook = {};
        check(rig.owner.readField(EscRegister::AlEventRequest,deadline,1).value == 0x140,
              "recheck sees both manager and new watchdog event");
    }
}

void faults(Part p, bool consume) {
    const bool direct = p.map.pdi == 0x82;
    const auto frames = wire(p,40000000,consume,1);
    for (std::size_t n = 1; n <= frames.size(); ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p);
        auto& m = rig.chip;
        m.core[0x220] = 0x41;
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = 3;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        const auto r = rig.run(consume);
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const auto step = direct ? 0 : (n-1)%4;
        const bool launch = step == 1 && k;
        const bool outstanding = step == 2 || launch;
        const auto effect = !consume ? Effect::None : direct ? (k ? Effect::Possible : Effect::None) :
                            step == 3 ? Effect::Completed :
                            outstanding ? Effect::Possible : Effect::None;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n &&
              m.bus.sessions == n - (k ? 0u : 1u) && !r.snapshot && !r.processStatus &&
              flags(d.open,outstanding,launch,k >= 5) && d.cleanupError == (k >= 5 ? -6 : 0) &&
              d.nativeError == (k == 6 ? -12 : k ? 0 : -9) && r.statusRead == effect &&
              rig.work.check().detail.code == C::InvalidRequest, "fault, progress and obligations");
        if (n == 1 && !k) {
            check(rig.owner.state() == A::Ready && m.core[0x220] == 0x41, "first CS refused");
            continue;
        }
        check(rig.owner.state() == (k == 4 ? A::Closed : A::Uncertain) &&
              rig.run(consume).detail.code == C::NotReady && m.log.size() == n, "no replay");
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
        }
        const auto until = m.bus.nowUs + deadline;
        check(rig.owner.startup(until,{2,1,1}).detail.code == C::Success, "revalidate");
        const auto sample = rig.owner.readField(EscRegister::AlEventRequest,until,1);
        const bool consumed = consume && (direct ? k >= 2 : n > 2 || (n == 2 && k >= 2));
        check(sample.value == (k == 4 ? 0u : consumed ? 1u : 0x41u),
              "lost launch may consume, recover without touching status");
        if (effect == Effect::None) continue;

        // A second expiry can race reconciliation even if the old event cleared.
        check(m.configureBuffer(0,0x1000,2,false,true), "recovery trigger manager");
        m.core[0x804] |= 64;
        m.advanceWatchdogs(0);
        Bytes image{1,2};
        check(m.networkAccess(0,true,0,image), "peer reload during recovery");
        m.advanceWatchdogs(2500000);
        const auto recovered = rig.finish(rig.work.startSnapshot(until,1));
        const auto pending = rig.owner.readField(EscRegister::AlEventRequest,until,1);
        check(recovered.snapshot && recovered.snapshot->processExpiries == 1 &&
              recovered.snapshot->pdiExpiries == 0 && recovered.statusRead == Effect::None &&
              pending.value == (k == 4 ? 0x140u : 0x141u), "recovery preserves new expiry and SM0");
        for (auto i = n; i < m.log.size(); ++i) {
            const auto& tx = m.log[i].requested;
            check(!(tx.size() == 7 && tx[0] == 2 && tx[1] == 3 && tx[2] == 4 &&
                    tx[3] == 0x40 && tx[4] == 4) && tx != directFrame(0x440,1), "no 0440 command during startup or recovery");
        }
    }
}

void limits(Part p) {
    Rig rig(p,20000000);
    auto& m = rig.chip;
    auto& w = rig.work;
    m.core[0x220] = 64;
    check(w.startSnapshot(deadline,0).detail.code == C::InvalidRequest &&
          w.startConsumeProcessStatus(deadline,0).detail.code == C::InvalidRequest &&
          rig.owner.readField(EscRegister::ProcessWatchdogStatus,deadline,1).detail.code ==
              C::InvalidRequest && m.log.empty(), "silent refusals");
    const auto now = m.bus.nowUs;
    // At 20 MHz round 67.2 and 11.2 us up before comparing the exclusive deadline.
    check(w.startSnapshot(now+68,1).detail.code == C::Deadline &&
          w.startConsumeProcessStatus(now+12,1).detail.code == C::Deadline &&
          m.log.empty() && m.core[0x220] == 64, "reserve all wire time");
    check(rig.finish(w.startSnapshot(now+69,1)).snapshot.has_value(), "168 bytes before 69 us");
    check(rig.finish(w.startConsumeProcessStatus(now+13,1)).processStatus == Status::Expired,
          "28 bytes before 13 us");
    m.core[0x220] = 64;
    Rig other(p);
    m.hooks.selected = [&]() {
        check(w.check().detail.code == C::Busy && w.startSnapshot(deadline,1).detail.code == C::Busy,
              "callback reentry");
    };
    m.stuck = true;
    const auto r = w.startConsumeProcessStatus(deadline,3);
    check(r.detail.code == C::Pending && r.statusRead == Effect::Possible &&
          other.run().snapshot.has_value(), "independent controller");
    const auto end = rig.finish(r);
    check(end.detail.code == C::NotReady && end.detail.attempts == 5 && flags(end.detail.open,true) &&
          end.statusRead == Effect::Possible && !end.processStatus && m.core[0x220] == 64,
          "poll exhaustion with frozen time");

    Rig lost(p);
    lost.chip.core[0x110] = 2;
    const auto dl = lost.run();
    check(dl.detail.code == C::NotReady && dl.detail.attempts == 4 && !dl.snapshot &&
          lost.owner.state() != A::Ready, "DL contradiction stops sampling");

    Rig abandoned(p);
    {
        Work work(abandoned.owner);
        const auto pending = work.startConsumeProcessStatus(deadline,1);
        check(pending.detail.code == C::Pending && flags(pending.detail.open,true) &&
              pending.statusRead == Effect::Possible, "retain possible acknowledgement");
    }
    check(abandoned.owner.state() == A::Uncertain && abandoned.chip.log.size() == 2,
          "no cleanup traffic on abandonment");
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (bool consume : {false,true}) transcript(q,q.rate.hz,consume);
        });
        for (bool consume : {false,true})
            for (Word hz : {10000000u,12000000u}) transcript(p,hz,consume);
        for (bool consume : {false,true}) faults(p,consume);
        intervals(p);
        independent(p);
        unequalPeriods(p);
    }
#endif
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},Part{Device::Lan9254,compat54}}) {
        for (bool consume : {false,true}) {
            for (Word hz : {20000000u,30000000u,30000001u,40000000u,80000000u})
                transcript(p,hz,consume);
            faults(p,consume);
        }
        intervals(p);
        independent(p);
        unequalPeriods(p);
        limits(p);
    }
    return failures ? 1 : 0;
}
