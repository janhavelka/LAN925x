#include "support/MiiRig.h"
#include "support/IrqModel.h"

namespace {
using namespace mii_test;
template<class T, class = void> constexpr bool enabled = false;
template<class T> constexpr bool enabled<T,std::void_t<typename T::Wake>> = true;

void ordinary(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    auto& e = m.extended[0];
    e.wol = 0x111;
    e.filter = 0xC0FF;
    e.masks[7] = 123;
    m.power = 0x14000;
    check(rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success &&
          e.wol == 0x111 && e.filter == 0xC0FF && e.masks[7] == 123 &&
          !m.miReads && !m.miWrites && m.power == 0x14000,"startup preserves armed and pending sources");
}

#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
static_assert(enabled<Controller>);
using Wake = Controller::Wake;
static_assert(!std::is_copy_constructible_v<Wake> && !std::is_move_constructible_v<Wake>);

WakeRequest request(Part p, Word sources, P target = P::A) {
    WakeRequest r{};
    r.phy = target;
    r.sources = sources;
    r.route = {WakePin::Irq,p.device == Device::Lan9254 ? PinPackage::Tqfp80 : PinPackage::Qfn64};
    r.mac = {0,17,34,51,68,85};
    if (sources & wake::filter) {
        auto& f = r.filter;
        f.offset = 14;
        f.length = 128;
        f.matchAddress = true;
        f.anyMulticast = true;
        f.broadcast = true;
        // Outside check input "123456789" scattered across all eight words.
        unsigned i = 0;
        for (auto j : {0u,10u,17u,34u,51u,68u,85u,102u,127u}) {
            f.sample[j] = Byte(49+i++);
            f.mask[j/8] |= Byte(1u << (j%8));
        }
    }
    return r;
}

WakeResult finish(Rig& rig, Wake& w, WakeResult r) {
    for (unsigned i = 0; i < 10000 && r.detail.code == C::Pending; ++i) {
        check(rig.owner.state() == AccessState::Validating &&
              rig.work.startRead(P::A,2,deadline,2,1).detail.code == C::Busy &&
              w.startObserve(P::A,deadline,2,1).detail.code == C::Busy,"exclusive during and between claims");
        const auto n = r.detail.attempts;
        r = w.check();
        check(r.detail.attempts >= n && r.detail.attempts-n <= 3,"bounded next call");
    }
    check(r.detail.code != C::Pending,"finite sequence");
    return r;
}

struct Expected {
    Part p;
    Byte phy;
    std::vector<Bytes> frames{};
    void append(const std::vector<Bytes>& v) { frames.insert(frames.end(),v.begin(),v.end()); }
    void direct(Byte reg, std::optional<Word> v = {}) { append(wire(p,40000000,phy,reg,v,1)); }
    void pcs(Word index, std::optional<Word> v = {}) {
        append(MmdTrace(p,40000000,phy,{MmdDevice::Pcs,index},v).frames);
    }
    void power() {
        if (p.rate.configure) frames.push_back(configuredRead(0x30,132));
        else if (p.direct()) frames.push_back({3,0x30,132,0,0,0,255});
        else frames.push_back(p.first() ? Bytes{11,0,132,0,0,0,0,0} : Bytes{11,0,132,4,0,0,0,0,0});
    }
    void write(Byte enables, Byte clear) { frames.push_back({2,Byte(p.direct() ? 0x30 : 0),132,0,enables,clear,44}); }
    void compare(ChipModel& m, const WakeResult& r) {
        const auto& d = r.detail;
        check(d.code == C::Success && d.attempts == frames.size() && flags(d.open) &&
              m.bus.sessions == frames.size() && m.log.size() == frames.size(),"exact frame count");
        std::size_t n{};
        for (std::size_t i = 0; i < frames.size() && i < m.log.size(); ++i) {
            const auto& s = m.log[i];
            n += frames[i].size();
            check(s.requested == frames[i] && s.clocked == frames[i].size() && s.miso.size() == s.clocked &&
                  s.reported.received == s.clocked && s.released && s.deadline == deadline &&
                  s.error == Error::None,"exact MOSI RX CS deadline");
        }
        check(d.sent == n && d.received == n,"aggregate progress");
        m.log.clear();
        m.bus.sessions = 0;
        frames.clear();
    }
};

Bytes packet() {
    Bytes b(150);
    const Bytes mac{0,17,34,51,68,85};
    std::copy(mac.begin(),mac.end(),b.begin());
    Byte digit = 49;
    for (auto i : {14u,24u,31u,48u,65u,82u,99u,116u,141u}) b[i] = digit++;
    return b;
}

void transcript(Part p, P target) {
    Rig rig(p,3);
    auto& m = rig.m;
    const Byte a = target == P::A ? 2 : 1;
    const Byte peer = a == 1 ? 2 : 1;
    const Byte other = a == 1 ? 64 : 128;
    const Byte status = a == 1 ? 2 : 1;
    auto& e = m.extended[a];
    m.power = 0x2C00C000u | (a == 1 ? 0x10000u : 0x20000u);
    m.energy(a,false);
    Wake w(rig.owner);
    auto r = finish(rig,w,w.startArm(request(p,127,target),deadline,2,1));
    Expected x{p,a};
    x.power(); x.direct(17); x.write(other,0); x.direct(30,0);
    x.pcs(32784,0); x.pcs(32785,0);
    x.pcs(32865,17); x.pcs(32866,0x2233); x.pcs(32867,0x4455);
    // RevEng CRC-16/MODBUS check 0x4B37, reverse the final register bits.
    x.pcs(32808,1025); x.pcs(32807,2); x.pcs(32806,4); x.pcs(32805,8);
    x.pcs(32804,16); x.pcs(32803,32); x.pcs(32802,64); x.pcs(32801,32768);
    x.pcs(32786,0xECD2); x.pcs(32785,0x870E);
    x.direct(30,0x390); x.pcs(32784,0x10F); x.direct(17,8192);
    x.power(); x.write(192,0); x.power();
    check(e.crc == 0xECD2 && e.filter == 0x870E && e.wol == 0x10F &&
          !m.extended[peer].wol && m.phys[peer][30] == 0x82 && r.completed == 25 &&
          r.powerWrite == Effect::Completed,"one bank and one target only");
    x.compare(m,r);

    m.packet(a,packet());
    m.energy(a,true);
    m.setPhyLink(a,true);
    check(e.wol == 0x1CF && e.filter == 0xC70E && m.power == 0x2C03C000u,"simultaneous causes");
    // A deliberately wrong-order raw model write cannot dismiss a live interrupt.
    auto port = m.port();
    Byte tx[]{2,Byte(p.direct() ? 0x30 : 0),132,0,192,status,44}, rx[7]{};
    (void)port.exchange(port.context,tx,rx,7,deadline);
    check(m.log.back().error == Error::None && m.power == 0x2C03C000u,"PHY first");
    m.log.clear();
    m.bus.sessions = 0;
    r = finish(rig,w,w.startObserve(target,deadline,2,1));
    x.power(); x.direct(17); x.direct(30); x.pcs(32784); x.pcs(32785); x.direct(29);
    x.compare(m,r);
    check(r.control == 0x1CF && r.filter == 0xC70E && r.consumed == Effect::Completed &&
          r.interrupts == 0x380 && r.mask == 0x390 && r.mode == 8194 && !m.phys[a][29] &&
          e.wol == 0x1CF && m.power == 0x2C03C000u,"save consuming flags before acknowledging");
    r = finish(rig,w,w.startAcknowledge(deadline,2,1));
    x.power(); x.direct(17); x.direct(30,0x310); x.pcs(32785,0xC70E); x.pcs(32784,0x1CF);
    x.pcs(32785); x.pcs(32784); x.power(); x.write(192,status); x.power();
    x.compare(m,r);
    check(e.wol == 0x10F && e.filter == 0x870E && m.phys[a][30] == 0x310 &&
          m.power == (a == 1 ? 0x2C01C000u : 0x2C02C000u) &&
          w.startAcknowledge(deadline,2,1).detail.code == C::InvalidRequest && m.log.empty(),
          "one acknowledgement, retain rearm fields, peer status and clock selections");
}

void matches(Part p) {
    for (Word source : {wake::magic,wake::address,wake::broadcast,wake::filter,
                        wake::energy,wake::linkUp,wake::linkDown}) {
        Rig rig(p);
        auto& m = rig.m;
        auto& e = m.extended[0];
        m.energy(0,false);
        if (source == wake::linkUp) {
            m.setPhyLink(0,true);
            m.phys[0][1] |= 4;
        }
        Wake w(rig.owner);
        auto r = finish(rig,w,w.startArm(request(p,source),deadline,2,1));
        check(r.detail.code == C::Success && !(m.power & 0x10000),"one source");
        if (source == wake::energy) {
            m.setPhyLink(0,true);
            check(!m.primaryInterrupts[0] && (m.phys[0][17] & 8192),"link is not energy");
            m.energy(0,true);
        } else if (source & (wake::linkUp | wake::linkDown)) {
            const bool rising = source == wake::linkUp;
            m.setPhyLink(0,!rising);
            m.phys[0][1] |= 4;
            check(!m.primaryInterrupts[0] && !(m.phys[0][17] & 8192),"opposite link edge masked");
            m.setPhyLink(0,rising);
        } else {
            auto b = packet();
            unsigned changed = 5;
            if (source == wake::magic) {
                std::fill_n(b.begin()+20,6,Byte{255});
                for (int i = 0; i < 16; ++i) std::copy_n(b.begin(),6,b.begin()+26+6*i);
                changed = 121;
            } else if (source == wake::broadcast) std::fill_n(b.begin(),6,Byte{255});
            else if (source == wake::filter) {
                changed = 141;
                b[140] ^= 32; // Ignored hole.
                b[1] ^= 1;
                m.packet(0,b);
                check(!(e.wol & 240),"incorrect unicast but correct CRC");
                b[1] ^= 1;
                m.packet(0,Bytes(b.begin(),b.begin()+141));
                check(!(e.wol & 240),"short filter window");
            }
            m.packet(0,b,false);
            b[changed] ^= 1;
            m.packet(0,b);
            check(!(e.wol & 240) && !(m.power & 0x10000),"bad FCS or one-bit near miss");
            b[changed] ^= 1;
            m.packet(0,b);
            check((e.wol & 240u) == source*16,"exact packet source");
        }
        check((m.power & 0x14000) == 0x14000 && m.primaryInterrupts[0] == m.phys[0][30],
              "event follows selected mask");
    }
    Rig rig(p);
    auto& m = rig.m;
    Wake w(rig.owner);
    auto r = finish(rig,w,w.startArm(request(p,wake::energy),deadline,2,1));
    check(r.detail.code == C::Success && m.power == 0x14000,"energy already present");
    r = finish(rig,w,w.startArm(request(p,0),deadline,2,1));
    check(r.detail.code == C::Success && m.power == 0x10000 && !m.phys[0][30] &&
          !(m.phys[0][17] & 8192),"disarm without clearing");
}

void wireLimits(Part p) {
    if (p.direct()) {
        for (Word hz : {10000000u,12000000u}) {
            Rig rig(p,0,{},hz);
            auto& m = rig.m;
            Wake w(rig.owner);
            // Advance only during posted write waits. The accumulated wire
            // budget has to survive the transition between every MI claim.
            unsigned samples{};
            m.hooks.selected = [&] { samples = 0; };
            m.hooks.observing = [&] {
                if (!m.log.empty() && ++samples == 2 && m.log.back().requested[0] == 2 &&
                    m.log.back().requested[1] >= 0x40) m.bus.advance(2);
            };
            // With two MI polls, arm needs 16 PCS writes, three masked
            // updates, one PHY read and five PMT accesses. Observation
            // takes two PCS reads, three PHY reads and one PMT access.
            const auto boundary = [&](unsigned reads, unsigned writes, unsigned host, auto start) {
                const auto bytes = 9*reads + 7*(writes+host);
                const auto until = m.bus.nowUs + (bytes*8000000LL + hz-1)/hz + 2*writes;
                const auto n = m.log.size();
                const auto refused = start(until);
                check(refused.detail.code == C::Deadline && !refused.detail.attempts && m.log.size() == n,
                      "direct wire and posted waits reserved before CS");
                const auto done = finish(rig,w,start(until+1));
                check(done.detail.code == C::Success && done.detail.attempts == reads+writes+host &&
                      m.log.size() == n+reads+writes+host && flags(done.detail.open),
                      "one more microsecond admits all direct claims");
            };
            boundary(1893,422,5,[&](auto end) { return w.startArm(request(p,127),end,2,1); });
            m.packet(0,packet());
            boundary(321,70,1,[&](auto end) { return w.startObserve(P::A,end,2,1); });
        }
        return;
    }
    for (Word hz : {20000000u,40000000u,80000000u}) {
        Rig rig(p,0,{},hz);
        auto& m = rig.m;
        Wake w(rig.owner);
        // Count host reads and writes independently, including PMT. Every
        // guarded CSR read costs three reads and a write, each write two of each.
        const auto boundary = [&](unsigned reads, unsigned writes, auto start) {
            const Word bytes = reads * (hz == 20000000 ? 7u : p.first() ? 8u : 9u) + writes * 7u;
            const auto until = m.bus.nowUs + (bytes * 8000000LL + hz - 1) / hz;
            const auto n = m.log.size();
            const auto refused = start(until);
            check(refused.detail.code == C::Deadline && !refused.detail.attempts && m.log.size() == n,
                  "exclusive wire limit refuses before CS");
            const auto done = finish(rig,w,start(until+1));
            check(done.detail.code == C::Success && done.detail.attempts == reads+writes &&
                  done.detail.sent == bytes && done.detail.received == bytes && flags(done.detail.open),
                  "one more microsecond admits the complete sequence");
        };
        boundary(6526,2739,[&](auto end) { return w.startArm(request(p,127),end,2,1); });
        m.packet(0,packet());
        boundary(1104,461,[&](auto end) { return w.startObserve(P::A,end,2,1); });
        // A started acknowledgement consumes the saved sample even on a
        // deadline refusal. Observe afresh before testing the passing side.
        const Word bytes = 1772u * (hz == 20000000 ? 7u : p.first() ? 8u : 9u) + 740u * 7u;
        const auto until = m.bus.nowUs + (bytes * 8000000LL + hz - 1) / hz;
        const auto n = m.log.size();
        check(w.startAcknowledge(until,2,1).detail.code == C::Deadline && m.log.size() == n &&
              w.startAcknowledge(deadline,2,1).detail.code == C::InvalidRequest,"single-use acknowledgement");
        m.energy(0,false);
        m.energy(0,true);
        check(finish(rig,w,w.startObserve(P::A,deadline,2,1)).interrupts == 128,"fresh energy sample");
        const auto r = finish(rig,w,w.startAcknowledge(until+1,2,1));
        check(r.detail.code == C::Success && r.detail.sent == bytes && r.detail.attempts == 2512,
              "complete acknowledgement at minimum wire time");
    }
}

void guards(Part p) {
    Rig rig(p);
    Wake w(rig.owner);
    auto& m = rig.m;
    unsigned samples{};
    m.hooks.observing = [&] { ++samples; if (p.direct()) m.bus.advance(1); };
    for (unsigned i = 0; i < 12; ++i) {
        auto q = request(p,wake::filter);
        if (!i) q.filter.length = 129;
        if (i == 1) q.filter.length = 0;
        if (i == 2) q.filter.length = 127;
        if (i == 3) q.filter.bank = 1;
        if (i == 4) q.filter.mask = {};
        if (i == 5) q.filter.offset = 256;
        if (i == 6) q.phy = P::External;
        if (i == 7) q.sources = 128;
        if (i == 8) q.route.pin = WakePin::Undeclared;
        if (i == 9) q.route.package = PinPackage::Unknown;
        if (i == 10) q.route.pin = static_cast<WakePin>(255);
        if (i == 11) q.route.activeHigh = true;
        check(w.startArm(q,deadline,2,1).detail.code == C::InvalidRequest,"invalid request");
    }
    check(w.startObserve(P::External,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startObserve(P::A,deadline,1,1).detail.code == C::InvalidRequest &&
          w.startObserve(P::A,deadline,2,0).detail.code == C::InvalidRequest &&
          w.startObserve(P::A,deadline,65535,65535).detail.code == C::InvalidRequest &&
          !samples && m.log.empty(),"silent limits");
    check(w.startArm(request(p,127),m.bus.nowUs+5000,2,1).detail.code == C::Deadline &&
          m.log.empty(),"full minimum reserved before CS");
    if (p.device == Device::Lan9253) {
        auto q = request(p,wake::broadcast);
        q.route.occupied = 3; // Both pads 9 and 10 declared grounded.
        for (auto pin : {WakePin::ErrLed,WakePin::WaitAck}) {
            q.route.pin = pin;
            check(w.startArm(q,deadline,2,1).detail.code == C::InvalidRequest && m.log.empty(),
                  "no PME routing to a grounded pad");
        }
    }
    for (unsigned n = 1; n <= 4; ++n) {
        auto q = request(p,wake::broadcast);
        q.route.pin = static_cast<WakePin>(n+1);
        check(w.startArm(q,deadline,2,1).detail.code == C::InvalidRequest,"missing board roles");
        q.route.occupied = Byte(1u << (n-1));
        check(w.startArm(q,deadline,2,1).detail.code == C::InvalidRequest,"pad busy");
        q.route.activeHigh = true;
        q.route.occupied = 0;
        check(w.startArm(q,deadline,2,1).detail.code == C::InvalidRequest && m.log.empty(),
              "open drain always low");
        q.route.pushPull = q.route.pulse50ms = true;
        if (p.first()) {
            check(w.startArm(q,deadline,2,1).detail.code == C::InvalidRequest && m.log.empty(),"IRQ only");
        } else {
            Rig good(p);
            Wake out(good.owner);
            const auto r = finish(good,out,out.startArm(q,deadline,2,1));
            check(r.detail.code == C::Success && good.m.power == (0x404Eu | (n << 7)),"PME pin fields");
        }
    }
    m.phys[0][17] |= 64;
    const auto r = finish(rig,w,w.startArm(request(p,1),deadline,2,1));
    check(r.detail.code == C::ConfigurationMismatch && !m.miWrites && !m.power,"primary interrupts only");
}

void saved(Part p) {
    Rig rig(p), other(p);
    Wake a(rig.owner), b(rig.owner), independent(other.owner);
    auto& m = rig.m;
    m.power = 0x3C000;
    m.extended[0].wol = 0x111;
    m.extended[1].wol = 0x122;
    auto r = a.startObserve(P::A,deadline,2,1);
    check(finish(other,independent,independent.startArm(request(p,1),deadline,2,1)).detail.code == C::Success &&
          other.m.power == 0x4000 && m.power == 0x3C000,"independent bindings");
    check(finish(rig,a,r).control == 0x111 &&
          finish(rig,b,b.startObserve(P::B,deadline,2,1)).control == 0x122 &&
          finish(rig,a,a.startAcknowledge(deadline,2,1)).detail.code == C::Success &&
          m.power == 0x2C000 && m.extended[1].wol == 0x122,"two saved causes");
    const auto n = m.log.size();
    m.reset();
    r = b.startAcknowledge(deadline,2,1);
    check(r.detail.code == C::Invalidated && r.detail.attempt.generationChanged && m.log.size() == n &&
          rig.owner.state() == AccessState::Closed,"reset before acknowledgement");

    Rig race(p);
    Wake c(race.owner);
    auto& chip = race.m;
    chip.power = 0x14000;
    chip.extended[0].wol = 0x113;
    r = finish(race,c,c.startObserve(P::A,deadline,2,1));
    chip.extended[0].wol |= 32;
    r = finish(race,c,c.startAcknowledge(deadline,2,1));
    check(r.detail.code == C::NotReady && r.control == 0x123 && chip.power == 0x14000 &&
          r.powerWrite == Effect::None && r.detail.open.writePossiblyCommitted,"new cause keeps PMT latched");
}

void waitAckRouting(Part p) {
    for (Byte config = 0; config < 8; ++config) {
        ChipModel m(p.map);
        m.elapsed = 0;
        m.core[0x150] = config;
        m.interruptOutput = (config & 4) != 0;
        Controller owner(m.port(),testSpi(p.device,p.map,0),{0x5678,0,1,config});
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success,"declared SPI configuration");
        m.log.clear();
        unsigned samples{};
        m.hooks.observing = [&] { ++samples; m.bus.advance(1); };
        Wake w(owner);
        auto q = request(p,wake::broadcast);
        q.route.pin = WakePin::WaitAck;
        q.route.occupied = 0;
        auto r = w.startArm(q,deadline,2,1);
        if (config & 3) {
            check(r.detail.code == C::InvalidRequest && !r.detail.attempts && !samples && m.log.empty() &&
                  flags(r.detail.open),"EEPROM enables WAIT_ACK despite a free pad declaration");
            q.sources = 0;
            r = w.startArm(q,deadline,2,1);
            while (r.detail.code == C::Pending) r = w.check();
            check(r.detail.code == C::Success && !(m.power & 0x382) && flags(r.detail.open),
                  "disarming does not select the pad");
        } else {
            while (r.detail.code == C::Pending) r = w.check();
            check(r.detail.code == C::Success && m.power == 0x4102 && flags(r.detail.open),
                  "event output alone leaves the WAIT_ACK pad free for PME");
        }
    }
}

void notification(Part p) {
    IrqModel chip(p.map);
    Controller owner(chip.port(),testSpi(p.device,p.map,0),
                     {0x5678,0,1,p.first() ? std::nullopt : std::optional<Byte>(0)});
    chip.elapsed = 0;
    if (p.direct()) chip.hooks.observing = [&] { chip.bus.advance(1); };
    chip.reset();
    check(owner.startup(deadline,{2,1,1}).detail.code == C::Success &&
          owner.configureIrq(IrqPin::OpenDrainLow,true,0,false,deadline).code == C::Success &&
          owner.setIrqSources(irq::power,deadline).code == C::Success,"explicit IRQ path");
    Wake w(owner);
    auto run = [&](WakeResult r) {
        while (r.detail.code == C::Pending) r = w.check();
        return r;
    };
    auto q = request(p,wake::filter);
    q.filter.matchAddress = false;
    check(run(w.startArm(q,deadline,2,1)).detail.code == C::Success,"notification configured");
    for (auto dest : {0u,1u,255u}) {
        auto frame = packet();
        if (dest == 255) std::fill_n(frame.begin(),6,Byte{255});
        else frame[0] = Byte(dest);
        frame[1] = Byte(dest);
        chip.packet(0,frame);
        check(chip.asserted() && owner.clearIrq(irq::power,deadline).code == C::Busy &&
              run(w.startObserve(P::A,deadline,2,1)).control == 0x144 &&
              run(w.startAcknowledge(deadline,2,1)).detail.code == C::Success &&
              chip.asserted() && owner.clearIrq(irq::power,deadline).code == C::Success &&
              !chip.asserted(),"unicast multicast broadcast and IRQ last");
    }
    if (!p.first()) {
        q.phy = P::B;
        q.route.pin = WakePin::WaitAck;
        q.route.occupied = 0;
        const auto writes = chip.miWrites;
        check(run(w.startArm(q,deadline,2,1)).detail.code == C::ConfigurationMismatch &&
              chip.miWrites == writes && chip.power == 0x4000,"no peer rerouting");
    }
}

void duringArm(Part p) {
    Rig sticky(p);
    Wake rearm(sticky.owner);
    sticky.m.extended[0].wol = 0x10;
    check(finish(sticky,rearm,rearm.startArm(request(p,wake::broadcast),deadline,2,1)).detail.code ==
          C::Success && sticky.m.extended[0].wol == 0x111 && sticky.m.phys[0][29] == 256 &&
          sticky.m.power == 0x14000,"enabling a retained cause raises WOL_INT");

    Rig rig(p);
    auto& m = rig.m;
    auto& e = m.extended[0];
    Wake w(rig.owner);
    auto r = w.startArm(request(p,wake::address),deadline,2,1);
    while (r.detail.code == C::Pending && !(e.wol & 8)) r = w.check();
    m.packet(0,packet());
    r = finish(rig,w,r);
    check(r.detail.code == C::Success && (m.power & 0x14000) == 0x14000,
          "first packet after enabling detection reaches PMT");

    Rig retained(p);
    auto& chip = retained.m;
    auto& phy = chip.phys[0];
    Wake work(retained.owner);
    chip.extended[0].mac = {17,0x2233,0x4455};
    chip.extended[0].wol = 0x108;
    phy[30] = 0;
    chip.packet(0,packet());
    phy[30] = 256;
    r = finish(retained,work,work.startObserve(P::A,deadline,2,1));
    check(r.control == 0x188 && !chip.power,"masked flag retained without host interrupt");
    r = finish(retained,work,work.startAcknowledge(deadline,2,1));
    check(r.detail.code == C::Success && r.powerWrite == Effect::None &&
          chip.extended[0].wol == 0x108,"clear only saved PHY flags");
    chip.packet(0,packet());
    check(chip.power == 0x10000,"next packet can raise WOL_INT");

    Rig late(p);
    auto& l = late.m;
    Wake service(late.owner);
    l.power = 0x14000;
    l.phys[0][17] = 8192;
    l.phys[0][30] = 384;
    check(finish(late,service,service.startObserve(P::A,deadline,2,1)).interrupts == 0,"quiet at sample");
    l.energy(0,true);
    r = finish(late,service,service.startAcknowledge(deadline,2,1));
    check(r.detail.code == C::NotReady && l.power == 0x14000 && l.phys[0][29] == 128 &&
          r.consumed == Effect::None,"late energy remains available for dedicated service");
    check(late.owner.startup(deadline,{2,1,1}).detail.code == C::Success &&
          finish(late,service,service.startObserve(P::A,deadline,2,1)).interrupts == 128 &&
          finish(late,service,service.startAcknowledge(deadline,2,1)).detail.code == C::Success &&
          l.phys[0][30] == 256 && l.power == 0x4000,"service and mask retained energy");
}

#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
void sleepAndDetect(Part p) {
    for (auto mode : {PowerMode::D1,PowerMode::D2}) for (unsigned scenario = 0; scenario < 3; ++scenario) {
        Rig rig(p,3);
        auto& m = rig.m;
        const bool energy = mode == PowerMode::D2;
        const auto phy = energy ? P::B : P::A;
        const unsigned address = energy ? 1 : 2;
        const Word status = energy ? 0x20000u : 0x10000u;
        m.energy(address,false);
        Wake w(rig.owner);
        const auto q = request(p,energy ? wake::energy : wake::address,phy);
        check(finish(rig,w,w.startArm(q,deadline,2,1)).detail.code == C::Success,"arm before sleep");
        // Model a port with its interrupt enabled but only the peer's PMT gate open.
        if (scenario == 2) m.power = energy ? 0x4000 : 0x8000;
        Controller::Power power(rig.owner);
        const auto run = [&](PowerResult r) {
            while (r.detail.code == C::Pending) r = power.check();
            return r.detail.code == C::Success;
        };
        const SleepRequest sleep{mode,scenario != 1};
        check(run(power.startSelect(sleep,deadline)) && run(power.startSleep(sleep,deadline)) &&
              m.asleep && !(m.power & status),"enter sleep without a pending cause");
        if (energy) m.energy(address,true);
        else m.packet(address,packet());
        check(m.asleep == (scenario != 0) && (m.power & status) && rig.owner.state() == AccessState::Closed,
              "only PM_WAKE with the matching gate returns to D0");
        check(run(power.startWake(deadline,2)) && rig.owner.startup(deadline,{2,1,1}).detail.code == C::Success,
              "resume and revalidate after automatic or manual wake");
        const auto r = finish(rig,w,w.startObserve(phy,deadline,2,1));
        check(r.detail.code == C::Success && r.interrupts == (energy ? 128 : 256) &&
              r.control == (energy ? 0 : 0x188) && (m.power & status),"cause survives wake and startup");
    }
}
#endif

void delayedAndReset(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    Wake w(rig.owner);
    m.busyReads = 1;
    m.miReadDelay = m.miWriteDelay = 2;
    auto r = finish(rig,w,w.startArm(request(p,127),deadline,3,2));
    check(r.detail.code == C::Success && r.detail.attempts == (p.direct() ? 2439u : 12175u) &&
          m.bus.sessions == r.detail.attempts && flags(r.detail.open),"three MI polls, two CSR polls where applicable");
    m.packet(0,packet());
    r = finish(rig,w,w.startObserve(P::A,deadline,3,2));
    check(r.detail.code == C::Success && r.control == 0x1CF && r.detail.attempts == (p.direct() ? 409u : 2041u),
          "delayed observation");
    r = finish(rig,w,w.startAcknowledge(deadline,3,2));
    check(r.detail.code == C::Success && r.detail.attempts == (p.direct() ? 662u : 3294u) && flags(r.detail.open),
          "delayed acknowledgement with INT7 mask, both W1C words and PMT clear");
    m.packet(0,packet());
    check(finish(rig,w,w.startObserve(P::A,deadline,3,2)).control == 0x1CF,"saved before PHY reset");
    m.busyReads = 0;
    Controller::Reset reset(rig.owner);
    auto result = reset.start(ResetScope::PhyA,deadline,2);
    while (result.detail.code == C::Pending) {
        m.bus.advance(102);
        result = reset.check();
    }
    const auto n = m.log.size();
    check(result.detail.code == C::Success && rig.owner.state() == AccessState::Ready &&
          w.startAcknowledge(deadline,2,1).detail.code == C::Invalidated && m.log.size() == n,
          "selected PHY reset invalidates saved reason even with unchanged generation");
    const auto& e = m.extended[0];
    check(!e.wol && !e.filter && !e.crc && !e.masks[0] && e.mac[0] == 65535,
          "RESET_CTL clears wake registers under the NASR notes");

#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
    Rig soft(p);
    Wake keep(soft.owner);
    check(finish(soft,keep,keep.startArm(request(p,wake::filter),deadline,2,1)).detail.code == C::Success,
          "program before Basic Control reset");
    soft.m.packet(0,packet());
    const auto& retained = soft.m.extended[0];
    const auto resetPhy = soft.work.startMaintenance({P::A,Medium::Copper,PhyLink::Down,PhyAction::SoftReset},
                                                      deadline,2,2,1);
    check(soft.finish(resetPhy,700).detail.code == C::Success && retained.wol == 0x144 &&
          retained.filter == 0xC70E && retained.crc == 0xECD2 && retained.masks[0] == 0x8000 &&
          retained.mac[0] == 17,"Basic Control reset retains wake registers under the NASR notes");
#endif

    Rig abandoned(p);
    {
        Wake operation(abandoned.owner);
        auto pending = operation.startArm(request(p,1),deadline,2,1);
        while (pending.detail.code == C::Pending && pending.disable == Effect::None) pending = operation.check();
        check(pending.detail.code == C::Pending && pending.detail.open.writePossiblyCommitted &&
              pending.completed == 3,"incomplete programming visible between claims");
    }
    check(abandoned.owner.state() == AccessState::Uncertain,"abandonment closes access");
}

void faults(Part p) {
    constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                        C::Invalidated,C::CleanupError};
    // Broadcast arm. Three direct updates, one direct read, three PCS writes,
    // five host frames. Observe consumes PHY 29 after two direct and two PCS reads.
    const unsigned arm = p.direct() ? 3*54+41+3*132+5 : 3*216+164+3*528+5;
    const unsigned consume = p.direct() ? 1+2*41+2*134+21 : 1+2*164+2*536+83;
    const unsigned ack = p.direct() ? 1+41+132+2*134+2 : 1+164+528+2*536+2;
    for (unsigned path = 0; path < 4; ++path) for (unsigned k = 0; k < 6; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        Wake w(rig.owner);
        if (path == 2 || path == 3) {
            m.extended[0].wol = 0x111;
            m.power = 0x14000;
            m.phys[0][29] = 256;
        }
        if (path == 3) {
            check(finish(rig,w,w.startObserve(P::A,deadline,2,1)).control == 0x111,"saved before fault");
            m.log.clear();
            m.bus.sessions = 0;
        }
        const bool mi = path == 1 || path == 2;
        const unsigned launch = p.direct() ? 1+41+1+54+115+1 : 1+164+1+216+4*115+3;
        const unsigned n = !path ? arm-1 : path == 1 ? launch :
                           path == 2 ? consume : ack;
        auto& f = m.fault(n);
        if (!k) f.refuse = true;
        if (k == 1) f.stopAfter = mi && p.direct() ? 4 : 6;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = mi && p.direct() ? 5 : 7;
        if (k == 5) f.releaseAfter = 1;
        auto r = finish(rig,w,path == 3 ? w.startAcknowledge(deadline,2,1) :
            path == 2 ? w.startObserve(P::A,deadline,2,1) : w.startArm(request(p,1),deadline,2,1));
        const auto& d = r.detail;
        const bool possible = mi && k;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n &&
              flags(d.open,mi,possible,possible && !p.direct(),path != 2 || possible,k == 5) &&
              d.nativeError == (k ? 0 : -9) && d.cleanupError == (k == 5 ? -6 : 0) &&
              d.attempt.lateReturn() == (k == 3) && m.bus.sessions == n-(k ? 0u : 1u),
              "fault and open obligations");
        if (mi) {
            check(m.log.back().requested == (p.direct() ? Bytes{2,0xC5,16,0,Byte(path == 1 ? 2 : 1)} :
                                                        Bytes{2,3,4,16,5,2,128}) && r.access &&
                  (path == 1 ? r.access->write : r.consumed) == (k ? Effect::Possible : Effect::None),
                  "command progress at launch");
        } else {
            check(r.powerWrite == (k ? Effect::Possible : Effect::None) &&
                  (k == 4 || (path == 3 ? !(m.power & 0x10000) : bool(m.power & 0x4000)) == (k >= 2)),
                  "final host write acceptance");
        }
        check(w.check().detail.code == C::InvalidRequest && rig.owner.state() ==
              (k == 4 ? AccessState::Closed : AccessState::Uncertain) &&
              w.startObserve(P::A,deadline,2,1).detail.code == C::NotReady && m.log.size() == n,"no replay");
        if (k == 5) m.release();
        m.reset();
        check(rig.owner.startup(m.bus.nowUs+deadline,{2,1,1}).detail.code == C::Success,"reset and revalidate");
    }
}
#else
static_assert(!enabled<Controller>);
#endif
} // namespace

int main() {
    const auto exercise = [](Part p) {
        ordinary(p);
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
        transcript(p,P::A);
        transcript(p,P::B);
        matches(p);
        wireLimits(p);
        guards(p);
        if (!p.first()) waitAckRouting(p);
        saved(p);
        duringArm(p);
#if defined(LAN925X_ENABLE_POWER) && LAN925X_ENABLE_POWER
        sleepAndDetect(p);
#endif
        notification(p);
        delayedAndReset(p);
        faults(p);
#endif
    };
    for (auto p : parts) exercise(p);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            ordinary(q);
#if defined(LAN925X_ENABLE_WAKE) && LAN925X_ENABLE_WAKE
            transcript(q,P::A);
            transcript(q,P::B);
#endif
        });
        exercise(p);
    }
#endif
    return failures ? 1 : 0;
}
