#include <LAN925x/Controller.h>
#include "support/ChipModel.h"

#include <cstdio>
#include <type_traits>

namespace {
using namespace lan925x;
using namespace fixture;
using C = OperationCode;
using P = MiiPhy;
using Work = Controller::Mii;
using Effect = CoreEffect;
using Medium = ExternalPhy::Medium;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr,"FAIL: %s\n",message);
}

struct Part {
    Device device;
    Map map;
    bool first() const { return map.part == 0x9252; }
};
constexpr Part parts[]{{Device::Lan9252,compat52},{Device::Lan9253,compat53},{Device::Lan9254,compat54}};

bool flags(const OpenConditions& o, bool claim = false, bool command = false,
           bool csr = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           !o.eepromClaimUnresolved && !o.eepromCommandOutstanding &&
           o.miiClaimUnresolved == claim && o.miiCommandOutstanding == command &&
           o.csrCommandOutstanding == csr && o.writePossiblyCommitted == write && o.busNotReleased == cs;
}

struct Rig {
    ChipModel m;
    Controller owner;
    Work work;
    explicit Rig(Part p, Byte mode = 0, std::optional<Word> external = {}, Word hz = 40000000,
                 Medium medium = Medium::Copper)
        : m(p.map), owner(m.port(),{p.device,SpiPdi::Compatibility,0x1234,3,hz,80000000,true},
              {0x5678,mode,1,p.first() ? std::nullopt : std::optional<Byte>{0}}),
          work(owner,external ? std::optional<ExternalPhy>{{*external,medium == Medium::Copper,medium}}
                              : std::nullopt) {
        m.elapsed = 0;
        m.setStrapInputs(std::uint16_t((p.first() ? 0 : 0xC0) | mode));
        m.reset();
        Work closed(owner);
        check(closed.startRead(P::A,2,deadline,2,1).detail.code == C::NotReady && m.log.empty(),"closed");
        const auto start = owner.startup(deadline,{2,1,1});
        check(start.detail.code == C::Success && start.validation.straps &&
              (*start.validation.straps & 3) == mode,"startup checked sampled mode");
        m.log.clear();
        m.bus.sessions = 0;
        m.core[0x512] = 17;
        m.core[0x513] = 31;
        m.core[0x514] = 0x34;
        m.core[0x515] = 0x12;
        for (unsigned i = 0; i < 3; ++i) {
            m.phys[i][2] = std::uint16_t(0xB000+i);
            m.phys[i][4] = 0x101;
            m.phys[i][30] = 0x82;
        }
    }

    MiiResult finish(MiiResult r) {
        for (unsigned i = 0; i < 300 && r.detail.code == C::Pending; ++i) {
            check(!r.data && owner.state() == AccessState::Validating &&
                  owner.readUserRam(0,1,deadline,1).detail.code == C::Busy &&
                  work.startRead(P::B,2,deadline,2,1).detail.code == C::Busy,"exclusive pending");
            const auto prior = r.detail.attempts;
            r = work.check();
            check(r.detail.attempts-prior <= 3,"bounded check");
        }
        check(r.detail.code != C::Pending,"bounded operation");
        return r;
    }
    MiiResult run(bool write = false, std::uint16_t limit = 2, std::uint16_t csr = 1) {
        auto r = write ? work.startWrite(P::B,30,0x280,0x200,deadline,limit,csr) :
                         work.startRead(P::A,2,deadline,limit,csr);
        check(r.detail.attempts <= 2,"bounded start");
        return finish(r);
    }
};

// One independent trace for each path. Verify every 0300/0304 transaction.
std::vector<Bytes> wire(Part p, Word hz, Byte phy, Byte reg, std::optional<Word> merged, unsigned polls) {
    std::vector<Bytes> frames;
    auto read = [&](Byte lo) {
        if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    auto csr = [&](Byte offset, std::optional<Word> data = {}) {
        const Byte width = offset == 0x10 || offset == 0x14 ? 2 : 1;
        frames.push_back(read(4));
        if (data) frames.push_back({2,3,0,Byte(*data),Byte(*data>>8),0,0});
        frames.push_back({2,3,4,offset,5,width,Byte(data ? 128 : 192)});
        for (unsigned i = 0; i < polls; ++i) frames.push_back(read(4));
        if (!data) frames.push_back(read(0));
    };
    auto guard = [&] { csr(0x16); csr(0x17); csr(0x10); };
    auto selectors = [&] { csr(0x12); csr(0x13); };
    auto command = [&](Word value) { guard(); csr(0x10,value); csr(0x10); csr(0x10); };
    csr(0x10); csr(0x16); csr(0x17); csr(0x17,1);
    guard(); selectors(); csr(0x14);
    guard(); csr(0x12,phy); csr(0x13,reg); selectors();
    command(0x100);
    guard(); csr(0x14);
    if (merged) {
        guard(); csr(0x14,merged); csr(0x14); selectors();
        command(0x200);
    }
    guard(); csr(0x12,17); csr(0x13,31); csr(0x14,0x1234);
    selectors(); csr(0x14);
    guard(); csr(0x17,0); csr(0x17);
    return frames;
}

void transcript(Part p, Byte mode, P target, Byte address, Word hz, bool write,
                Medium medium = Medium::Copper) {
    const bool external = target == P::External;
    Rig rig(p,mode,external ? std::optional<Word>{address} : std::nullopt,hz,medium);
    auto& m = rig.m;
    if (external) m.externalPhy = address;
    m.busyReads = 1;
    const Byte reg = write ? external ? 4 : 30 : 2;
    const Word expected = write ? external ? 0x501u : 0x202u : 0xB000u + address;
    const auto r = rig.finish(write ?
        rig.work.startWrite(target,reg,external ? 0x400 : 0x280,external ? 0x400 : 0x200,deadline,2,2) :
        rig.work.startRead(target,reg,deadline,2,2));
    const auto frames = wire(p,hz,address,reg,write ? std::optional<Word>{expected} : std::nullopt,2);
    const auto& d = r.detail;
    check(d.operation == (write ? Operation::MiiWrite : Operation::MiiRead) && d.code == C::Success &&
          d.attempts == (write ? 270u : 205u) && d.attempts == frames.size() &&
          m.bus.sessions == frames.size() && m.log.size() == frames.size() && flags(d.open) &&
          r.generation == m.generation && r.address == 0x517 && r.lastCommand == 0x40010517 &&
          r.initialStatus == 2 && r.lastStatus == 3 && r.chipMode == mode &&
          r.phyAddress == address && r.registerNumber == reg && r.ecatAccess == 0 &&
          r.pdiAccess == 0 && r.readPolls == 2 && r.writePolls == (write ? 2 : 0),"status and CS bound");
    std::size_t n{}, bytes{};
    for (const auto& frame : frames) {
        if (n >= m.log.size()) break;
        const auto& s = m.log[n++];
        bytes += frame.size();
        check(s.requested == frame && s.miso.size() == frame.size() && s.clocked == frame.size() &&
              s.reported.received == frame.size() && s.released && s.deadline == deadline &&
              s.error == Error::None,"exact MOSI, CS and RX");
    }
    check(r.data == expected && d.sent == bytes && d.received == bytes && r.restored &&
          r.claim == Effect::Completed && r.read == Effect::Completed &&
          r.write == (write ? Effect::Completed : Effect::None) && r.release == Effect::Completed &&
          m.miReads == 1 && m.miWrites == unsigned(write) && m.phys[address][reg] == expected &&
          m.core[0x512] == 17 && m.core[0x513] == 31 && m.core[0x514] == 0x34 &&
          m.core[0x515] == 0x12 && !m.core[0x517] && rig.owner.state() == AccessState::Ready,
          "completed, restored and released");
}

void refusals(Part p) {
    // Both routes have the same port descriptor. Only the sampled
    // Product ID reveals the swapped internal and external ports.
    Rig swapped(p,2,2);
    swapped.m.setStrapInputs(p.first() ? 3 : 0xC3);
    check(swapped.owner.notify(OwnerEvent::ExternalReset),"revoke prior generation");
    swapped.m.reset();
    const auto mismatch = swapped.owner.startup(deadline,{2,1,1});
    swapped.m.log.clear();
    check(mismatch.detail.code == C::ConfigurationMismatch && swapped.m.core[7] == 0x3F &&
          mismatch.validation.straps && (*mismatch.validation.straps & 3) == 3 &&
          swapped.run().detail.code == C::NotReady && swapped.m.log.empty(),"swapped straps close access");

    Rig rig(p);
    auto& w = rig.work;
    unsigned observations{};
    rig.m.hooks.observing = [&] { ++observations; };
    for (auto target : {P::A,P::B,P::External,static_cast<P>(255)}) {
        for (Word n : {0u,1u,2u,3u,4u,13u,14u,18u,29u,31u,32u,0x1001Eu})
            check(w.startWrite(target,n,31,1,deadline,2,1).detail.code == C::InvalidRequest,"no PHYADD or raw write");
        for (Word n : {1u,6u,13u,14u,29u,32u,0x10002u})
            check(w.startRead(target,n,deadline,2,1).detail.code == C::InvalidRequest,"no implicit effects");
    }
    check(w.startRead(P::External,2,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startRead(static_cast<P>(255),2,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startConsume(P::B,2,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startWrite(P::A,30,0,0,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startWrite(P::A,30,2,4,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startWrite(P::A,30,0x10002,2,deadline,2,1).detail.code == C::InvalidRequest &&
          rig.run(false,1).detail.code == C::InvalidRequest && rig.run(true,2,0).detail.code == C::InvalidRequest &&
          rig.run(true,65535,65535).detail.code == C::InvalidRequest &&
          !observations && rig.m.log.empty(),"silent refusals and wire counter bounds");
    for (Byte mode : {Byte(0),Byte(2),Byte(3)}) for (Word address : {0u,1u,2u,32u,256u}) {
        Rig bad(p,mode,address);
        if ((mode == 3 && !address) || (mode == 2 && address == 2)) {
            for (Word n : {13u,14u,18u,26u,29u,30u,31u})
                check(bad.work.startRead(P::External,n,deadline,2,1).detail.code == C::InvalidRequest &&
                      bad.work.startWrite(P::External,n,2,0,deadline,2,1).detail.code == C::InvalidRequest &&
                      bad.m.log.empty(),"external standard registers only");
        } else check(bad.work.startRead(P::External,2,deadline,2,1).detail.code == C::InvalidRequest &&
                   bad.m.log.empty(),"wrong or unavailable declared address");
    }
    for (Word status : {0u,3u,10u,0x102u,0x8002u,0x8102u,0x2002u,0x4002u,0xFFFFu}) {
        Rig bad(p);
        bad.m.core[0x510] = Byte(status);
        bad.m.core[0x511] = Byte(status >> 8);
        const auto r = bad.run();
        check(r.detail.code != C::Success && r.detail.attempts == 4 && r.initialStatus == status &&
              flags(r.detail.open) && r.claim == Effect::None,"no takeover on conflict, offset, busy or error");
    }
    for (unsigned i : {1u,256u,512u,1024u}) {
        Rig bad(p);
        bad.m.core[0x516] = Byte(i);
        bad.m.core[0x517] = Byte(i >> 8);
        const auto r = bad.run();
        check(r.detail.code == C::Busy && flags(r.detail.open) && r.claim == Effect::None &&
              r.release == Effect::None && bad.m.core[0x517] == Byte(i >> 8),"no release of a foreign claim");
    }
}

void completion(Part p) {
    for (bool write : {false,true}) for (unsigned k = 0; k < 5; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        (write ? m.ignoreMiWrite : m.ignoreMiRead) = k == 0;
        if (k == 1) (write ? m.miWriteDelay : m.miReadDelay) = 0;
        if (k == 2) (write ? m.miWriteDelay : m.miReadDelay) = 4;
        if (k >= 3) (write ? m.miWriteError : m.miReadError) = k == 3 ? 32 : 64;
        const auto r = rig.run(write);
        check(r.detail.code == C::NotReady && !r.data && r.initialStatus == 2 &&
              r.lastStatus == (3u | (Word{m.core[0x511]}<<8)) &&
              (write ? r.writePolls : r.readPolls) == (k < 2 ? 1 : 2) &&
              flags(r.detail.open,k == 2,k == 2,false,write) && m.miReads == unsigned(write || k != 0) &&
              m.miWrites == unsigned(write && k != 0) && r.restored == (k != 2) &&
              r.release == (k == 2 ? Effect::None : Effect::Completed),"idle errors, ignored or stuck command");
        m.finishMi();
        check(m.phys[1][30] == (write && (k == 1 || k == 2) ? 0x202 : 0x82),"late write possible");
    }
    Rig denied(p);
    denied.m.ignoreMiClaim = true;
    const auto no = denied.run();
    check(no.detail.code == C::Invalidated && no.release == Effect::None &&
          !denied.m.miReads && flags(no.detail.open,true),"verify claim");
    Rig cleanup(p);
    cleanup.m.ignoreMiRelease = true;
    const auto failed = cleanup.run(true);
    check(failed.detail.code == C::CleanupError && flags(failed.detail.open,true) &&
          failed.release == Effect::Completed && !failed.data && failed.pdiAccess == 1 &&
          failed.write == Effect::Completed && cleanup.m.miWrites == 1,"verify release after write");
    Rig delayed(p);
    delayed.m.miReadDelay = delayed.m.miWriteDelay = 4;
    const auto last = delayed.run(true,5);
    check(last.detail.code == C::Success && last.readPolls == 5 && last.writePolls == 5 &&
          last.data == 0x202 && last.detail.attempts == 240,"completion on final poll");
    Rig missing(p,3,0);
    const auto absent = missing.finish(missing.work.startRead(P::External,2,deadline,2,1));
    check(absent.detail.code == C::NotReady && absent.lastStatus == 0x2003 &&
          !absent.data && missing.m.miReads == 1 && absent.restored,"absent external, no scan");
    for (unsigned call : {64u,68u,128u,132u,136u,188u,192u,196u}) {
        Rig wrong(p);
        wrong.m.fault(call).corruptReply = 7;
        const auto r = wrong.run(true);
        check(r.detail.code == (call < 188 ? C::Invalidated : C::CleanupError) &&
              !r.data && r.release == Effect::None && flags(r.detail.open,true) &&
              wrong.m.miWrites == unsigned(call >= 188),"verify selectors, data and restoration");
    }
    for (unsigned after : {16u,40u,68u,92u,108u,136u,160u,196u}) {
        Rig lost(p);
        auto r = lost.work.startWrite(P::B,30,2,0,deadline,2,1);
        while (r.detail.code == C::Pending && r.detail.attempts < after) r = lost.work.check();
        lost.m.core[0x517] = 2;
        r = lost.finish(r);
        check(r.detail.code == C::Invalidated && !r.data && r.release == Effect::None &&
              flags(r.detail.open,true) && lost.m.core[0x517] == 2 &&
              lost.m.miWrites == unsigned(after >= 160),"forced claim loss stops before next group");
    }
}

void lifecycle(Part p) {
    Rig a(p), b(p);
    auto r = a.work.startRead(P::A,2,deadline,2,1);
    check(b.run().data == 0xB000 && a.m.log.size() == 2,"independent controller");
    check(b.run(true,65535,1).data == 0x202 && b.run(false,2,65535).data == 0xB000,"large independent limits");
    while (r.detail.code == C::Pending && !r.readPolls) r = a.work.check();
    a.m.reset();
    r = a.finish(r);
    check(r.detail.code == C::Invalidated && !r.data && flags(r.detail.open,true,true) &&
          r.release == Effect::None && a.owner.state() == AccessState::Closed,"reset between polls");
    Rig abandoned(p);
    {
        Work work(abandoned.owner);
        auto pending = work.startRead(P::A,2,deadline,2,1);
        while (pending.detail.code == C::Pending && pending.claim != Effect::Completed) pending = work.check();
    }
    check(abandoned.owner.state() == AccessState::Uncertain && abandoned.m.core[0x517] == 1 &&
          abandoned.m.log.size() == 16,"destructor cannot release");
    Rig late(p);
    const auto expired = late.work.startRead(P::A,2,late.m.bus.nowUs+20,2,1);
    check(expired.detail.code == C::Deadline && late.m.log.empty(),"reserve complete sequence");
    Rig consumed(p);
    consumed.m.phys[0][29] = 0x204;
    consumed.m.fault(92).loseAfter = 0;
    const auto lost = consumed.finish(consumed.work.startConsume(P::A,29,deadline,2,1));
    check(!lost.data && lost.detail.operation == Operation::MiiConsume && !consumed.m.phys[0][29] &&
          lost.read == Effect::Possible && flags(lost.detail.open,true,true) &&
          consumed.m.miReads == 1,"lost consuming read");
}

void sampledPhy(Part p, Byte mode) {
    const Byte a = mode == 3 ? 2 : 0;
    const Byte ext = mode == 3 ? 0 : 2;
    Rig rig(p,mode);
    auto& m = rig.m;
    m.phys[ext][18] = 0x55AA;
    auto verify = [&](P target, Word expected) {
        const auto r = rig.finish(rig.work.startRead(target,18,deadline,2,1));
        check(r.detail.code == C::Success && r.data == expected && r.phyAddress == (expected & 31) &&
              r.restored && flags(r.detail.open) && !m.miWrites,"sampled PHY mode and address");
    };
    verify(P::A,(mode == 1 ? 0x60u : 0x80u) | a);
    verify(P::B,0x81);
    if (!p.first()) {
        // The two-port 100FD_A pin is also CHIP_MODE0. In three-port
        // mode it moves to MII_TXD0. Set 100FD_B in both configurations.
        m.setStrapInputs(std::uint16_t(0x10C0 | mode | (mode >= 2 ? 0x100 : 0)));
        check(rig.owner.notify(OwnerEvent::ExternalReset),"reset before sampling fixed mode");
        m.reset();
        m.log.clear();
        const auto start = rig.owner.startup(deadline,{2,1,1});
        check(start.detail.code == C::Success && start.validation.straps &&
              (*start.validation.straps & 0x1100) == (mode == 0 ? 0x1000 : 0x1100),
              "fixed-mode Product ID");
        bool hw{};
        for (const auto& frame : m.log) {
            if (frame.requested == Bytes{11,0,0x74,4,0,0,0,0,0} && frame.miso.size() == 9)
                hw = frame.miso[7] == (mode == 0 ? 0 : 0x80) &&
                     frame.miso[8] == (mode == 0 ? 0x0D : 0x0F);
        }
        check(hw,"HW_CFG reports ANEG and AMDIX disables for the same PHYs");
        verify(P::A,(mode == 0 ? 0x80u : 0x60u) | a);
        verify(P::B,0x61);
    }
    check(m.phys[ext][18] == 0x55AA,"integrated straps leave external register 18 alone");
    auto status = [&] { return rig.finish(rig.work.startConsume(P::A,1,deadline,2,1)).data; };
    m.setPhyLink(a,true);
    check(status() == 0x7809 && status() == 0x780D,"initial link latch");
    m.setPhyLink(a,false);
    check(status() == 0x7809,"falling link visible immediately");
    m.setPhyLink(a,true);
    check(status() == 0x7809 && status() == 0x780D,"recover from persistent down");
    m.setPhyLink(a,false);
    m.setPhyLink(a,true);
    check(status() == 0x7809 && status() == 0x780D,"brief link drop survives until consumption");
}

void consumingReads(Part p) {
    for (bool up : {false,true}) {
        Rig link(p);
        link.m.phys[0][1] = 0x1B; // Remote fault, jabber, latched down.
        link.m.primaryInterrupts[0] = link.m.phys[0][29] = 0x236;
        link.m.setPhyLink(0,up);
        auto consume = [&](Word n) { return link.finish(link.work.startConsume(P::A,n,deadline,2,1)); };
        check(consume(1).data == 0x1B && link.m.primaryInterrupts[0] == 0x206 &&
              consume(1).data == (up ? 0xD : 9),"latches versus current link and interrupt signals");
        link.m.phys[0][6] = 0x73;
        check(consume(6).data == 0x73 && link.m.primaryInterrupts[0] == 0x200 &&
              consume(6).data == 0x61 && consume(29).data == 0x236 && !link.m.primaryInterrupts[0],
              "expansion interrupts deassert independently of source flags");
    }
    Rig alternate(p);
    alternate.m.phys[0][17] = 0x40;
    alternate.m.phys[0][29] = 0x20;
    check(alternate.finish(alternate.work.startConsume(P::A,29,deadline,2,1)).data == 0x20 &&
          alternate.m.phys[0][29] == 0x20,"no assumed primary interrupt clear under ALTINT");
    Rig irq(p);
    irq.m.phys[0][29] = 0x204;
    const auto r = irq.finish(irq.work.startConsume(P::A,29,deadline,2,1));
    const auto trace = wire(p,40000000,0,29,{},1);
    check(r.detail.code == C::Success && r.detail.operation == Operation::MiiConsume &&
          r.data == 0x204 && !irq.m.phys[0][29] && r.read == Effect::Completed &&
          flags(r.detail.open) && r.detail.attempts == trace.size() && irq.m.bus.sessions == trace.size() &&
          irq.m.log.size() == trace.size(),"consume exactly once");
    for (std::size_t i = 0; i < trace.size() && i < irq.m.log.size(); ++i)
        check(irq.m.log[i].requested == trace[i] && irq.m.log[i].reported.received == trace[i].size() &&
          irq.m.log[i].released,"consuming MOSI, CS, RX");
}

void externalFiber(Part p) {
    for (Byte mode : {Byte(2),Byte(3)}) {
        const Byte address = mode == 2 ? 2 : 0;
        Rig rig(p,mode,address,40000000,Medium::Fiber);
        auto& m = rig.m;
        m.externalPhy = address;
        Work mixed(rig.owner,ExternalPhy{address,true,Medium::Fiber});
        Work unknown(rig.owner,ExternalPhy{address,false,static_cast<Medium>(255)});
        check(mixed.startWrite(P::External,4,0x400,0,deadline,2,1).detail.code == C::InvalidRequest &&
              unknown.startRead(P::External,2,deadline,2,1).detail.code == C::InvalidRequest &&
              rig.work.startRead(P::External,4,deadline,2,1).detail.code == C::InvalidRequest &&
              rig.work.startConsume(P::External,6,deadline,2,1).detail.code == C::InvalidRequest &&
              m.log.empty(),"no unknown medium or fiber negotiation");
        if (!p.first()) {
            check(rig.work.startRead(P::External,2,deadline,2,1).detail.code == C::InvalidRequest &&
                  m.log.empty(),"unsupported fiber board");
            continue;
        }
        for (auto hz : {20000000u,40000000u,80000000u})
            transcript(p,mode,P::External,address,hz,false,Medium::Fiber);
        m.phys[address][1] = 0x10;
        auto r = rig.finish(rig.work.startConsume(P::External,1,deadline,2,1));
        check(r.data == 0x10 && !m.phys[address][1] && r.restored && flags(r.detail.open),
              "consume external fiber status");
        m.core[0x510] |= 4;
        r = rig.finish(rig.work.startRead(P::External,3,deadline,2,1));
        check(r.detail.code == C::ConfigurationMismatch && r.initialStatus == 6 &&
              r.detail.attempts == 4 && r.claim == Effect::None && !r.data &&
              m.miReads == 1 && !m.miWrites,"fiber requires MI detection disabled before claim");
    }
}

void resetPhyStatus(Part p) {
    using S = ResetScope;
    for (Byte mode : {Byte(2),Byte(3)}) for (auto scope : {S::Chip,S::PhyA,S::PhyB,S::Digital,S::EtherCatCore}) {
        const Byte ext = mode == 2 ? 2 : 0;
        const Byte a = mode == 2 ? 0 : 2;
        Rig rig(p,mode,ext);
        auto& m = rig.m;
        m.externalPhy = ext;
        m.phys[ext][30] = 0x55;
        for (auto& phy : m.phys) {
            phy[1] = 0x783F; // Completed negotiation, remote fault, link up and jabber.
            phy[5] = 0x4101;
            phy[6] = 0x7F; // Both latched events and partner abilities.
            phy[8] = 0x2345;
            phy[26] = 17;
            phy[31] = 0x1058;
        }
        for (unsigned address = 0; address < 3; ++address) m.setPhyLink(address,true);
        check(rig.finish(rig.work.startWrite(P::A,30,4,4,deadline,2,1)).data == 0x86 &&
              rig.run(true).data == 0x202,"both integrated masks programmed");
        Controller::Reset reset(rig.owner);
        auto result = reset.start(scope,deadline,2);
        for (unsigned i = 0; i < 24 && result.detail.code == C::Pending; ++i) {
            if (result.checkAfterUs) m.bus.nowUs = *result.checkAfterUs;
            if (scope == S::PhyA || scope == S::PhyB) m.bus.advance(102);
            result = reset.check();
        }
        check(result.detail.code == C::Success &&
              m.phys[a][30] == (scope == S::Chip || scope == S::PhyA ? 0 : 0x86) &&
              m.phys[1][30] == (scope == S::Chip || scope == S::PhyB ? 0 : 0x202) &&
              m.phys[ext][30] == 0x55,"mask reset follows integrated PHY, independent external part");
        if (scope != S::PhyA && scope != S::PhyB) {
            ++m.generation;
            check(rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success,"restart before MII");
        }
        for (auto target : {P::A,P::B,P::External}) {
            const bool cleared = target != P::External && (scope == S::Chip ||
                (target == P::A ? scope == S::PhyA : scope == S::PhyB));
            auto consume = [&](Word n) {
                return rig.finish(rig.work.startConsume(target,n,deadline,2,1)).data;
            };
            check(consume(1) == (cleared ? 0x7809 : 0x783F) &&
                  consume(1) == (cleared ? 0x780D : 0x782D),"reset link latch versus current link");
            check(consume(6) == (cleared ? 0x64 : 0x7F) &&
                  consume(6) == (cleared ? 0x64 : 0x6D),"reset expansion latches");
            const auto& phy = m.phys[target == P::External ? ext : target == P::A ? a : 1];
            check(phy[5] == (cleared ? 1 : 0x4101) && phy[8] == (cleared ? 0 : 0x2345) &&
                  phy[26] == (cleared ? 0 : 17) && (phy[31] & 0x1000) == (cleared ? 0 : 0x1000),
                  "reset partner pages, symbol count and negotiation completion");
        }
    }
}

void externalWrites(Part p) {
    Rig ext(p,2,2);
    Work undeclared(ext.owner,ExternalPhy{2});
    check(undeclared.startWrite(P::External,4,0x400,0,deadline,2,1).detail.code == C::InvalidRequest &&
          ext.m.log.empty(),"no inferred third-party write rights");
    for (unsigned setting : {0x100u,0x301u,0x1101u,0x4101u,0x101u}) {
        Rig bad(p,2,2);
        bad.m.externalPhy = 2;
        bad.m.phys[2][4] = std::uint16_t(setting);
        const bool detection = setting == 0x101;
        if (detection) bad.m.core[0x510] |= 4;
        const auto result = bad.finish(bad.work.startWrite(P::External,4,0x400,0x400,deadline,2,1));
        check(result.detail.code == C::ConfigurationMismatch && !result.data && flags(result.detail.open) &&
              bad.m.miReads == unsigned(!detection) && !bad.m.miWrites && result.restored == !detection &&
              bad.m.phys[2][4] == setting,"external selector, reserved bits and MI link detection");
    }
}

void writePolls(Part p) {
    // A foreign READ, inconsistent BUSY/command, lost write enable
    // or a changed link detection setting must not authorize cleanup.
    for (Word status : {0x8103u,0x8003u,0x203u,0x8202u,0x8207u}) {
        Rig conflict(p);
        conflict.m.fault(156).corruptReply = status;
        const auto r = conflict.run(true);
        check(r.detail.code == (status == 0x8207 ? C::ConfigurationMismatch : C::Invalidated) &&
              r.writeStatus == status && r.write == Effect::Possible &&
              r.detail.attempts == 156 && flags(r.detail.open,true,true,false,true) &&
              r.release == Effect::None && !r.restored && !r.data,"inconsistent WRITE poll");
    }
    // At 40 MHz, after exchange 152 we need two polls plus cleanup.
    // 12 CSR reads and 4 writes cost 492 or 536 bytes, rounded up once.
    for (int extra : {0,1}) {
        Rig rig(p);
        auto pending = rig.work.startWrite(P::B,30,2,0,deadline,2,1);
        while (pending.detail.code == C::Pending && pending.detail.attempts < 152) pending = rig.work.check();
        rig.m.bus.nowUs = deadline - (p.first() ? 99 : 108) - extra;
        const auto result = rig.finish(pending);
        if (!extra) check(result.detail.code == C::Deadline && result.detail.attempts == 152 &&
              result.write == Effect::Possible && flags(result.detail.open,true,true,false,true) &&
              !result.writePolls && !result.restored,"reserve busy, idle and cleanup after pause");
        else check(result.detail.code == C::Success && result.detail.attempts == 216 &&
              result.data == 0x80 && result.restored,"one tick beyond exclusive wire bound");
    }
}

void faults(Part p, bool update, bool consume = false) {
    const auto frames = wire(p,40000000,Byte(update),update ? 30 : consume ? 29 : 2,
                             update ? std::optional<Word>{0x202} : std::nullopt,1);
    for (std::size_t n = 1; n <= frames.size(); ++n) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = frames[n-1].size()-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        m.phys[0][29] = 0x204;
        const auto r = consume ? rig.finish(rig.work.startConsume(P::A,29,deadline,2,1)) : rig.run(update);
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const auto index = (n-1)/4, offset = (n-1)%4;
        const auto release = frames.size()/4-2;
        const bool write = frames[4*index+1][0] == 2 && frames[4*index+1][2] == 0;
        const bool launch = k && offset == (write ? 2u : 1u);
        const bool poll = offset == (write ? 3u : 2u);
        const bool stage = write && offset == 1 && k;
        auto effect = [&](std::size_t field, std::size_t completion) {
            if (index > completion) return Effect::Completed;
            return index > field || (index == field && (launch || poll)) ? Effect::Possible : Effect::None;
        };
        const auto readMi = effect(20,22);
        const auto writeMi = update ? effect(37,39) : Effect::None;
        const bool claim = effect(3,3) != Effect::None;
        const bool command = readMi == Effect::Possible || writeMi == Effect::Possible;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.data &&
              r.claim == effect(3,3) && r.read == readMi && r.write == writeMi &&
              r.release == effect(release,release) && m.bus.sessions == n - (k ? 0u : 1u) &&
              flags(d.open,claim,command,launch || poll,
                    launch || stage || (write && poll) || writeMi == Effect::Possible,k >= 5) &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3) && rig.work.check().detail.code == C::InvalidRequest,
              "failure and obligations");
        if (n == 1 && !k) {
            check(rig.owner.state() == AccessState::Ready,"first CS refused");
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
        if (k == 4) {
            check(!m.core[0x517] && !m.phys[1][30] && !m.phys[0][29],
                  "external reset clears claim and integrated masks and flags");
        } else {
            const auto accepted = [&](std::size_t launchFrame) {
                return n > launchFrame || (n == launchFrame && k >= 2);
            };
            check(m.core[0x517] == unsigned(accepted(15) && !accepted(frames.size()-5)) &&
                  m.miReads == unsigned(accepted(83)) && m.miWrites == unsigned(update && accepted(151)) &&
                  m.phys[1][30] == (update && accepted(151) ? 0x202 : 0x82) &&
                  m.phys[0][29] == (consume && accepted(83) ? 0 : 0x204),"actual delayed effects");
        }
        m.reset();
        check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success &&
              !m.core[0x517],"revalidate after isolation and external reset");
    }
}
} // namespace

int main() {
    for (auto p : parts) {
        for (Byte mode : {Byte(0),Byte(1),Byte(2),Byte(3)}) {
            if (mode == 1 && p.first()) continue;
            sampledPhy(p,mode);
            for (auto hz : {20000000u,40000000u,80000000u}) for (bool write : {false,true}) {
                transcript(p,mode,P::A,mode == 3 ? 2 : 0,hz,write);
                transcript(p,mode,P::B,1,hz,write);
                if (mode >= 2) transcript(p,mode,P::External,mode == 3 ? 0 : 2,hz,write);
            }
        }
        refusals(p);
        completion(p);
        lifecycle(p);
        consumingReads(p);
        externalFiber(p);
        resetPhyStatus(p);
        externalWrites(p);
        writePolls(p);
        faults(p,false);
        faults(p,false,true);
        faults(p,true);
    }
    return failures ? 1 : 0;
}
