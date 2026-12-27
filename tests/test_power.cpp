#include "support/MiiRig.h"

namespace {
using namespace mii_test;
template<class T, class = void> constexpr bool enabled = false;
template<class T> constexpr bool enabled<T,std::void_t<decltype(&T::startPhyPowerDown)>> = true;

void ordinary(Part p) {
    Rig rig(p);
    check(rig.work.startWrite(P::A,0,0x800,0x800,deadline,2,1).detail.code == C::InvalidRequest &&
          rig.m.log.empty() && !rig.m.asleep && !rig.m.power && !rig.m.miWrites,
          "no generic power write or automatic sleep");
}

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
static_assert(enabled<Work>);

MiiResult change(Rig& rig, P target, bool down, std::uint16_t csr = 1) {
    auto r = rig.work.startPhyPowerDown(target,down,deadline,2,csr);
    check(r.detail.attempts <= 2,"bounded start");
    return rig.finish(r);
}

void transcript(Part p, Byte mode, P target, Word hz, bool down) {
    Rig rig(p,mode,{},hz);
    auto& m = rig.m;
    const Byte address = target == P::B ? 1 : mode == 3 ? 2 : 0;
    const Byte other = target == P::B ? Byte(mode == 3 ? 2 : 0) : 1;
    const auto peer = m.phys[other];
    // Reserved read bits must not be written. Alternate fixed and AN.
    const Word setting = mode & 1 ? 0x2100u : 0x3100u;
    m.phys[address][0] = std::uint16_t(setting | 0x47F | (down ? 0 : 0x800));
    m.busyReads = 1;
    const Word expected = setting | (down ? 0x800u : 0u);
    const auto r = change(rig,target,down,2);
    auto frames = wire(p,hz,address,0,expected,2);
    // Prepend the independent 0141 byte read.
    if (p.direct()) frames.insert(frames.begin(),directFrame(0x141,1));
    else {
        const Bytes cmd = frames[0], data = frames[4];
        frames.insert(frames.begin(),{cmd,Bytes{2,3,4,0x41,1,1,192},cmd,cmd,data});
    }
    const auto& d = r.detail;
    check(d.code == C::Success && d.operation == Operation::PhyPower && d.attempts == (p.direct() ? 55u : 275u) &&
          d.attempts == frames.size() && flags(d.open) && m.bus.sessions == frames.size() &&
          m.log.size() == frames.size() && r.restored && r.claim == Effect::Completed &&
          r.release == Effect::Completed && r.read == Effect::Completed && r.write == Effect::Completed &&
          r.data == expected && r.phyAddress == address && !r.registerNumber && m.miReads == 1 &&
          m.miWrites == 1 && m.phys[address][0] == expected && m.phys[address][30] == 0x82 &&
          m.powerDownResets[address] == unsigned(!down) && m.phys[other] == peer && !m.asleep &&
          rig.owner.state() == AccessState::Ready,"one selected transition and verified release");
    std::size_t bytes{};
    for (std::size_t i = 0; i < frames.size() && i < m.log.size(); ++i) {
        const auto& s = m.log[i];
        bytes += frames[i].size();
        check(s.requested == frames[i] && s.clocked == frames[i].size() && s.miso.size() == s.clocked &&
              s.reported.received == s.clocked && s.released && s.deadline == deadline &&
              s.error == Error::None,"exact MOSI RX CS and deadline");
    }
    check(d.sent == bytes && d.received == bytes,"total PHY operation bytes");
    const auto same = change(rig,target,down,2);
    check(same.detail.code == C::Success && same.detail.attempts == (p.direct() ? 42u : 210u) && same.restored &&
          same.data == expected && same.write == Effect::None && m.miWrites == 1 &&
          m.powerDownResets[address] == unsigned(!down),"already selected skips PHY write");
}

void guards(Part p) {
    Rig rig(p,3,0);
    auto& w = rig.work;
    unsigned observations{};
    rig.m.hooks.observing = [&] { ++observations; };
    for (auto target : {P::External,static_cast<P>(255)})
        check(w.startPhyPowerDown(target,true,deadline,2,1).detail.code == C::InvalidRequest,"integrated only");
    check(w.startPhyPowerDown(P::A,true,deadline,1,1).detail.code == C::InvalidRequest &&
          w.startPhyPowerDown(P::A,true,deadline,2,0).detail.code == C::InvalidRequest &&
          w.startPhyPowerDown(P::A,true,deadline,65535,65535).detail.code == C::InvalidRequest &&
          !observations && rig.m.log.empty(),"invalid limits silent");
    check(w.startPhyPowerDown(P::A,true,rig.m.bus.nowUs+1,2,1).detail.code == C::Deadline &&
          rig.m.log.empty(),"short budget rejected before CS");

    for (unsigned i = 0; i < 3; ++i) {
        Rig blocked(p,3);
        if (!i) blocked.m.core[0x510] |= 4;
        else blocked.m.core[0x141] |= Byte(i == 1 ? 2 : 64);
        const auto r = change(blocked,P::A,true);
        check(r.detail.code == C::ConfigurationMismatch && flags(r.detail.open) &&
              r.claim == Effect::None && !blocked.m.miWrites,"autonomous link detection");
    }
    for (auto value : {0xFFFF,0x8200,0x0200,0x4000,0x80}) {
        Rig blocked(p);
        blocked.m.phys[0][0] = std::uint16_t(value);
        blocked.m.cables[0].stuck = true;
        const auto r = change(blocked,P::A,true);
        const auto code = value == 0xFFFF ? C::FloatingBus : value & 0x8200 ? C::Busy : C::NotReady;
        check(r.detail.code == code && r.restored && flags(r.detail.open) &&
              r.release == Effect::Completed && !blocked.m.miWrites,"unsafe control released without write");
    }
    Rig first(p), second(p);
    auto pending = first.work.startPhyPowerDown(P::B,true,deadline,2,1);
    check(pending.detail.code == C::Pending && change(second,P::A,true).data == 0x3900 &&
          !first.m.miWrites && first.finish(pending).data == 0x3900 &&
          first.m.phys[0][0] == 0x3100 && second.m.phys[1][0] == 0x3100,"independent bindings");
}

void failuresAtLaunch(Part p) {
    constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                        C::Invalidated,C::CleanupError};
    // One extra CSR before the ordinary MI write launch at exchange 151.
    const unsigned launch = p.direct() ? 39 : 155;
    for (bool down : {false,true}) for (unsigned k = 0; k < 6; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        m.phys[1][0] = down ? 0x3100 : 0x3900;
        auto& f = m.fault(launch);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = p.direct() ? 4 : 6;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = p.direct() ? 5 : 7;
        if (k == 5) f.releaseAfter = 1;
        const auto r = change(rig,P::B,down);
        const auto& d = r.detail;
        check(d.code == codes[k] && d.attempts == launch && !r.data && !r.restored &&
              r.write == (k ? Effect::Possible : Effect::None) &&
              flags(d.open,true,k != 0,k && !p.direct(),k != 0,k == 5) && d.nativeError == (k ? 0 : -9) &&
              d.cleanupError == (k == 5 ? -6 : 0) && d.attempt.lateReturn() == (k == 3) &&
              m.bus.sessions == launch - (k ? 0u : 1u) &&
              m.log.back().requested == (p.direct() ? Bytes{2,0xC5,16,0,2} : Bytes{2,3,4,16,5,2,128}),"failed PHY launch and obligations");
        check(rig.work.check().detail.code == C::InvalidRequest &&
              rig.owner.state() == (k == 4 ? AccessState::Closed : AccessState::Uncertain) &&
              change(rig,P::B,down).detail.code == C::NotReady && m.log.size() == launch,"no replay");
        if (k == 5) m.release();
        Session completion{};
        if (m.busy()) m.advanceCsr(completion);
        m.finishMi();
        const bool changed = k >= 2 && k != 4;
        check(m.miWrites == unsigned(changed || (p.direct() && k == 4)) && m.powerDownResets[1] == unsigned(changed && !down) &&
              bool(m.phys[1][0] & 0x800) == (k != 4 && (changed ? down : !down)),"delayed PHY effect");
        m.reset();
        check(rig.owner.startup(m.bus.nowUs+deadline,{2,1,1}).detail.code == C::Success,
              "external reset restores ownership");
    }
    Rig lost(p);
    lost.m.ignoreMiRelease = true;
    const auto r = change(lost,P::B,true);
    check(r.detail.code == C::CleanupError && r.write == Effect::Completed && flags(r.detail.open,true) &&
          !r.data && lost.m.miWrites == 1 && lost.m.phys[1][0] == 0x3900,"release failure after write");
}
using Mode = PowerMode;
using Power = Controller::Power;
constexpr SleepRequest light{Mode::D1,true};
constexpr SleepRequest deep{Mode::D3,false,true};

PowerResult finish(Rig& rig, Power& work, PowerResult r) {
    for (unsigned i = 0; i < 500 && r.detail.code == C::Pending; ++i) {
        const auto n = r.detail.attempts;
        check(rig.owner.state() == AccessState::Validating &&
              rig.owner.probeHost(deadline,1).detail.code == C::Busy &&
              work.startSelect(light,deadline).detail.code == C::Busy,"exclusive power operation");
        r = work.check();
        check(r.detail.attempts >= n && r.detail.attempts-n <= 4,"bounded power check");
    }
    check(r.detail.code != C::Pending,"power completion bound");
    return r;
}

void closed(Rig& rig) {
    const auto n = rig.m.log.size();
    Controller::Reset reset(rig.owner);
    check(rig.owner.probeHost(deadline,2).detail.code == C::NotReady &&
          rig.owner.startup(deadline,{2,1,1}).detail.code == C::NotReady &&
          rig.owner.readIrq(deadline).detail.code == C::NotReady &&
          rig.work.startRead(P::A,0,deadline,2,1).detail.code == C::NotReady &&
          reset.start(ResetScope::Digital,deadline,1).detail.code == C::NotReady &&
          rig.m.log.size() == n,"no speculative CS");
}

Bytes readWord(Part p, Byte lo, Byte hi = 0) {
    if (p.rate.configure) return configuredRead(0x30,lo);
    if (p.direct()) return {3,0x30,lo,0,0,0,255};
    return p.first() ? Bytes{11,hi,lo,0,0,0,0,0} : Bytes{11,hi,lo,4,0,0,0,0,0};
}

void compare(const ChipModel& m, const std::vector<Bytes>& frames, const PowerResult& r,
             std::int64_t until = deadline) {
    const auto& d = r.detail;
    check(d.code == C::Success && d.attempts == frames.size() && flags(d.open) &&
          m.bus.sessions == frames.size() && m.log.size() == frames.size(),"power wire count");
    std::size_t total{};
    for (std::size_t i = 0; i < frames.size() && i < m.log.size(); ++i) {
        const auto& s = m.log[i];
        total += frames[i].size();
        check(s.requested == frames[i] && s.clocked == frames[i].size() && s.miso.size() == s.clocked &&
              s.reported.received == s.clocked && s.released && s.deadline == until &&
              s.error == Error::None,"exact power frame and deadline");
    }
    check(d.sent == total && d.received == total,"power wire totals");
}

void clearLog(ChipModel& m) {
    m.bus.sessions = 0;
    m.log.clear();
}

void transitions(Part p, SleepRequest req, bool automatic) {
    Rig rig(p,3);
    Power work(rig.owner);
    auto& m = rig.m;
    const bool d3 = req.mode == Mode::D3;
    const Byte mode = d3 ? 0x64 : req.mode == Mode::D1 ? 0x2C : 0x4C;
    const Byte pins = p.first() ? 0 : 0x4E;
    m.power = p.first() ? 0x0403C000u : 0x0403C04Eu;
    const auto pm = readWord(p,0x84);
    const auto selected = finish(rig,work,work.startSelect(req,deadline));
    compare(m,{pm,{2,Byte(p.direct() ? 0x30 : 0),0x84,pins,192,0,mode}},selected);
    check(!m.asleep && selected.first == Effect::Completed && rig.owner.state() == AccessState::Ready,
          "explicit selection only");
    if (d3) {
        check(change(rig,P::A,true).write == Effect::Completed &&
              change(rig,P::B,true).write == Effect::Completed,"power down both");
    }
    clearLog(m);
    m.elapsed = 3;
    const auto asleep = finish(rig,work,work.startSleep(req,deadline));
    std::vector<Bytes> frames;
    if (d3) {
        for (auto address : Bytes{2,1}) {
            const auto body = wire(p,40000000,address,0,{},1);
            if (p.direct()) frames.push_back(directFrame(0x141,1));
            else frames.insert(frames.end(),{body[0],{2,3,4,65,1,1,192},body[2],body[3]});
            frames.insert(frames.end(),body.begin(),body.end());
        }
        check(asleep.phy && asleep.phy->phyAddress == 1 && asleep.phy->data == 0x3900 &&
              m.miWrites == 2,"fresh A and B reads only");
    }
    frames.push_back(pm);
    if (!p.direct()) frames.insert(frames.end(),{readWord(p,4,3),readWord(p,12,3),readWord(p,20,3)});
    frames.push_back({2,Byte(p.direct() ? 0x30 : 0),0x84,pins,192,0,Byte(mode+16)});
    compare(m,frames,asleep);
    check(m.asleep && m.clockOutputStopped() == (d3 && !p.first()) && (m.power & 0x30000) == 0x30000 &&
          asleep.first == Effect::Completed && rig.owner.state() == AccessState::Closed,"explicit sleep");
    closed(rig);
    clearLog(m);
    m.hooks.observing = {}; // Anchor wake at the current tick.
    m.wakeDelay = 2;
    if (automatic) m.wakeEvent();
    const auto until = m.bus.nowUs + 2000;
    const auto awake = finish(rig,work,work.startWake(deadline,3));
    const auto signature = readWord(p,0x64), ready = readWord(p,0x74);
    compare(m,{signature,signature,ready,ready,ready},awake,until);
    if (p.rate.held()) m.hooks.observing = [&m] { m.bus.advance(1); };
    check(m.log.front().wake == !automatic && m.log.front().miso == Bytes(signature.size(),0) &&
          !m.asleep && !(m.power & 0xF0000000) && rig.owner.state() == AccessState::Closed &&
          rig.owner.readIrq(deadline).detail.code == C::NotReady &&
          rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success,"wake requires new startup");
}

void clocks(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    Power work(rig.owner);
    const auto pm = readWord(p,0x84);
    const Bytes stop{2,Byte(p.direct() ? 0x30 : 0),0x84,0,192,32,44}, go{2,Byte(p.direct() ? 0x30 : 0),0x84,0,192,0,44};
    m.power = 0x2C03C000;
    auto r = work.startCoreDisable(true,deadline);
    while (r.detail.code == C::Pending && r.detail.attempts < (p.direct() ? 2u : 5u)) r = work.check();
    check(r.detail.code == C::Pending && r.first == Effect::Completed &&
          flags(r.detail.open,false,false,false,true) && !(m.power & 0x200000) &&
          m.disableArmed,"first write alone insufficient");
    r = work.check();
    check(r.detail.code == C::Pending && r.second == Effect::Completed &&
          flags(r.detail.open,false,false,false,true),"disable pair awaits readback");
    r = finish(rig,work,r);
    if (p.direct()) compare(m,{pm,stop,stop,pm},r);
    else compare(m,{pm,readWord(p,4,3),readWord(p,12,3),readWord(p,20,3),stop,stop,pm},r);
    check(m.power == 0x2C23C000 && r.second == Effect::Completed && r.control == 0x2C23C001,
          "consecutive disables and readback");
    closed(rig);
    clearLog(m);
    r = work.startCoreDisable(false,deadline);
    r = work.check();
    check(r.detail.code == C::Pending && r.first == Effect::Completed &&
          flags(r.detail.open,false,false,false,true),"enable awaits readback");
    r = finish(rig,work,r);
    compare(m,{pm,go,pm},r);
    check(!m.disableArmed && m.power == 0x2C03C000 && rig.owner.state() == AccessState::Closed &&
          rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success,"explicit enable then startup");
}

void refusals(Part p) {
    Rig rig(p);
    Power work(rig.owner);
    unsigned samples{};
    rig.m.hooks.observing = [&] { ++samples; };
    for (auto req : {SleepRequest{static_cast<Mode>(4)},SleepRequest{Mode::D3,true,true},
                     SleepRequest{Mode::D0,true}})
        check(work.startSelect(req,deadline).detail.code == C::InvalidRequest &&
              work.startSleep(req,deadline).detail.code == C::InvalidRequest,"illegal mode");
    check(work.startSleep({},deadline).detail.code == C::InvalidRequest &&
          work.startSleep(deep,deadline,65535,65535).detail.code == C::InvalidRequest &&
          work.startWake(deadline,2).detail.code == C::NotReady &&
          (p.first() || work.startSleep({Mode::D3},deadline).detail.code == C::InvalidRequest) &&
          !samples && rig.m.log.empty(),"invalid and unwired silent");
    for (auto n : {0,1}) {
        Rig up(p,3);
        Power w(up.owner);
        up.m.power = 0x60000000;
        if (n) up.m.phys[2][0] |= 0x800;
        const auto r = finish(up,w,w.startSleep(deep,deadline));
        check(r.detail.code == C::NotReady && flags(r.detail.open) && r.first == Effect::None &&
              r.phy && r.phy->restored && up.m.miReads == unsigned(n+1) && !up.m.miWrites &&
              !up.m.asleep && !up.m.core[0x517],"D3 needs both live general power-down bits");
    }
    for (int n = 0; n < 4; ++n) {
        Rig busy(p);
        Power w(busy.owner);
        auto& m = busy.m;
        m.power = 0x28000000;
        auto& fifo = n & 1 ? m.writer : m.reader;
        fifo.busy = fifo.stall = true;
        const auto r = finish(busy,w,n < 2 ? w.startSleep(light,deadline) : w.startCoreDisable(true,deadline));
        if (p.direct()) {
            check(r.detail.code == C::Success && flags(r.detail.open) &&
                  m.log.size() == (n < 2 ? 2u : 4u) && fifo.busy,"indirect FIFO absent on direct map");
            continue;
        }
        auto o = r.detail.open;
        check(r.detail.code == C::Busy && o.fifoEngineActive && !m.asleep && !m.disableArmed &&
              m.log.size() == 3u+unsigned(n&1),"busy FIFO blocks transition");
        o.fifoEngineActive = false;
        check(flags(o) && busy.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated,
              "unknown engine needs reset");
    }
    // At 40 MHz, two MDIO checks (118 reads and 50 writes each)
    // followed by four guards and one PMT_CTRL write. Round up once.
    // Direct admission at 12 MHz reserves the first 7 bytes, 67 later
    // reads at 9 each, 16 writes at 7 each, two host words and 32 ticks.
    const auto minimum = p.direct() ? 523 : (240*(p.first() ? 8 : 9) + 101*7 + 4)/5;
    for (int extra = 0; extra <= 1; ++extra) {
        Rig timed(p);
        Power op(timed.owner);
        timed.m.power = 0x60000000;
        if (p.direct()) timed.m.hooks.observing = [&] {
            if (!timed.m.log.empty()) timed.m.bus.advance(1);
        };
        timed.m.phys[0][0] = timed.m.phys[1][0] = 0x3900;
        const auto r = finish(timed,op,op.startSleep(deep,timed.m.bus.nowUs+minimum+extra));
        check(extra ? r.detail.code == C::Success && r.detail.attempts == (p.direct() ? 86u : 341u) :
                      r.detail.code == C::Deadline && timed.m.log.empty(),"D3 wire budget");
    }
    const auto mismatch = finish(rig,work,work.startSleep(light,deadline));
    check(mismatch.detail.code == C::ConfigurationMismatch && rig.m.log.size() == 1 &&
          !rig.m.asleep,"mode must match prior selection");
}

void delayedDeepSleep(Part p) {
    Rig rig(p);
    Power work(rig.owner);
    auto& m = rig.m;
    m.power = 0x60000000;
    m.phys[0][0] = m.phys[1][0] = 0x3900;
    m.miReadDelay = 2;
    m.busyReads = 1;
    // At three MI and two CSR polls, each PHY needs 35 CSR reads
    // and eight CSR writes, each with a second host CMD poll.
    const auto r = finish(rig,work,work.startSleep(deep,deadline,3,2));
    const auto& d = r.detail;
    check(d.code == C::Success && d.attempts == (p.direct() ? 88u : 435u) && m.bus.sessions == d.attempts &&
          d.sent == (p.direct() ? 636u : 332 * (p.first() ? 8u : 9u) + 103 * 7) && d.received == d.sent &&
          r.phy && r.phy->readPolls == 3 && r.phy->detail.attempts == (p.direct() ? 43u : 215u) &&
          flags(d.open) && m.miReads == 2 && !m.miWrites && m.asleep,
          "D3 at both poll limits across two claims and host checks");
}

void interrupted(Part p) {
    // Refuse the first exchange in each session. Only the very first
    // refusal leaves the entire request unstarted.
    const auto claim = p.direct() ? 42u : 168u;
    for (unsigned at : {1u,1+claim,1+2*claim}) {
        Rig boundary(p);
        Power op(boundary.owner);
        auto& m = boundary.m;
        m.power = 0x60000000;
        m.phys[0][0] = m.phys[1][0] = 0x3900;
        m.fault(at).refuse = true;
        const auto result = finish(boundary,op,op.startSleep(deep,deadline));
        const auto& d = result.detail;
        check(d.code == C::TransferError && d.attempts == at && d.nativeError == -9 &&
              !d.attempt.deviceEffectPossible && d.deviceEffectPossible == (at != 1) &&
              d.sent == (at-1)/claim * (p.direct() ? 304u : 118 * (p.first() ? 8u : 9u) + 50*7) &&
              d.received == d.sent && flags(d.open) && m.bus.sessions == at-1 &&
              !m.asleep && !m.core[0x517] && result.first == Effect::None &&
              boundary.owner.state() == (at == 1 ? AccessState::Ready : AccessState::Uncertain),
              "D3 session refusal preserves completed claims and revokes access after clocks");
        if (at == claim+1)
            check(result.phy && result.phy->phyAddress == 1 && result.phy->detail.attempts == 1 &&
                  !result.phy->detail.deviceEffectPossible &&
                  op.startSleep(deep,deadline).detail.code == C::NotReady && m.log.size() == at,
                  "unstarted B does not erase A or permit replay");
    }

    Rig rig(p);
    Power work(rig.owner);
    auto& m = rig.m;
    m.power = 0x60000000;
    m.phys[0][0] = m.phys[1][0] = 0x3900;
    // Lose the second PHY's command after both selectors are checked.
    const auto launch = p.direct() ? 22u : 87u;
    m.fault(claim+launch).loseAfter = 0;
    const auto r = finish(rig,work,work.startSleep(deep,deadline));
    check(r.detail.code == C::LengthMismatch && r.detail.operation == Operation::Sleep &&
          r.detail.attempts == claim+launch && r.phy && r.phy->phyAddress == 1 &&
          r.phy->detail.attempts == launch && r.phy->detail.operation == Operation::PhyPowerCheck &&
          r.phy->read == Effect::Possible && r.phy->write == Effect::None &&
          flags(r.detail.open,true,true,!p.direct(),true) && r.first == Effect::None &&
          m.log.back().requested == (p.direct() ? Bytes{2,0xC5,16,0,1} : Bytes{2,3,4,16,5,2,128}) &&
          r.detail.sent == r.detail.received+(p.direct() ? 5u : 7u) && m.bus.sessions == claim+launch,"lost D3 PHY B read command");
    Session completion{};
    if (!p.direct()) m.advanceCsr(completion);
    m.finishMi();
    check(work.check().detail.code == C::InvalidRequest &&
          work.startSleep(deep,deadline).detail.code == C::NotReady && m.log.size() == claim+launch &&
          m.miReads == 2 && !m.miWrites && !m.asleep && m.core[0x517] == 1,"no second claim or sleep");

    Rig other(p);
    other.m.power = 0x28000000;
    {
        Power abandoned(other.owner);
        auto pending = abandoned.startCoreDisable(true,deadline);
        for (int i = 0; i < (p.direct() ? 1 : 4); ++i) pending = abandoned.check();
        check(pending.first == Effect::Completed && pending.detail.code == C::Pending &&
              flags(pending.detail.open,false,false,false,true),"abandoned partial pair");
    }
    closed(other);
    Power recover(other.owner);
    check(finish(other,recover,recover.startCoreDisable(false,deadline)).detail.code == C::Success &&
          !other.m.disableArmed && other.m.log.size() == (p.direct() ? 5u : 8u),"abandoned disable cleared explicitly");

    Rig sleeping(p);
    Power sleeper(sleeping.owner);
    sleeping.m.power = 0x28000000;
    check(finish(sleeping,sleeper,sleeper.startSleep(light,deadline)).detail.code == C::Success &&
          sleeping.owner.notify(OwnerEvent::BusLoss) && sleeping.owner.invalidate(),"bus loss during sleep");
    closed(sleeping);
    check(other.owner.startup(deadline,{1,1,1}).detail.code == C::Success && sleeping.m.asleep,
          "second controller independent during sleep");
    sleeping.m.reset();
    check(sleeper.startWake(deadline,2).detail.code == C::Invalidated && sleeping.m.log.size() == (p.direct() ? 2u : 5u),
          "generation change before wake");
    closed(sleeping);
}

void hostGuards(Part p) {
    Rig rig(p);
    Power work(rig.owner);
    rig.m.power = 0x48030000;
    const auto cancel = finish(rig,work,work.startSelect({},deadline));
    compare(rig.m,{readWord(p,0x84),{2,Byte(p.direct() ? 0x30 : 0),0x84,0,0,0,0}},cancel);
    check(rig.m.power == 0x30000 && !rig.m.asleep,"D0 cancels mode and wake without W1C");

    for (unsigned n = 0; n < (p.direct() ? 2u : 4u); ++n) {
        Rig guard(p);
        Power op(guard.owner);
        auto& m = guard.m;
        m.power = 0x28000000;
        if (!n) m.readyLowReads = 1;
        if (n == 1) m.fault(1).corruptReply = 0xFFFFFFFFu;
        if (n == 2) m.fault(2).corruptReply = 0x80000000u;
        if (n == 3) m.fault(3).corruptReply = 0x40000000u;
        const auto r = finish(guard,op,op.startSleep(light,deadline));
        const auto code = !n ? C::NotReady : n == 1 ? C::FloatingBus : C::Busy;
        auto o = r.detail.open;
        check(r.detail.code == code && m.log.size() == (n ? n : 1) &&
              o.fifoEngineActive == (n == 3) && r.first == Effect::None && !m.asleep,
              "READY, float, CSR and abort guards");
        o.fifoEngineActive = false;
        check(flags(o,false,false,n == 2),"guard obligations");
    }
    Rig shortWake(p);
    Power wake(shortWake.owner);
    auto& m = shortWake.m;
    m.power = 0x28000000;
    check(finish(shortWake,wake,wake.startSleep(light,deadline)).detail.code == C::Success,"manual wake setup");
    clearLog(m);
    check(wake.startWake(deadline,0).detail.code == C::InvalidRequest && m.log.empty(),"zero wake polls");
    const auto until = m.bus.nowUs + 100;
    auto r = wake.startWake(until,2);
    m.waitingForRise = true; // D0 returned after the wake CS rose.
    r = finish(shortWake,wake,r);
    const auto signature = readWord(p,0x64);
    compare(m,{signature,signature,signature,readWord(p,0x74)},r,until);
    check(m.log[1].miso == Bytes(signature.size(),0),"post-wake rise ignored before valid signature");
}

void wakeLimits(Part p) {
    const auto sleepFrames = p.direct() ? 2u : 5u;
    Rig lostTime(p);
    lostTime.m.hooks.observing = {};
    Power request(lostTime.owner);
    lostTime.m.power = 0x28000000;
    lostTime.m.hooks.selected = [&] {
        if (lostTime.m.bus.sessions == sleepFrames) lostTime.m.bus.advance(-1);
    };
    const auto sleep = finish(lostTime,request,request.startSleep(light,deadline));
    lostTime.m.bus.advance(1);
    check(sleep.detail.code == C::ClockError && sleep.first == Effect::Possible &&
          flags(sleep.detail.open,false,false,false,true) && lostTime.m.asleep &&
          request.startWake(deadline,2).detail.code == C::NotReady && lostTime.m.log.size() == sleepFrames,
          "clock regression on sleep write requires external reset");

    Rig regressed(p);
    regressed.m.hooks.observing = {};
    Power wake(regressed.owner);
    regressed.m.power = 0x28000000;
    check(finish(regressed,wake,wake.startSleep(light,deadline)).detail.code == C::Success,
          "sleep before clock regression");
    regressed.m.bus.advance(-1);
    const auto clock = wake.startWake(regressed.m.bus.nowUs,2);
    regressed.m.bus.advance(1);
    check(clock.detail.code == C::ClockError && clock.detail.attempt.invalidTime &&
          clock.detail.attempt.deadlineReached && !clock.detail.attempts &&
          wake.startWake(deadline,2).detail.code == C::NotReady && regressed.m.log.size() == sleepFrames,
          "uncertain clock at wake requires external reset");

    for (unsigned k = 0; k < 5; ++k) {
        Rig rig(p);
        Power work(rig.owner);
        auto& m = rig.m;
        m.power = 0x28000000;
        check(finish(rig,work,work.startSleep(light,deadline)).detail.code == C::Success,"sleep for limits");
        clearLog(m);
        m.spiWake = k != 0;
        m.wakeDelay = 100;
        auto r = work.startWake(deadline,3);
        if (k == 2) m.bus.advance(2000);
        if (k == 3) m.reset();
        if (k == 4) m.fault(3).corruptReply = 0xFFFFFFFFu;
        r = finish(rig,work,r);
        constexpr C codes[]{C::ByteOrder,C::NotReady,C::Deadline,C::Invalidated,C::FloatingBus};
        constexpr unsigned counts[]{4,5,1,1,3};
        check(r.detail.code == codes[k] && m.log.size() == counts[k] && flags(r.detail.open),
              "bounded wake failure");
        for (std::size_t n = 0; n < m.log.size(); ++n)
            check(m.log[n].requested == readWord(p,k && n >= 2 ? 0x74 : 0x64),"poll only current address");
        closed(rig);
        check(work.startWake(deadline,2).detail.code == C::NotReady,"no second wake after uncertain exit");
        if (k != 3) m.reset();
        check(rig.owner.notify(OwnerEvent::ExternalReset) &&
              rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success,"recover by external reset");
    }
}
void faults(Part p) {
    constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                        C::Invalidated,C::CleanupError};
    // Selection, sleep, each disable, enable and the ignored wake read.
    for (unsigned path = 0; path < 6; ++path) for (unsigned k = 0; k < 6; ++k) {
        Rig rig(p);
        Power work(rig.owner);
        auto& m = rig.m;
        m.power = 0x28000000;
        if (path == 4) (void)finish(rig,work,work.startCoreDisable(true,deadline));
        if (path == 5) (void)finish(rig,work,work.startSleep(light,deadline));
        clearLog(m);
        constexpr unsigned at[]{2,5,5,6,2,1};
        const auto n = at[path] - (p.direct() && at[path] >= 5 ? 3u : 0u);
        auto& f = m.fault(n);
        const auto size = path == 5 ? readWord(p,0x64).size() : 7u;
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = size-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = size;
        if (k == 5) f.releaseAfter = 1;
        auto r = finish(rig,work,path == 0 ? work.startSelect({Mode::D2},deadline) :
            path == 1 ? work.startSleep(light,deadline) :
            path == 5 ? work.startWake(deadline,2) : work.startCoreDisable(path != 4,deadline));
        const auto& d = r.detail;
        const bool possible = (path != 5 && k) || path == 3;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n &&
              flags(d.open,false,false,false,possible,k == 5) && d.nativeError == (k ? 0 : -9) &&
              d.cleanupError == (k == 5 ? -6 : 0) && d.attempt.lateReturn() == (k == 3) &&
              m.bus.sessions == n-(k ? 0u : 1u) && work.check().detail.code == C::InvalidRequest,
              "power fault and open flags");
        if (path == 1 && k) {
            check(m.asleep == (k >= 2 && k != 4) && r.first == Effect::Possible,"lost sleep reply");
            closed(rig);
            if (k == 2) {
                m.fault(n) = {};
                check(finish(rig,work,work.startWake(deadline,2)).detail.code == C::Success &&
                      m.log.size() == n+3 && !m.asleep,"explicit wake after lost sleep");
            }
        }
        if (path == 3) {
            check(r.first == Effect::Completed && bool(m.power & 0x200000) == (k >= 2 && k != 4),
                  "partial core disable");
            closed(rig);
        }
        if (path == 5) check(m.log.front().wake == (k != 0),"ignored wake effect despite RX failure");
        if (k == 5) m.release();
    }
}
#else
static_assert(!enabled<Work>);
#endif
} // namespace

int main() {
    const auto exercise = [](Part p) {
        ordinary(p);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
        transitions(p,light,false);
        transitions(p,{Mode::D2,true},true);
        transitions(p,deep,false);
        clocks(p);
        refusals(p);
        delayedDeepSleep(p);
        interrupted(p);
        hostGuards(p);
        wakeLimits(p);
        faults(p);
        guards(p);
        failuresAtLaunch(p);
        for (auto mode : Bytes{0,1,2,3}) {
            if (p.first() && mode == 1) continue;
            for (auto target : {P::A,P::B}) for (bool down : {false,true}) {
                if (p.direct()) {
                    for (auto hz : {10000000u,12000000u}) transcript(p,mode,target,hz,down);
                } else for (auto hz : {20000000u,40000000u,80000000u}) transcript(p,mode,target,hz,down);
            }
        }
#endif
    };
    for (auto p : parts) exercise(p);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            ordinary(q);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
            transitions(q,light,false);
            transitions(q,{Mode::D2,true},true);
            transitions(q,deep,false);
            clocks(q);
            for (bool down : {false,true}) transcript(q,0,P::A,q.rate.hz,down);
#endif
        });
        exercise(p);
    }
#endif
    return failures ? 1 : 0;
}
