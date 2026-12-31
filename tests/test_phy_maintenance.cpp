#include "support/MiiRig.h"

namespace {
using namespace mii_test;
template<class T, class = void> constexpr bool enabled = false;
template<class T> constexpr bool enabled<T,std::void_t<decltype(&T::startMaintenance)>> = true;

void closed(Part p) {
    Rig rig(p);
    for (auto number : {0u,4u,7u,18u,24u,25u,27u,28u})
        check(rig.work.startWrite(P::A,number,0xFFFF,0x8000,deadline,2,1).detail.code == C::InvalidRequest,
              "no raw launch");
    check(rig.m.log.empty() && !rig.m.cables[0].starts,"no CS");
}

#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
static_assert(enabled<Work>);
using A = PhyAction;
using L = PhyLink;
using Request = PhyMaintenanceRequest;

Request down(A a, P phy = P::A, Word value = 0) {
    return {phy,Medium::Copper,L::Down,a,value};
}

MiiResult run(Rig& rig, Request req, std::uint16_t limit = 2) {
    auto r = rig.work.startMaintenance(req,deadline,limit,2,1);
    check(r.detail.attempts <= 2,"start bound");
    return rig.finish(r,700);
}

struct Trace {
    Part part;
    std::vector<Bytes> frames{};
    std::vector<std::size_t> launches{};
    std::vector<std::size_t> updates{};
    Byte address;
    Trace(Part p, Byte target) : part(p), address(target) {
        csr(0x510); csr(0x141); csr(0x110); csr(0x516); csr(0x517); csr(0x517,1);
        guard(); csr(0x512); csr(0x513); csr(0x514);
        guard(); csr(0x512,target);
        mi(18); mi(0); mi(25);
    }
    void read(Byte lo, Byte hi = 3) {
        if (part.direct()) {
            if (part.rate.configure) frames.push_back(configuredRead(0x30,lo));
            else frames.push_back({3,0x30,lo,0,0,0,255});
            return;
        }
        frames.push_back(part.first() ? Bytes{11,hi,lo,0,0,0,0,0} : Bytes{11,hi,lo,4,0,0,0,0,0});
    }
    void csr(unsigned offset, std::optional<Word> data = {}) {
        const Byte width = offset == 0x510 || offset == 0x514 || offset == 0x110 ? 2 : 1;
        if (part.direct()) {
            frames.push_back(directWord(offset,width,data));
            return;
        }
        read(4);
        if (data) frames.push_back({2,3,0,Byte(*data),Byte(*data>>8),0,0});
        frames.push_back({2,3,4,Byte(offset),Byte(offset>>8),width,Byte(data ? 128 : 192)});
        read(4);
        if (!data) read(0);
    }
    void guard() { csr(0x516); csr(0x517); csr(0x510); }
    void mi(Byte number, std::optional<Word> data = {}) {
        guard(); csr(0x513,number);
        if (data) { csr(0x514,data); csr(0x514); }
        csr(0x512); csr(0x513); guard();
        launches.push_back(frames.size()+(part.direct() ? 1 : 3));
        if (data) updates.push_back(launches.back());
        csr(0x510,data ? 512 : 256); csr(0x510); csr(0x510);
        if (!data) { guard(); csr(0x514); }
    }
    void cable(bool rx, Word originalControl = 0x3100) {
        mi(17); mi(27); mi(27,rx ? 0xA800 : 0x8800); mi(27);
        mi(0,0x2100); mi(0); guard(); csr(0x110);
        mi(25,0xC000); mi(25); mi(25);
        mi(0,originalControl); mi(0); mi(27,0xC800); mi(27);
    }
    void finish() {
        guard(); csr(0x512,17); csr(0x513,31); csr(0x514,0x1234);
        csr(0x512); csr(0x513); csr(0x514);
        guard(); csr(0x517,0); csr(0x517);
    }
    void verify(Rig& rig, const MiiResult& r) {
        finish();
        const auto& m = rig.m;
        check(r.detail.code == C::Success && r.data && r.restored && r.maintenance &&
              r.phyAddress == address && r.claim == Effect::Completed && r.release == Effect::Completed &&
              flags(r.detail.open) && !m.core[0x517] && m.core[0x512] == 17 && m.core[0x513] == 31 &&
              m.core[0x514] == 0x34 && m.core[0x515] == 0x12 && rig.owner.state() == AccessState::Ready,
              "verified clean release");
        check(frames.size() == m.bus.sessions && m.log.size() == frames.size() &&
              r.detail.attempts == frames.size(),"exact dispatch count");
        std::size_t bytes{};
        for (std::size_t i = 0; i < frames.size() && i < m.log.size(); ++i) {
            const auto& s = m.log[i];
            bytes += frames[i].size();
            check(s.requested == frames[i] && s.clocked == frames[i].size() && s.miso.size() == s.clocked &&
                  s.reported.received == s.clocked && s.deadline == deadline && s.released &&
                  s.error == Error::None,"exact MOSI RX and CS");
        }
        check(r.detail.sent == bytes && r.detail.received == bytes,"wire totals");
    }
};

void seed(Rig& rig, unsigned target) {
    rig.m.phys[target][27] = 0xC810;
    rig.m.phys[target][25] = 0x47FF;
}

void cables(Part p) {
    for (auto phy : {P::A,P::B}) for (bool rx : {false,true}) for (Word type = 0; type < 4; ++type) {
        Rig rig(p,3);
        const Byte target = phy == P::A ? 2 : 1;
        auto& m = rig.m;
        seed(rig,target);
        const std::uint16_t original = rx ? 0x0100 : 0x3100;
        m.phys[target][0] = original;
        const auto other = m.phys[3u-target];
        auto& c = m.cables[target];
        c.result[rx ? 1 : 0] = std::uint16_t(type*512+49);
        Trace trace(p,target);
        trace.cable(rx,original);
        check(trace.updates == (p.direct() ? std::vector<std::size_t>{108,138,172,218,248} :
                                             std::vector<std::size_t>{431,551,687,871,991}),"independent launch indices");
        const auto r = run(rig,down(rx ? A::TdrRx : A::TdrTx,phy));
        trace.verify(rig,r);
        check(r.detail.attempts == (p.direct() ? 280u : 1120u) && r.maintenance && r.maintenance->faultType == type &&
              r.maintenance->distance == (type == 1 || type == 2 ? std::optional<Byte>{49} : std::nullopt) &&
              r.maintenance->trigger == Effect::Completed && r.maintenance->polls == 2 &&
              r.maintenance->settingsRestored && !r.maintenance->restoreRequired &&
              r.maintenance->originalControl == original &&
              c.starts == 1 && m.phys[target][27] == 0xC810 && m.phys[target][0] == original &&
              m.phys[3u-target] == other,"TDR type, valid distance, pair and restoration");
    }
}

void modes(Part p) {
    struct Mode { A action; Word write; bool temporary; };
    for (auto phy : {P::A,P::B}) for (auto test : {
            Mode{A::SoftReset,0x8000,false}, Mode{A::Restart,0x3300,false},
            Mode{A::Force10Half,0,false}, Mode{A::Force10Full,0x100,false},
            Mode{A::Force100Half,0x2000,false}, Mode{A::Force100Full,0x2100,false},
            Mode{A::Near10,0x4100,true}, Mode{A::Near100,0x6100,true},
            Mode{A::Connector10,0x100,true}, Mode{A::Connector100,0x2100,true}}) {
        Rig rig(p);
        const Byte target = phy == P::A ? 0 : 1;
        auto& m = rig.m;
        auto& bank = m.phys[target];
        bank[16] = 9; bank[17] = test.temporary ? 0x42 : 0x2042; bank[24] = 1234; bank[25] = 0x4107;
        bank[27] = 0xC800; bank[26] = 19;
        const auto other = m.phys[1u-target];
        Trace trace(p,target);
        if (test.temporary) trace.mi(17);
        trace.mi(0,test.write); trace.mi(0);
        const bool reset = test.action == A::SoftReset, restart = test.action == A::Restart;
        if (reset || restart) trace.mi(0);
        if (test.temporary) { trace.mi(0,0x3100); trace.mi(0); }
        auto r = rig.work.startMaintenance(down(test.action,phy),deadline,2,2,1);
        unsigned holds{};
        for (unsigned i = 0; i < 500 && r.detail.code == C::Pending; ++i) {
            if (r.maintenance && r.maintenance->testActive) {
                ++holds;
                check(bank[0] == test.write && r.maintenance->restoreRequired && !r.data &&
                      rig.work.startMaintenance(down(A::SoftReset),deadline,2,2,1).detail.code == C::Busy,
                      "verified loopback interval and exclusive owner");
            }
            const auto prior = r.detail.attempts;
            r = rig.work.check();
            check(r.detail.attempts-prior <= 3,"control step bound");
        }
        trace.verify(rig,r);
        check(holds == unsigned(test.temporary) && r.maintenance && !r.maintenance->restoreRequired &&
              r.maintenance->settingsRestored == test.temporary && r.maintenance->control == Effect::Completed &&
              bank[0] == (test.temporary || reset || restart ? 0x3100u : test.write) &&
              bank[16] == 9 && bank[17] == (reset || test.temporary ? 0x42 : 0x2042) && bank[24] == 1234 &&
              bank[25] == 0x4107 && bank[27] == 0xC800 && bank[26] == (reset ? 0 : 19) &&
              m.cables[target].resets == unsigned(reset) && m.cables[target].restarts == unsigned(restart) &&
              m.phys[1u-target] == other,"control, NASR, loopback and companion");
    }
}

void settings(Part p) {
    struct Setting { A action; Byte reg; Word value; };
    for (auto test : {Setting{A::Advertisement,4,0x8101},Setting{A::NextPage,7,0x3123},
                      Setting{A::TdrPattern,24,0xFFFF},Setting{A::Crossover,27,0xC800}}) {
        Rig rig(p);
        auto& bank = rig.m.phys[1];
        bank[7] = 0x2801;
        bank[27] = 0x30;
        const auto value = test.value + unsigned(test.reg == 27 && p.first())*32;
        Trace trace(p,1);
        trace.mi(test.reg); trace.mi(test.reg,value); trace.mi(test.reg);
        const auto r = run(rig,down(test.action,P::B,test.value));
        trace.verify(rig,r);
        check(r.maintenance && r.maintenance->setting == Effect::Completed &&
              bank[test.reg] == value + (test.reg == 7 ? 2048u : test.reg == 27 ? 16u : 0u) &&
              rig.m.miWrites == 1,"configuration preserves RO and unrelated fields");
    }
    if (p.first()) {
        Rig rig(p);
        check(run(rig,down(A::LinkDefaults)).detail.code == C::InvalidRequest && rig.m.log.empty(),
              "no 52 HW_CFG writes");
        rig.m.phys[0][18] = 0x460;
        rig.m.phys[0][0] = 0x2100;
        check(run(rig,{P::A,Medium::Fiber,L::Down,A::SoftReset}).detail.code == C::Success &&
              rig.m.phys[0][0] == 0x2100 && rig.m.phys[0][18] == 0x460,"52 FX stays strapped");
        return;
    }
    for (auto phy : {P::A,P::B}) for (Word bits = 0; bits < 4; ++bits) {
        Rig rig(p);
        rig.m.phyDefaults = 0x7800000;
        const bool b = phy == P::B;
        const Word expected = (b ? 0x2800000u : 0x5000000u) |
            (bits & 1 ? (b ? 0x1000000u : 0x800000u) : 0u) |
            (bits & 2 ? (b ? 0x4000000u : 0x2000000u) : 0u);
        Trace trace(p,b ? 1 : 0);
        trace.guard(); trace.read(0x74,0); trace.guard();
        trace.frames.push_back({2,Byte(p.direct() ? 0x30 : 0),0x74,4,0,Byte(expected>>16),Byte(expected>>24)});
        trace.guard(); trace.read(0x74,0);
        const auto r = run(rig,down(A::LinkDefaults,phy,bits));
        trace.verify(rig,r);
        check(r.maintenance && r.maintenance->setting == Effect::Completed &&
              r.maintenance->originalHardware == 0x0F800004 && rig.m.phyDefaults == expected &&
              rig.m.polarity == 4 && !rig.m.miWrites,"HW_CFG defaults preserve other port and LEDs");
    }
}

void matched(Part p) {
    for (Byte code : {Byte{0},Byte{7},Byte{15}}) {
        Rig rig(p,3);
        auto& m = rig.m;
        m.core[0x110] |= 64;
        m.phys[2][31] = 0x1018;
        m.phys[2][28] = std::uint16_t(code*4096 + 4095);
        Trace trace(p,2);
        trace.mi(31); trace.mi(28); trace.mi(31); trace.guard(); trace.csr(0x110);
        const auto r = run(rig,{P::A,Medium::Copper,L::Up100,A::MatchedLength});
        trace.verify(rig,r);
        check(r.maintenance && r.maintenance->matchedLength == code && !r.maintenance->faultType &&
              !m.miWrites,"matched length only, ignore reserved bits");
    }
    for (Word status : {0x1014u,0x18u,0x101Cu}) {
        Rig rig(p);
        rig.m.core[0x110] |= 32;
        rig.m.phys[1][31] = std::uint16_t(status);
        const auto r = run(rig,{P::B,Medium::Copper,L::Up100,A::MatchedLength});
        check(r.detail.code == C::NotReady && !r.data && !rig.m.miWrites,"wrong active speed");
    }
}

void invalid(Part p) {
    Rig rig(p);
    for (auto req : {Request{},down(A::None),down(A::MatchedLength),down(A::Restart,P::External),
                     Request{P::A,Medium::Copper,L::Unknown,A::Restart},
                     Request{P::A,Medium::Fiber,L::Down,A::TdrRx},
                     Request{P::A,Medium::Copper,L::Up100,A::TdrTx},
                     Request{P::B,Medium::Copper,L::Up10,A::MatchedLength},
                     Request{P::B,Medium::Fiber,L::Down,A::Restart},
                     down(A::Crossover,P::B,0xE000),down(A::Advertisement,P::B,0x1101),
                     down(A::Advertisement,P::A,0x100),down(A::NextPage,P::A,0x800),
                     down(A::TdrPattern,P::A,65536),down(A::LinkDefaults,P::B,4)})
        check(run(rig,req).detail.code == C::InvalidRequest,"invalid input");
    auto req = down(A::TdrRx);
    check(run(rig,req,0).detail.code == C::InvalidRequest &&
          rig.work.startMaintenance(req,deadline,65535,65535,65535).detail.code == C::InvalidRequest &&
          rig.work.startMaintenance(req,deadline,1,1,1).detail.code == C::InvalidRequest &&
          rig.work.startMaintenance(req,deadline,1,2,0).detail.code == C::InvalidRequest &&
          rig.m.log.empty(),"bad limits before CS");

    for (unsigned i = 0; i < 10; ++i) {
        Rig r(p,3);
        auto& m = r.m;
        if (i == 0) m.core[0x510] |= 4;
        if (i == 1) m.core[0x141] |= 2;
        if (i == 2) m.core[0x141] |= 64;
        if (i == 3) m.core[0x110] |= 64;
        if (i == 4) m.phys[2][18] ^= 1;
        if (i == 5) { m.cables[2].stuck = true; m.phys[2][25] = 0x8000; }
        if (i == 6) { m.cables[2].stuck = true; m.phys[2][0] = 0x8000; }
        if (i == 7) m.phys[2][0] = 0x800;
        if (i == 8) m.phys[2][27] = 0x6000;
        if (i == 9) m.phys[2][18] |= 0x400;
        if (i == 9 && !p.first()) continue;
        const auto result = run(r,req);
        const auto code = i == 3 || i == 7 ? C::NotReady : i == 5 || i == 6 ? C::Busy : C::ConfigurationMismatch;
        check(result.detail.code == code && !result.data && !m.miWrites && !m.cables[2].starts &&
              (i >= 4 || (!m.miReads && !m.core[0x517])),"device refusal, no PHY write");
    }
    for (bool held : {false,true}) for (auto phy : {P::A,P::B}) for (unsigned mode : {5u,6u}) {
        Rig r(p,3);
        const unsigned target = phy == P::A ? 2u : 1u;
        r.m.phys[target][18] = std::uint16_t((mode << 5) | target);
        r.m.ignoreMiRelease = held;
        const auto staged = r.m.core[0x512] | r.m.core[0x513] << 8;
        const auto result = run(r,down(A::TdrTx,phy));
        check(result.detail.code == (mode == 5 ? C::ConfigurationMismatch : C::NotReady) &&
              !result.data && result.restored && flags(result.detail.open,held) &&
              r.m.miReads == 1 && !r.m.miWrites && !r.m.cables[target].starts,
              "reserved or powered-down MODE blocks a normal-looking Basic Control");
        check(result.maintenance && result.release == Effect::Completed && result.pdiAccess == Byte(held) &&
              (result.maintenance->releaseFailure == C::CleanupError) == held &&
              result.maintenance->releaseFailure.has_value() == held &&
              (r.m.core[0x512] | r.m.core[0x513] << 8) == staged,
              "failed release stays separate from the refusal");
    }
    {
        Rig r(p,3);
        r.m.ignoreMiRelease = true;
        const auto result = run(r,down(A::Restart));
        check(result.detail.code == C::CleanupError && result.maintenance &&
              result.maintenance->releaseFailure == C::CleanupError && !result.data &&
              flags(result.detail.open,true),"failed release after a completed action");
    }
    Rig independent(p,3);
    independent.m.core[0x141] |= 16;
    check(run(independent,req).detail.code == C::Success,"other port only");
}

void limits(Part p) {
    Rig slow(p);
    auto& m = slow.m;
    m.miReadDelay = m.miWriteDelay = 2;
    m.busyReads = 1;
    auto r = slow.work.startMaintenance(down(A::TdrRx),deadline,2,3,2);
    r = slow.finish(r,950);
    // 280 fields plus a third MI poll on each of 16 commands. Two CSR polls.
    check(r.detail.code == C::Success && r.detail.attempts == (p.direct() ? 296u : 1480u) && m.cables[0].starts == 1 &&
          r.readPolls == 3 && r.writePolls == 3,"fresh limits on nested polls");

    Rig shortTime(p);
    auto& t = shortTime.m;
    r = shortTime.work.startMaintenance(down(A::TdrTx),t.bus.nowUs+500,2,2,1);
    check(r.detail.code == C::Deadline && t.log.empty(),"reserve setup through release");
    Rig expired(p);
    r = expired.work.startMaintenance(down(A::Near10),deadline,2,2,1);
    while (r.detail.code == C::Pending && !r.maintenance->testActive) r = expired.work.check();
    const auto count = expired.m.log.size();
    expired.m.bus.nowUs = deadline;
    r = expired.work.check();
    check(r.detail.code == C::Deadline && expired.m.log.size() == count && flags(r.detail.open,true) &&
          r.maintenance && r.maintenance->restoreRequired && !r.maintenance->settingsRestored &&
          expired.m.miWrites == 1,"no new traffic after loopback deadline");
}

void interrupted(Part p) {
    for (auto action : {A::TdrTx,A::Near100,A::Connector10}) {
        Rig rig(p);
        rig.m.phys[0][17] = 0x2000;
        auto r = run(rig,down(action));
        check(r.detail.code == C::NotReady && !rig.m.miWrites && r.restored,"EDPD can suppress transmission");
    }
    for (auto action : {A::SoftReset,A::Restart,A::TdrRx}) {
        Rig rig(p);
        rig.m.cables[0].stuck = true;
        const auto r = run(rig,down(action));
        check(r.detail.code == C::NotReady && r.maintenance && r.maintenance->polls == 2 &&
              r.maintenance->restoreRequired == (action == A::TdrRx) && r.restored &&
              !r.maintenance->settingsRestored && !r.data && flags(r.detail.open) &&
              rig.owner.state() == AccessState::Uncertain,"device limit, no unsafe restore");
    }
    for (bool late : {false,true}) {
        Rig rig(p);
        auto& m = rig.m;
        if (!late) m.core[0x110] = 0;
        auto r = rig.work.startMaintenance(down(A::TdrTx),deadline,2,2,1);
        while (r.detail.code == C::Pending) {
            if (late && m.miWrites == 2) m.core[0x110] = 0;
            r = rig.work.check();
        }
        check(r.detail.code == C::NotReady && !r.data && !m.cables[0].starts &&
              flags(r.detail.open,late) && r.maintenance && r.maintenance->restoreRequired == late &&
              m.miWrites == (late ? 2u : 0u),"lost PDI readiness at entry or before trigger");
    }
    {
        Rig rig(p);
        rig.m.cables[0].delay = 0;
        rig.m.cables[0].result[0] = 0x21A;
        rig.m.phys[0][25] = 0x31A;
        const auto r = run(rig,down(A::TdrTx));
        check(r.detail.code == C::NotReady && r.maintenance && !r.maintenance->distance &&
              !r.maintenance->faultType && r.maintenance->settingsRestored && !r.data,
              "unobserved restart and identical sticky result cannot prove freshness");
    }
    for (unsigned phase : {1u,2u,3u,4u,5u,6u}) {
        Rig rig(p);
        seed(rig,0);
        auto& m = rig.m;
        auto r = rig.work.startMaintenance(down(A::TdrTx),deadline,2,2,1);
        while (r.detail.code == C::Pending) {
            if (phase == 1 && m.miWrites == 1) m.phys[0][27] = 0;
            if (phase == 2 && m.miWrites == 2) m.phys[0][0] = 0x3100;
            if (phase == 3 && m.miWrites == 2) m.core[0x110] |= 16;
            if (phase == 4 && m.miWrites == 4) m.phys[0][0] = 0x2100;
            if (phase == 5 && m.miWrites == 5) m.phys[0][27] = 0;
            if (phase == 6 && m.miWrites == 3) m.phys[0][25] &= 0xBFFF;
            r = rig.work.check();
        }
        check(r.detail.code == (phase >= 4 ? C::CleanupError : phase == 3 ? C::NotReady :
                                C::ConfigurationMismatch) && r.maintenance && r.maintenance->restoreRequired &&
              !r.maintenance->settingsRestored && !r.maintenance->faultType && !r.data && r.restored &&
              m.cables[0].starts == unsigned(phase >= 4) && flags(r.detail.open),
              "setup, returning link or failed restore stops without relaunch");
        if (phase == 6)
            check(m.miWrites == 5 && m.phys[0][0] == 0x3100 && m.phys[0][27] == 0xC810 &&
                  r.maintenance && r.maintenance->originalSetting == 0x47FF &&
                  r.maintenance->restoreControl == Effect::Completed &&
                  r.maintenance->restoreCrossover == Effect::Completed && !r.maintenance->distance,
                  "changed filter still restores mode and pair without rewriting register 25");
    }
    {
        Rig first(p), second(p);
        auto r = first.work.startMaintenance(down(A::TdrRx),deadline,2,2,1);
        while (r.detail.code == C::Pending && !first.m.cables[0].starts) r = first.work.check();
        check(r.detail.code == C::Pending && run(second,down(A::Restart)).detail.code == C::Success &&
              second.m.cables[0].restarts == 1 && !second.m.cables[0].starts,"independent controller");
        const auto count = first.m.log.size();
        first.m.reset();
        r = first.work.check();
        check(r.detail.code == C::Invalidated && r.detail.attempt.generationChanged &&
              first.owner.state() == AccessState::Closed && first.m.log.size() == count &&
              r.maintenance && r.maintenance->restoreRequired && !r.data,"no restoration after chip reset");
    }
}

// One-based CSR CMD writes for every MDIO transfer. Finish a lost launch
// independently of the driver, including a failure during either restore.
void faults(Part p, A action) {
    Trace trace(p,0);
    const bool cable = action == A::TdrTx;
    const bool matchedRead = action == A::MatchedLength;
    const bool host = action == A::LinkDefaults;
    const bool setting = action == A::NextPage;
    const bool loopback = action == A::Near100 || action == A::Connector10;
    std::size_t hostLaunch{};
    if (cable) trace.cable(false);
    else if (matchedRead) { trace.mi(31); trace.mi(28); trace.mi(31); }
    else if (host) {
        trace.guard(); trace.read(0x74,0); trace.guard();
        hostLaunch = trace.frames.size()+1;
        trace.launches.push_back(hostLaunch);
        trace.frames.push_back({2,Byte(p.direct() ? 0x30 : 0),0x74,4,0,128,2});
    } else if (setting) { trace.mi(7); trace.mi(7,1); trace.mi(7); }
    else {
        if (loopback) trace.mi(17);
        trace.mi(0,0); trace.mi(0);
        if (loopback) { trace.mi(0,0); trace.mi(0); }
        else if (action == A::SoftReset || action == A::Restart) trace.mi(0);
    }
    for (auto n : trace.launches) for (unsigned k = 0; k < 7; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        auto req = down(action);
        if (host) req.value = 3;
        if (setting) req.value = 1;
        if (cable) seed(rig,0);
        if (matchedRead) {
            req.link = L::Up100;
            m.core[0x110] |= 16;
            m.phys[0][31] = 0x1018;
        }
        auto& f = m.fault(n);
        if (k == 0) f.refuse = true;
        if (k == 1) f.stopAfter = trace.frames[n-1].size()-1;
        if (k == 2) f.loseAfter = 0;
        if (k == 3) f.lateAfter = 1;
        if (k == 4) f.resetAfter = trace.frames[n-1].size();
        if (k >= 5) f.releaseAfter = 1;
        if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
        auto r = run(rig,req);
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const bool hw = n == hostLaunch;
        const bool possible = k != 0;
        const bool accepted = k >= 2 && k != 4;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.data &&
              r.maintenance && !r.maintenance->faultType && r.claim == Effect::Completed &&
              r.release == Effect::None && flags(d.open,true,possible && !hw,possible && !hw && !p.direct(),possible,k >= 5) &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3) && m.bus.sessions == n - (possible ? 0u : 1u) &&
              rig.owner.state() == (k == 4 ? AccessState::Closed : AccessState::Uncertain) &&
              rig.work.check().detail.code == C::InvalidRequest &&
              rig.work.startMaintenance(req,deadline,2,2,1).detail.code == C::NotReady &&
              m.log.size() == n,"open flags, error, progress, no publication or replay");
        if (k >= 5) m.release();
        if (m.busy()) { Session complete{}; m.advanceCsr(complete); }
        m.finishMi();
        auto progress = [&](std::size_t at) {
            return n > at ? Effect::Completed : n == at && possible ? Effect::Possible : Effect::None;
        };
        if (cable && r.maintenance) {
            const auto& t = *r.maintenance;
            const auto& u = trace.updates;
            check(t.crossover == progress(u[0]) && t.control == progress(u[1]) &&
                  t.trigger == progress(u[2]) && t.restoreControl == progress(u[3]) &&
                  t.restoreCrossover == progress(u[4]) &&
                  m.cables[0].starts == unsigned(n > u[2] || (n == u[2] && accepted)),
                  "per-write evidence through failed restore");
        }
        if (hw) check(r.address == (p.direct() ? 0x3074 : 0x74) && r.maintenance && r.maintenance->setting == progress(n) &&
                      m.linkDefaults() == (accepted ? 0x2800000u : 0u),"lost HW_CFG delivered once");
        if (k != 4) {
            unsigned updates{};
            for (auto at : trace.updates) if (at < n || (at == n && accepted)) ++updates;
            check(m.miWrites == updates,"exact accepted MI writes");
        }
    }
}

#else
static_assert(!enabled<Work>);
#endif
} // namespace

int main() {
    const auto exercise = [](Part p) {
        closed(p);
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
        cables(p);
        modes(p);
        settings(p);
        matched(p);
        invalid(p);
        limits(p);
        interrupted(p);
        for (auto a : {A::SoftReset,A::Restart,A::Force100Half,A::Near100,A::Connector10,
                       A::NextPage,A::MatchedLength,A::TdrTx}) faults(p,a);
        if (!p.first()) faults(p,A::LinkDefaults);
#endif
    };
    for (auto p : mii_test::parts) exercise(p);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            closed(q);
#if defined(LAN925X_ENABLE_PHY_MAINTENANCE) && LAN925X_ENABLE_PHY_MAINTENANCE
            cables(q);
            modes(q);
            settings(q);
#endif
        });
        exercise(p);
    }
#endif
    return mii_test::failures ? 1 : 0;
}
