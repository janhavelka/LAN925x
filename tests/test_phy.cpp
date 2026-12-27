#include "support/MiiRig.h"

namespace {
using namespace mii_test;
using Frames = std::vector<Bytes>;

PhyPortResult snapshot(Rig& rig, std::uint16_t limit = 1) {
    Controller::PhyPorts work(rig.owner);
    auto r = work.startSnapshot(deadline,limit);
    check(r.detail.attempts <= 2,"snapshot start bound");
    for (unsigned i = 0; i < 64 && r.detail.code == C::Pending; ++i) {
        check(!r.snapshot && work.startSnapshot(deadline,1).detail.code == C::Busy &&
              rig.work.startClearPortErrors(0,deadline,1).detail.code == C::Busy,"exclusive snapshot");
        const auto n = r.detail.attempts;
        r = work.check();
        check(r.detail.attempts-n <= 2,"snapshot step bound");
    }
    check(r.detail.code != C::Pending && work.check().detail.code == C::InvalidRequest,"terminal");
    return r;
}

Frames expected(Part p, unsigned ports, bool detection, int clear = -1, unsigned polls = 1) {
    Frames frames;
    auto read = [&](Byte lo) {
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    auto csr = [&](unsigned a, Byte width = 1, int value = -1) {
        if (p.direct()) {
            frames.push_back(directWord(a,width,value < 0 ? std::nullopt : std::optional<Word>{Word(value)}));
            return;
        }
        frames.push_back(read(4));
        if (value >= 0) frames.push_back({2,3,0,Byte(value),0,0,0});
        frames.push_back({2,3,4,Byte(a),Byte(a >> 8),width,Byte(value < 0 ? 192 : 128)});
        for (unsigned n = 0; n < polls; ++n) frames.push_back(read(4));
        if (value < 0) frames.push_back(read(0));
    };
    auto guard = [&] { csr(0x516); csr(0x517); csr(0x510,2); };
    if (clear < 0) {
        csr(7);
        csr(0x30C);
        for (unsigned i = 0; i < ports; ++i) {
            csr(0x300+2*i,2);
            csr(0x308+i);
            csr(0x310+i);
        }
        csr(0x510,2);
    } else {
        csr(7); csr(0x510,2); csr(0x516); csr(0x517); csr(0x517,1,1);
        guard();
    }
    if (detection) {
        for (unsigned i = 0; i < ports; ++i) csr(0x518+i);
        if (clear < 0) csr(0x510,2);
        else {
            guard(); csr(0x518+unsigned(clear),1,0);
            guard(); csr(0x517,1,0); csr(0x517);
        }
    }
    return frames;
}

void exact(const Rig& rig, const OperationResult& d, const Frames& frames) {
    const auto& m = rig.m;
    check(d.code == C::Success && d.attempts == frames.size() && flags(d.open) &&
          m.log.size() == frames.size() && m.bus.sessions == frames.size(),"exchange bound");
    std::size_t total{};
    for (std::size_t i = 0; i < frames.size() && i < m.log.size(); ++i) {
        const auto& f = m.log[i];
        total += frames[i].size();
        check(f.requested == frames[i] && f.reported.received == frames[i].size() &&
              f.miso.size() == frames[i].size() && f.clocked == frames[i].size() &&
              f.released && f.deadline == deadline && f.error == Error::None,"wire vector");
    }
    check(total == d.sent && total == d.received,"wire totals");
}

void passive(Part p, Byte mode, bool detection) {
    Rig rig(p,mode);
    auto& m = rig.m;
    const unsigned ports = mode >= 2 ? 3 : 2;
    m.core[0x510] = detection ? 6 : 2;
    m.core[0x516] = 1;
    m.core[0x220] = 0x7F;
    m.core[0x120] = 0x13;
    m.core[0x98E] = 1;
    m.core[0x518] = 0x2B;
    m.core[0x519] = 0x14;
    m.core[0x51A] = 1;
    m.core[0x302] = 42;
    m.core[0x303] = 63;
    m.core[0x309] = 21;
    m.core[0x311] = 9;
    for (unsigned i = 0; i < 257; ++i) {
        m.portErrors(0,true,true,true,true);
        m.processingError();
    }
    m.portErrors(2,true,false,false,true);
    m.primaryInterrupts[1] = m.phys[1][29] = 0x236;
    m.phys[1][1] = 0x781B;
    m.phys[1][6] = 0x12;
    const auto prior = m.core;
    const auto phys = m.phys;
    m.advanceWatchdogs(0);
    m.busyReads = 1;
    const auto r = snapshot(rig,2);
    exact(rig,r.detail,expected(p,ports,detection,-1,2));
    check(r.detail.operation == Operation::PhyPortsRead && r.generation == m.generation &&
          r.snapshot && !m.miReads && !m.miWrites && m.phys == phys &&
          m.primaryInterrupts[1] == 0x236,"passive query leaves PHY and interrupt state");
    for (const auto& frame : m.log) check(!frame.coreWrite && !frame.staged,"no ESC write or staging");
    auto after = prior;
    after[0x110] |= 2;
    check(m.core == after,"only PDI watchdog reload");
    if (!r.snapshot) return;
    const auto& s = *r.snapshot;
    const auto& q = s.ports;
    check(s.portCount == ports && s.processingErrors == 255 && s.linkDetection == detection &&
          q[0].invalidFrames == 255 && q[0].receive == 255 && q[0].forwarded == 255 &&
          q[0].lostLink == 255 && q[1].invalidFrames == 42 && q[1].receive == 63 &&
          q[1].forwarded == 21 && q[1].lostLink == 9 && q[2].invalidFrames == unsigned(ports == 3) &&
          q[2].lostLink == unsigned(ports == 3) && !q[2].receive,"independent saturating counters");
    for (unsigned i = 0; i < 3; ++i)
        check(detection && i < ports ? q[i].status == prior[0x518+i] : !q[i].status,"scan availability");
}

void clearPort(Part p, Byte mode, unsigned port) {
    Rig rig(p,mode);
    auto& m = rig.m;
    m.core[0x510] = 6;
    m.core[0x518] = 3;
    m.core[0x519] = 0x10;
    m.core[0x51A] = 4;
    const auto prior = m.core;
    m.core[0x518+port] |= Byte(port == 0 ? 8 : port == 1 ? 32 : 40);
    const auto before = m.core;
    m.busyReads = 1;
    auto r = rig.finish(rig.work.startClearPortErrors(port,deadline,2));
    const unsigned count = mode < 2 ? 2 : 3;
    exact(rig,r.detail,expected(p,count,true,int(port),2));
    check(r.detail.operation == Operation::PhyPortClear && r.port == port &&
          r.claim == Effect::Completed && r.release == Effect::Completed && r.portClear == Effect::Completed &&
          !r.data && !r.restored && r.read == Effect::None && r.write == Effect::None &&
          !m.miReads && !m.miWrites && m.core == prior,"only the selected latch changed");
    for (unsigned i = 0; i < 3; ++i)
        check(i < count ? r.beforeClear[i] == before[0x518+i] : !r.beforeClear[i],"pre-clear evidence");
}

void conflicts(Part p) {
    Rig rig(p);
    auto& w = rig.work;
    Controller::PhyPorts ports(rig.owner);
    unsigned callbacks{};
    rig.m.hooks.observing = [&] { ++callbacks; };
    for (auto index : {2u,3u,256u,0xFFFFFFFFu})
        check(w.startClearPortErrors(index,deadline,1).detail.code == C::InvalidRequest,"missing port");
    check(ports.startSnapshot(deadline,0).detail.code == C::InvalidRequest &&
          w.startClearPortErrors(0,deadline,0).detail.code == C::InvalidRequest &&
          w.startInterruptMask(P::A,1,1,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startInterruptMask(P::B,0x400,0,deadline,2,1).detail.code == C::InvalidRequest &&
          !callbacks && rig.m.log.empty(),"silent refusals");
    for (unsigned issue = 0; issue < 8; ++issue) {
        Rig bad(p,3);
        auto& m = bad.m;
        m.core[0x510] = issue ? 6 : 2;
        if (issue == 1) m.core[0x516] = 1;
        if (issue == 2) m.core[0x517] = 2;
        if (issue == 3) m.ignoreMiClaim = true;
        m.core[0x518] = issue == 4 ? 1 : 9;
        if (issue == 5) m.core[0x51A] = 0x20;
        if (issue == 6) m.fault(p.direct() ? 13 : 52).corruptReply = 2; // forced after bank read
        if (issue == 7) m.fault(p.direct() ? 14 : 56).corruptReply = 3; // detection disabled
        const auto before = m.core;
        const auto r = bad.finish(bad.work.startClearPortErrors(0,deadline,1));
        check(r.detail.code != C::Success && r.portClear == Effect::None &&
              m.core[0x518] == before[0x518] && m.core[0x51A] == before[0x51A] &&
              flags(r.detail.open,issue == 3 || issue >= 6),"no clear without guards");
        if (issue == 4 || issue == 5)
            check(r.detail.code == C::NotReady && !m.core[0x517] && r.release == Effect::Completed,
                  "no target evidence or pending peer released safely");
    }
    for (bool pending : {false,true}) {
        Rig bank(p,3);
        auto& m = bank.m;
        m.core[0x510] = 6;
        m.core[0x518] = 3;
        m.core[0x519] = pending ? 9 : 1;
        m.core[0x51A] = pending ? 36 : 4;
        const auto all = bank.finish(bank.work.startClearPortBank(deadline,1));
        if (pending) exact(bank,all.detail,expected(p,3,true,0));
        check(all.detail.operation == Operation::PhyBankClear && !all.port && !all.data &&
              all.detail.code == (pending ? C::Success : C::NotReady) && flags(all.detail.open) &&
              all.portClear == (pending ? Effect::Completed : Effect::None) &&
              all.beforeClear[1] == (pending ? 9 : 1) && all.beforeClear[2] == (pending ? 36 : 4) &&
              m.core[0x518] == 3 && m.core[0x519] == 1 && m.core[0x51A] == 4,"explicit bank clear");
    }
    Rig wrong(p);
    wrong.m.core[7] = 0x3F;
    wrong.m.core[0x510] = 6;
    wrong.m.core[0x518] = 8;
    wrong.m.core[0x51A] = 32;
    const auto stale = wrong.finish(wrong.work.startClearPortErrors(0,deadline,1));
    check(stale.detail.code == C::ConfigurationMismatch && stale.claim == Effect::None &&
          wrong.m.core[0x518] == 8 && wrong.m.core[0x51A] == 32,"stale route cannot hide a peer");
    Rig floating(p);
    floating.m.fault(p.direct() ? 27 : 108).corruptReply = 65535;
    auto mask = floating.finish(floating.work.startInterruptMask(P::A,2,2,deadline,2,1));
    check(mask.detail.code == C::FloatingBus && mask.restored && !floating.m.miWrites &&
          flags(mask.detail.open),"floating mask cannot authorize a merge");
    Rig shifted(p);
    shifted.m.core[7] = 0x3F;
    check(snapshot(shifted).detail.code == C::ConfigurationMismatch && shifted.m.log.size() == (p.direct() ? 1u : 4u),
          "descriptor disagrees with routing");
    Rig change(p);
    change.m.core[0x510] = 6;
    change.m.fault(p.direct() ? 12 : 48).corruptReply = 2;
    const auto late = snapshot(change);
    check(late.detail.code == C::Invalidated && !late.snapshot,"changed detection invalidates bank");
    Rig race(p);
    race.m.core[0x510] = 6;
    race.m.core[0x518] = 8;
    auto clearing = race.work.startClearPortErrors(0,deadline,1);
    while (clearing.detail.code == C::Pending && !clearing.beforeClear[1]) clearing = race.work.check();
    race.m.core[0x519] = 0x21;
    clearing = race.finish(clearing);
    check(clearing.detail.code == C::Success && clearing.beforeClear[1] == 0 &&
          race.m.core[0x519] == 1,"racing peer evidence can be lost despite a clean guard");
    Rig other(p);
    auto pending = ports.startSnapshot(deadline,1);
    check(snapshot(other).snapshot && pending.detail.code == C::Pending,"independent binding");
    rig.m.reset();
    pending = ports.check();
    check(pending.detail.code == C::Invalidated && !pending.snapshot,"generation between steps");
}

void linkEdges(Part p) {
    for (bool alternate : {false,true}) {
        Rig rig(p,2,2);
        auto& m = rig.m;
        auto& phy = m.phys[1];
        phy[17] = alternate ? 0x40 : 0;
        phy[30] = 0;
        m.setPhyLink(1,true);
        auto link = [&] { return rig.finish(rig.work.startConsumeLink(P::B,deadline,2,1)).data; };
        check(link() == 0x7809 && !phy[29] && !m.primaryInterrupts[1],"masked rising edge");
        m.setPhyLink(1,false);
        check(!phy[29] && !m.primaryInterrupts[1],"masked falling edge");
        check(rig.finish(rig.work.startInterruptMask(P::B,0x210,0x210,deadline,2,1)).data == 0x210,
              "enable both link edges");
        m.setPhyLink(1,true);
        m.setPhyLink(1,false);
        check(phy[29] == 0x200 && !m.primaryInterrupts[1],"no falling edge on already low register 1.2");
        m.setPhyLink(1,true);
        check(link() == 0x7809 && link() == 0x780D,"observe recovery before next drop");
        m.setPhyLink(1,false);
        check(phy[29] == 0x210 && m.primaryInterrupts[1] == (alternate ? 0 : 16) &&
              link() == 0x7809 && phy[29] == 0x210 && !m.primaryInterrupts[1],"separate flags and signals");
        m.phys[2][30] = 0x210;
        m.setPhyLink(2,true);
        check(!m.phys[2][29] && !m.primaryInterrupts[2],"external PHY has no integrated interrupt logic");
    }
}

void evidence(Part p) {
    Rig rig(p,3);
    auto& m = rig.m;
    auto& w = rig.work;
    m.core[0x510] = 6;
    m.phys[2][3] = 0xC14B;
    m.phys[2][31] = 0x1FF8;
    m.phys[1][31] = 0x14;
    m.phys[2][27] = m.phys[1][27] = 0x2010;
    m.phys[1][26] = m.phys[2][26] = 65535;
    m.phys[2][5] = 0x4101;
    m.phys[2][8] = 0x2345;
    auto read = [&](P phy, Byte number) {
        m.log.clear();
        m.bus.sessions = 0;
        auto r = rig.finish(w.startRead(phy,number,deadline,2,1));
        exact(rig,r.detail,wire(p,40000000,phy == P::A ? 2 : 1,number,{},1));
        return r.data.value_or(0);
    };
    const PhyIdentity id{read(P::A,2),read(P::A,3)};
    check(id.identifier() == 0xB002C14B && id.model() == 20 && id.revision() == 11 &&
          read(P::B,2) == 0xB001 && read(P::A,5) == 0x4101 && read(P::A,8) == 0x2345,"PHY identity and partner");
    const auto a = phyMode(read(P::A,31),read(P::A,27));
    const auto b = phyMode(read(P::B,31),read(P::B,27));
    check(a.autoDone && a.speed == PhyMode::Speed::Mbps100 && a.fullDuplex == true &&
          !a.reversedPolarity && !a.resolvedMdix && !b.autoDone && b.speed == PhyMode::Speed::Mbps10 &&
          b.fullDuplex == true && b.reversedPolarity == true && !b.resolvedMdix,"mode and unavailable data");
    for (unsigned i = 0; i < 8; ++i) {
        auto mode = phyMode(std::uint16_t(i*4));
        check(!mode.reversedPolarity && !mode.resolvedMdix &&
              ((i%4 == 0 || i%4 == 3) ? !mode.fullDuplex : mode.fullDuplex == (i >= 4)),"speed encoding");
    }
    check(read(P::A,26) == 65535 && read(P::A,26) == 65535,"symbol count retained");
    m.symbolError(1);
    m.symbolError(2);
    check(!read(P::A,26) && read(P::B,26) == 65535,"16-bit rollover only at 100BASE-TX");
    auto link = [&] { return rig.finish(w.startConsumeLink(P::A,deadline,2,1)).data.value_or(0); };
    m.setPhyLink(2,true);
    m.phys[2][1] = 0x781F;
    m.phys[2][30] = 0x2B6;
    m.primaryInterrupts[2] = m.phys[2][29] = 0x226;
    const auto first = link();
    check(m.primaryInterrupts[2] == 0x206 && m.phys[2][29] == 0x226,
          "basic read releases remote fault without consuming flags");
    m.setPhyLink(2,false);
    check(m.primaryInterrupts[2] == 0x10 && m.phys[2][29] == 0x236,
          "drop releases link up and negotiation signals but retains their flags");
    m.setPhyLink(2,true);
    check(m.primaryInterrupts[2] == 0x210,"live recovery leaves link down pending");
    const PhyLinkEvidence pair{first,link()};
    check(pair.firstUp() && !pair.currentUp() && pair.remoteFault() && pair.jabber() &&
          m.primaryInterrupts[2] == 0x200 && (link() & 4) && m.phys[2][29] == 0x236,"flap between reads");
    m.setPhyLink(2,false);
    m.setPhyLink(2,true);
    m.scanLink(2);
    check(m.primaryInterrupts[2] == 0x200 && (link() & 4) && !(m.core[0x51A] & 1),
          "core poll can hide a flap and release link down");
    m.phys[2][6] = 0x12;
    m.primaryInterrupts[2] |= 6; // New page and parallel detection events after recovery.
    check(rig.finish(w.startConsumeExpansion(P::A,deadline,2,1)).data == 0x12 &&
          !m.phys[2][6] && m.primaryInterrupts[2] == 0x200 && m.phys[2][29] == 0x236,
          "expansion read releases the new signals and preserves flags");
    m.log.clear();
    m.bus.sessions = 0;
    auto mask = rig.finish(w.startInterruptMask(P::A,0x280,0x200,deadline,2,1));
    exact(rig,mask.detail,wire(p,40000000,2,30,0x236,1));
    check(m.phys[2][30] == 0x236 && m.phys[1][30] == 0x82,"interrupt enables");
    m.log.clear();
    m.fault(p.direct() ? 23 : 92).loseAfter = 0;
    const auto reads = m.miReads;
    const auto lost = rig.finish(w.startConsumeInterrupts(P::A,deadline,2,1));
    check(!lost.data && lost.read == Effect::Possible && flags(lost.detail.open,true,true) &&
          !m.phys[2][29] && !m.primaryInterrupts[2] && m.miReads == reads+1,"lost interrupt not replayed");
}

enum class Path { Snapshot, Clear, Bank, Mode, Recheck, Identity };

#if defined(LAN925X_ENABLE_PHY_ID_WRITE) && LAN925X_ENABLE_PHY_ID_WRITE
void identity(Part p) {
    Rig denied(p);
    denied.m.core[0x516] = 1;
    const auto busy = denied.finish(denied.work.startWriteIdentity(P::A,2,7,deadline,2,1));
    check(busy.detail.code == C::Busy && busy.claim == Effect::None &&
          !denied.m.miWrites && flags(busy.detail.open),"identity requires management assignment");
    Rig stale(p);
    stale.m.fault(p.direct() ? 16 : 64).corruptReply = 1; // Selected A reads back as B.
    const auto wrong = stale.finish(stale.work.startWriteIdentity(P::A,3,7,deadline,2,1));
    check(wrong.detail.code == C::Invalidated && wrong.write == Effect::None &&
          !stale.m.miWrites && flags(wrong.detail.open,true),"identity selector mismatch");
    for (Byte mode : {Byte(2),Byte(3)}) for (auto target : {P::A,P::B}) {
        const Byte ext = mode == 2 ? 2 : 0;
        const Byte address = target == P::B ? 1 : mode == 2 ? 0 : 2;
        Rig rig(p,mode,ext);
        auto& m = rig.m;
        auto& w = rig.work;
        unsigned callbacks{};
        m.hooks.observing = [&] { ++callbacks; if (p.direct()) m.bus.advance(1); };
        for (auto n : {1u,4u,18u,0x10002u})
            check(w.startWriteIdentity(target,n,7,deadline,2,1).detail.code == C::InvalidRequest,
                  "only identification registers");
        check(w.startWriteIdentity(P::External,2,7,deadline,2,1).detail.code == C::InvalidRequest &&
              w.startWriteIdentity(target,3,65536,deadline,2,1).detail.code == C::InvalidRequest &&
              w.startWriteIdentity(target,2,7,deadline,1,1).detail.code == C::InvalidRequest &&
              !callbacks && m.log.empty(),"silent identity refusals");
        auto expectedPhys = m.phys;
        const auto before = m.core;
        for (Byte n : {Byte(2),Byte(3)}) {
            m.log.clear();
            m.bus.sessions = 0;
            const std::uint16_t value = n == 2 ? 0xFFFF : 0x1357;
            expectedPhys[address][n] = value;
            const auto r = rig.finish(w.startWriteIdentity(target,n,value,deadline,2,1));
            exact(rig,r.detail,wire(p,40000000,address,n,value,1,false,true));
            check(r.detail.operation == Operation::PhyIdentityWrite && r.data == value &&
                  r.registerNumber == n && r.phyAddress == address && r.read == Effect::None &&
                  r.write == Effect::Completed && r.restored && !m.miReads &&
                  m.miWrites == unsigned(n-1) && m.phys == expectedPhys && m.core == before,
                  "one word, no PHY read, independent peer and unchanged startup identity");
        }
        check(rig.finish(w.startRead(target,2,deadline,2,1)).data == 0xFFFF &&
              rig.finish(w.startRead(target,3,deadline,2,1)).data == 0x1357,"identity readback");
    }
}
#endif

#if defined(LAN925X_ENABLE_PHY_ALTINT) && LAN925X_ENABLE_PHY_ALTINT
void alternate(Part p) {
    Rig rig(p);
    auto& w = rig.work;
    auto& m = rig.m;
    for (auto mask : {0u,1u,1024u,65538u})
        check(w.startInterruptRecheck(P::A,mask,deadline,2,1).detail.code == C::InvalidRequest &&
              m.log.empty(),"invalid flag mask");
    for (bool recheck : {true,false}) {
        Rig bad(p);
        bad.m.fault(p.direct() ? 27 : 108).corruptReply = 65535;
        const auto result = bad.finish(recheck ? bad.work.startInterruptRecheck(P::A,16,deadline,2,1)
                                               : bad.work.startAlternateInterrupts(P::A,true,deadline,2,1));
        check(result.detail.code == C::FloatingBus && result.restored && flags(result.detail.open) &&
              !bad.m.miWrites && !result.data,"floating mode cannot authorize a write");
    }
    m.phys[0][17] = 0x2002;
    m.phys[0][29] = 0x230;
    auto enable = rig.finish(w.startAlternateInterrupts(P::A,true,deadline,2,1));
    exact(rig,enable.detail,wire(p,40000000,0,17,0x2040,1));
    check(m.phys[0][17] == 0x2042 && m.phys[0][29] == 0x230,"preserve power and energy");
    m.log.clear();
    m.bus.sessions = 0;
    auto recheck = rig.finish(w.startInterruptRecheck(P::A,0x30,deadline,2,1));
    exact(rig,recheck.detail,wire(p,40000000,0,17,0x30,1,true));
    check(recheck.registerNumber == 29 && recheck.data == 0x30 && m.phys[0][29] == 0x210 &&
          m.phys[0][17] == 0x2042 && m.miReads == 2 && m.miWrites == 2,"link down remains active");
    m.setPhyLink(0,true);
    m.phys[0][1] |= 16;
    m.phys[0][29] |= 32;
    check(rig.finish(w.startInterruptRecheck(P::A,0x30,deadline,2,1)).data == 0x30 &&
          m.phys[0][29] == 0x230,"live recovery leaves latched link down and remote fault");
    check(rig.finish(w.startConsumeLink(P::A,deadline,2,1)).data == 0x7819 &&
          m.phys[0][29] == 0x230,"status read leaves alternate flags");
    m.phys[0][1] |= 16;
    check(rig.finish(w.startInterruptRecheck(P::A,0x30,deadline,2,1)).data == 0x30 &&
          m.phys[0][29] == 0x220,"link up permits clearing link down alone");
    auto disable = rig.finish(w.startAlternateInterrupts(P::A,false,deadline,2,1));
    auto primary = rig.finish(w.startInterruptRecheck(P::A,0x30,deadline,2,1));
    check(disable.data == 0x2000 && primary.detail.code == C::ConfigurationMismatch &&
          m.miWrites == 5 && primary.restored && flags(primary.detail.open) &&
          m.phys[0][29] == 0x220 && rig.owner.state() == AccessState::Uncertain,
          "never write flags in primary mode");
    check(rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success,"revalidate after mode mismatch");

    // All nine deassertion conditions, including distinct live and latched links.
    auto& phy = m.phys[1];
    phy[17] = 0x42;
    phy[29] = 0x3FE;
    phy[1] = 0x7839;
    phy[5] = 0x4101;
    phy[6] = 0x12;
    m.wakeInterrupt[1] = true;
    m.setPhyLink(1,true);
    auto all = [&] { return rig.finish(w.startInterruptRecheck(P::B,0x3FE,deadline,2,1)).data; };
    check(all() == 0x3FE && phy[29] == 0x3FE,"no alternate source released");
    phy[17] = 0x40;
    phy[1] = 0x7809;
    phy[5] = 1;
    phy[6] = 0;
    m.wakeInterrupt[1] = false;
    m.setPhyLink(1,false);
    check(all() == 0x3FE && phy[29] == 16,"link down alone still active");
    m.setPhyLink(1,true);
    check(rig.finish(w.startConsumeLink(P::B,deadline,2,1)).data == 0x7809 &&
          all() == 0x3FE && !phy[29],"last alternate source released");
}
#endif

void faults(Part p, Path path) {
    const bool sample = path == Path::Snapshot;
    const bool bank = path == Path::Bank;
    const bool clear = bank || path == Path::Clear;
    const bool recheck = path == Path::Recheck;
    const bool id = path == Path::Identity;
    const bool alt = !sample && !clear && !id;
    const auto frames = id ? wire(p,40000000,1,2,0x1234,1,false,true)
                      : alt ? wire(p,40000000,1,17,recheck ? 0x10 : 64,1,recheck)
                            : expected(p,3,true,bank ? 0 : clear ? 1 : -1);
    for (std::size_t n = 1; n <= frames.size(); ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p,2);
        auto& m = rig.m;
        m.core[0x510] = 6;
        m.core[0x519] = 0x29;
        m.phys[1][17] = recheck ? 64 : 0;
        m.phys[1][29] = 0x10;
        if (recheck) {
            m.setPhyLink(1,true);
            m.phys[1][1] |= 4; // The source has gone away before acknowledgement.
        }
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = frames[n-1].size()-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        OperationResult d{};
        MiiResult r{};
        if (sample) {
            const auto s = snapshot(rig);
            d = s.detail;
            check(!s.snapshot,"no partial snapshot");
        } else {
            if (bank) r = rig.finish(rig.work.startClearPortBank(deadline,1));
            else if (clear) r = rig.finish(rig.work.startClearPortErrors(1,deadline,1));
#if defined(LAN925X_ENABLE_PHY_ID_WRITE) && LAN925X_ENABLE_PHY_ID_WRITE
            else if (id) r = rig.finish(rig.work.startWriteIdentity(P::B,2,0x1234,deadline,2,1));
#endif
#if defined(LAN925X_ENABLE_PHY_ALTINT) && LAN925X_ENABLE_PHY_ALTINT
            else if (recheck) r = rig.finish(rig.work.startInterruptRecheck(P::B,16,deadline,2,1));
            else r = rig.finish(rig.work.startAlternateInterrupts(P::B,true,deadline,2,1));
#endif
            d = r.detail;
        }
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const ServiceFault fault(p.direct(),frames,n,k);
        const auto release = frames.size()/(p.direct() ? 1u : 4u)-2;

        const auto miRead = alt ? fault.effect(20,22) : Effect::None;
        const auto miWrite = id ? fault.effect(27,29) :
                             alt ? fault.effect(recheck ? 38 : 37,recheck ? 40 : 39) : Effect::None;
        const auto claimField = clear ? 4u : 3u;
        const bool claim = !sample && fault.effect(claimField,claimField) != Effect::None;
        const bool command = miRead == Effect::Possible || miWrite == Effect::Possible;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.data &&
              m.bus.sessions == n - (k ? 0u : 1u) && r.read == miRead && r.write == miWrite &&
              r.portClear == (clear ? fault.effect(14,14) : Effect::None) &&
              flags(d.open,claim,command,fault.outstanding,
                    fault.uncertainWrite || miWrite == Effect::Possible,k >= 5) &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3),"failure facts and recovery flags");
        if (n == 1 && !k) {
            check(rig.owner.state() == AccessState::Ready,"unstarted");
            continue;
        }
        check(rig.owner.state() == (k == 4 ? AccessState::Closed : AccessState::Uncertain) &&
              rig.run().detail.code == C::NotReady && m.log.size() == n,"no replay");
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
        }
        m.finishMi();
        if (k == 4) continue;
        const bool written = id ? fault.committed(27) : alt && fault.committed(recheck ? 38 : 37);
        check(m.core[0x517] == unsigned(!sample && fault.committed(claimField) && !fault.committed(release)) &&
              m.core[0x519] == (clear && fault.committed(14) ? 1 : 0x29) &&
              m.miReads == unsigned(alt && fault.committed(20)) && m.miWrites == unsigned(written) &&
              m.phys[1][2] == (id && written ? 0x1234 : 0xB001) &&
              m.phys[1][17] == (recheck || (alt && written) ? 64 : 0) &&
              m.phys[1][29] == (recheck && written ? 0 : 16),"delayed effects");
    }
}
} // namespace

int main() {
    const auto exercise = [](Part p) {
        for (Byte mode : {Byte(0),Byte(1),Byte(2),Byte(3)}) {
            if (mode == 1 && p.first()) continue;
            passive(p,mode,false);
            passive(p,mode,true);
            for (unsigned i = 0; i < (mode < 2 ? 2u : 3u); ++i) clearPort(p,mode,i);
        }
        conflicts(p);
        linkEdges(p);
        evidence(p);
        faults(p,Path::Snapshot);
        faults(p,Path::Clear);
        faults(p,Path::Bank);
#if defined(LAN925X_ENABLE_PHY_ID_WRITE) && LAN925X_ENABLE_PHY_ID_WRITE
        identity(p);
        faults(p,Path::Identity);
#endif
#if defined(LAN925X_ENABLE_PHY_ALTINT) && LAN925X_ENABLE_PHY_ALTINT
        alternate(p);
        faults(p,Path::Mode);
        faults(p,Path::Recheck);
#endif
    };
    for (auto p : parts) exercise(p);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            passive(q,0,true);
            clearPort(q,3,1);
        });
        exercise(p);
    }
#endif
    return failures ? 1 : 0;
}
