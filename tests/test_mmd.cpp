#include "support/MiiRig.h"

namespace {
using namespace mii_test;
using D = MmdDevice;
template<class T, class = void> constexpr bool hasMmd = false;
template<class T> constexpr bool hasMmd<T,std::void_t<decltype(&T::startMmdRead)>> = true;
template<class T, class = void> constexpr bool hasEnable = false;
template<class T> constexpr bool hasEnable<T,std::void_t<decltype(&T::startEeeEnable)>> = true;
template<class T, class = void> constexpr bool hasAdv = false;
template<class T> constexpr bool hasAdv<T,std::void_t<decltype(&T::startEeeAdvertisement)>> = true;

void rawRefusals(Part p) {
    Rig rig(p);
    for (auto number : {13u,14u,16u}) {
        check(rig.work.startRead(P::A,number,deadline,2,1).detail.code == C::InvalidRequest &&
              rig.work.startConsume(P::A,number,deadline,2,1).detail.code == C::InvalidRequest &&
              rig.work.startWrite(P::B,number,4,4,deadline,2,1).detail.code == C::InvalidRequest,
              "no raw MMD or EEE bypass");
    }
    check(rig.m.log.empty() && !rig.m.miWrites && rig.m.phys[0][16] == 1,"startup untouched");
}

#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
static_assert(hasMmd<Work>);
constexpr MmdSelector status{D::Vendor1,8}, errors{D::Pcs,22}, adv{D::AutoNegotiation,60};

struct Trace {
    std::vector<Bytes> frames;
    std::vector<std::size_t> commands; // CSR field offsets, starting at zero
    Trace(Part p, Word hz, Byte phy, MmdSelector s, std::optional<Word> advertisement = {}) {
        auto read = [&](Byte lo) {
            if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
            return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
        };
        auto csr = [&](Byte offset, std::optional<Word> data = {}) {
            const Byte width = offset == 16 || offset == 20 ? 2 : 1;
            frames.push_back(read(4));
            if (data) frames.push_back({2,3,0,Byte(*data),Byte(*data>>8),0,0});
            frames.push_back({2,3,4,offset,5,width,Byte(data ? 128 : 192)});
            frames.push_back(read(4));
            if (!data) frames.push_back(read(0));
        };
        auto guard = [&] { csr(22); csr(23); csr(16); };
        auto mi = [&](Byte reg, std::optional<Word> data = {}) {
            guard(); csr(19,reg);
            if (data) { csr(20,data); csr(20); }
            csr(18); csr(19); guard();
            commands.push_back(frames.size()/4);
            csr(16,data ? 512 : 256); csr(16); csr(16);
            if (!data) { guard(); csr(20); }
        };
        csr(16); csr(22); csr(23); csr(23,1);
        guard(); csr(18); csr(19); csr(20);
        guard(); csr(18,phy);
        if (advertisement) mi(16);
        const auto device = static_cast<Word>(s.device);
        mi(13,device); mi(13);
        mi(14,s.index); mi(14);
        mi(13,16384+device); mi(13);
        mi(14,advertisement);
        guard(); csr(18,17); csr(19,31); csr(20,0x1234);
        csr(18); csr(19); csr(20);
        guard(); csr(23,0); csr(23);
    }
};

void verify(Rig& rig, MiiResult r, const std::vector<Bytes>& frames, Word data) {
    auto& m = rig.m;
    check(r.detail.code == C::Success && r.data == data && r.restored && flags(r.detail.open) &&
          r.claim == Effect::Completed && r.release == Effect::Completed && !m.core[0x517] &&
          m.core[0x512] == 17 && m.core[0x513] == 31 && m.core[0x514] == 0x34 && m.core[0x515] == 0x12 &&
          rig.owner.state() == AccessState::Ready,"publish only after verified release");
    check(m.log.size() == frames.size() && m.bus.sessions == frames.size() &&
          r.detail.attempts == frames.size(),"exact exchanges");
    std::size_t bytes{};
    for (std::size_t n = 0; n < frames.size() && n < m.log.size(); ++n) {
        const auto& f = m.log[n];
        bytes += frames[n].size();
        check(f.requested == frames[n] && f.clocked == frames[n].size() && f.miso.size() == f.clocked &&
              f.reported.received == f.clocked && f.deadline == deadline && f.released &&
              f.error == Error::None,"exact MOSI, CS, RX and deadline");
    }
    check(r.detail.sent == bytes && r.detail.received == bytes,"wire totals");
    m.log.clear();
    m.bus.sessions = 0;
}

void observations(Part p, Word hz) {
    Rig rig(p,3,0,hz);
    auto& m = rig.m;
    for (auto phy : {P::A,P::B}) {
        const Byte a = phy == P::A ? 2 : 1;
        auto& e = m.extended[a];
        e.capability = e.partner = 2;
        e.reservedControl = phy == P::B ? 0x3FE0 : 0;
        e.errors = 65534;
        e.wakeError(); e.wakeError();
        // Begin in data mode pointed at the destructive counter.
        m.phys[a][13] = 0x4003;
        m.phys[a][14] = 22;
        for (auto dev : {D::Pcs,D::AutoNegotiation,D::Vendor1}) {
            for (Word i : {5u,6u,8u,20u,60u,61u}) {
                const bool valid = i <= 6 || (i == 8 && dev == D::Vendor1) ||
                    (!p.first() && ((dev == D::Pcs && i == 20) || (dev == D::AutoNegotiation && i >= 60)));
                const MmdSelector s{dev,i};
                auto r = rig.work.startMmdRead(phy,s,deadline,2,1);
                if (!valid) {
                    check(r.detail.code == C::InvalidRequest && m.log.empty(),"exact model and bank rights");
                    continue;
                }
                check(r.detail.attempts == 2,"bounded start");
                r = rig.finish(r);
                const auto expected = i == 5 ? 136u : i == 6 ? 16384u : i == 8 ? 32768u : i == 60 ? 0u : 2u;
                verify(rig,r,Trace(p,hz,a,s).frames,expected);
                check(r.detail.attempts == 536 && r.mmd && r.mmd->selector.index == i &&
                      r.mmd->selector.device == dev && r.read == Effect::Completed && r.write == Effect::None &&
                      !e.consumed && e.errors == 65535 && m.phys[a][14] == i,"fresh bank and non-consuming");
            }
        }
        auto r = rig.work.startConsumeWakeErrors(phy,deadline,2,1);
        if (p.first()) check(r.detail.code == C::InvalidRequest && m.log.empty(),"no 52 wake counter");
        else {
            r = rig.finish(r);
            verify(rig,r,Trace(p,hz,a,errors).frames,65535);
            check(!e.errors && e.consumed == 1 && r.read == Effect::Completed &&
                  r.detail.operation == Operation::MmdConsume,"consume saturated counter once");
        }
    }
}

void refusals(Part p) {
    Rig rig(p,2,2);
    auto& w = rig.work;
    for (Word dev : {0u,3u,7u,30u,31u,35u,259u,0xFFFFFFFFu})
        for (Word i : {0u,1u,2u,3u,5u,14u,15u,16u,22u,29u,32784u,32785u,32786u,32801u,32808u,
                       32865u,32867u,0x10005u,0xFFFFFFFFu}) {
            if (i == 5 && (dev == 3 || dev == 7 || dev == 30)) continue;
            const MmdSelector s{static_cast<D>(dev),i};
            check(w.startMmdRead(P::A,s,deadline,2,1).detail.code == C::InvalidRequest,"unreviewed selector");
        }
    for (auto phy : {P::External,static_cast<P>(44)})
        check(w.startMmdRead(phy,status,deadline,2,1).detail.code == C::InvalidRequest &&
              w.startConsumeWakeErrors(phy,deadline,2,1).detail.code == C::InvalidRequest &&
              w.startEdpdRead(phy,deadline,2,1).detail.code == C::InvalidRequest,"integrated only");
    for (Word mask : {0u,4u,16u,0x10001u,65535u})
        check(w.startEdpdUpdate(P::A,mask,mask,deadline,2,1).detail.code == C::InvalidRequest,"EDPD rights");
    check(w.startEdpdUpdate(P::A,0x8008,0x8000,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startEdpdUpdate(P::A,8,2,deadline,2,1).detail.code == C::InvalidRequest &&
          w.startMmdRead(P::A,status,deadline,1,1).detail.code == C::InvalidRequest &&
          w.startMmdRead(P::A,status,deadline,65535,65535).detail.code == C::InvalidRequest &&
          w.startMmdRead(P::A,status,deadline,2,0).detail.code == C::InvalidRequest &&
          rig.m.log.empty(),"silent limits");
}

void edpd(Part p) {
    Rig rig(p);
    auto& field = rig.m.phys[1][16];
    field = 0x3F5; // Ignore reserved bits on write. Preserve EEE only where defined.
    verify(rig,rig.finish(rig.work.startEdpdRead(P::B,deadline,2,1)),wire(p,40000000,1,16,{},1),field);
    const Word expected = p.first() ? 0x8009u : 0x800Du;
    const auto r = rig.finish(rig.work.startEdpdUpdate(P::B,0x8008,0x8008,deadline,2,1));
    verify(rig,r,wire(p,40000000,1,16,expected,1),expected);
    check(field == expected && r.write == Effect::Completed,"independent TX NLP with reserved zeros");
    const auto bad = rig.finish(rig.work.startEdpdUpdate(P::B,8,0,deadline,2,1));
    check(bad.detail.code == C::ConfigurationMismatch && bad.restored && rig.m.miWrites == 1 &&
          field == expected,"cannot drop independent mode under TX NLP");
}

#if defined(LAN925X_ENABLE_PHY_EEE_WRITE) && LAN925X_ENABLE_PHY_EEE_WRITE
static_assert(hasEnable<Work> && hasAdv<Work>);
void eee(Part p) {
    Rig rig(p);
    auto& w = rig.work;
    auto& m = rig.m;
    auto& e = m.extended[0];
    if (!p.first()) m.phys[1][16] = 5; // Only the other PHY has EEE enabled.
    auto r = w.startEeeAdvertisement(P::A,true,deadline,2,1);
    if (p.first()) {
        check(r.detail.code == C::InvalidRequest &&
              w.startEeeEnable(P::B,true,deadline,2,1).detail.code == C::InvalidRequest &&
              m.log.empty(),"EEE absent on LAN9252");
        return;
    }
    r = rig.finish(r);
    check(r.detail.code == C::NotReady && !r.data && r.restored && !m.miWrites &&
          m.miReads == 1 && !e.advertisement && flags(r.detail.open),"enable must be on the selected PHY");
    Rig floating(p);
    floating.m.phys[0][16] = 0xFFFF;
    r = floating.finish(floating.work.startEeeAdvertisement(P::A,true,deadline,2,1));
    check(r.detail.code == C::FloatingBus && r.restored && !floating.m.miWrites,
          "all ones never authorizes advertisement");
    Rig withdraw(p);
    withdraw.m.extended[0].advertisement = 2;
    r = withdraw.finish(withdraw.work.startEeeAdvertisement(P::A,false,deadline,2,1));
    check(r.data == 0 && !withdraw.m.extended[0].advertisement && withdraw.m.phys[0][16] == 1,
          "withdrawal allowed with EEE disabled");
    Rig enabled(p);
    auto& target = enabled.work;
    auto& chip = enabled.m;
    chip.phys[0][16] = 0xA809;
    for (bool on : {true,false}) {
        const auto update = [&] {
            auto result = enabled.finish(target.startEeeEnable(P::A,on,deadline,2,1));
            const Word expected = on ? 0xA80D : 0xA809;
            verify(enabled,result,wire(p,40000000,0,16,expected,1),expected);
            check(chip.phys[0][16] == expected && chip.phys[1][16] == 1,"only enable bit updated");
        };
        if (on) update();
        r = enabled.finish(target.startEeeAdvertisement(P::A,on,deadline,2,1));
        const Word value = on ? 2 : 0;
        verify(enabled,r,Trace(p,40000000,0,adv,value).frames,value);
        check(r.detail.attempts == 592 && r.write == Effect::Completed && r.read == Effect::None &&
              chip.extended[0].advertisement == value,"advertise or withdraw");
        if (!on) update();
        r = enabled.finish(target.startMmdRead(P::A,adv,deadline,2,1));
        verify(enabled,r,Trace(p,40000000,0,adv).frames,value);
    }
}
#else
static_assert(!hasEnable<Work> && !hasAdv<Work>);
#endif

void limits(Part p) {
    // At 40 MHz a 536-frame read uses 157 seven-byte WRITEs.
    const std::int64_t minimum = p.first() ? 827 : 902;
    for (int extra : {0,1}) {
        Rig rig(p);
        auto r = rig.finish(rig.work.startMmdRead(P::A,status,rig.m.bus.nowUs+minimum+extra,2,1));
        if (extra) check(r.data == 0x8000 && r.detail.sent == (p.first() ? 4131u : 4510u),
                         "exclusive read deadline");
        else check(r.detail.code == C::Deadline && rig.m.log.empty(),"reserve all seven commands");
    }
    Rig slow(p);
    slow.m.miWriteDelay = slow.m.miReadDelay = 2;
    slow.m.busyReads = 1;
    auto r = slow.work.startMmdRead(P::B,status,deadline,3,2);
    for (unsigned n = 0; n < 450 && r.detail.code == C::Pending; ++n) {
        const auto old = r.detail.attempts;
        r = slow.work.check();
        check(r.detail.attempts-old <= 3,"bounded delayed poll");
    }
    check(r.data == 0x8000 && r.detail.attempts == 705 && r.readPolls == 3 && r.writePolls == 3,
          "each command gets a fresh MI and CSR poll budget");
    Rig missing(p);
    missing.m.ignoreMiWrite = true;
    r = missing.finish(missing.work.startMmdRead(P::A,status,deadline,2,1));
    check(r.detail.code == C::NotReady && !r.data && r.restored && r.mmd &&
          r.mmd->commands[1] == Effect::Possible && flags(r.detail.open,false,false,false,true) &&
          !missing.m.miReads && !missing.m.miWrites,"no busy witness never authorizes a data access");
}

void interruptions(Part p) {
    // At completion of each write replace its target before the
    // verification read. A changed function must never authorize 14.
    for (unsigned count : {1u,2u,3u}) {
        Rig rig(p);
        auto& m = rig.m;
        auto r = rig.work.startMmdRead(P::A,status,deadline,2,1);
        while (r.detail.code == C::Pending && (m.miWrites < count || m.core[0x511]))
            r = rig.work.check();
        if (count == 2) m.phys[0][14] ^= 0x200;
        else m.phys[0][13] ^= count == 1 ? 0x4000 : 1;
        r = rig.finish(r);
        check(r.detail.code == C::Invalidated && !r.data && !r.restored && r.read == Effect::None &&
              m.miWrites == count && m.miReads == count && flags(r.detail.open,true) &&
              rig.owner.state() == AccessState::Uncertain,"stale selector stops before data");
    }
    Rig rig(p), other(p);
    auto& m = rig.m;
    auto r = rig.work.startMmdRead(P::B,status,deadline,2,1);
    while (r.detail.code == C::Pending && (m.miWrites < 2 || m.core[0x511])) r = rig.work.check();
    check(other.finish(other.work.startMmdRead(P::A,{D::Pcs,5},deadline,2,1)).data == 136 &&
          rig.work.startMmdRead(P::A,status,deadline,2,1).detail.code == C::Busy,"independent claims");
    const auto n = m.log.size();
    m.bus.nowUs = deadline-1;
    r = rig.finish(r);
    check(r.detail.code == C::Deadline && m.log.size() == n && m.miWrites == 2 &&
          r.detail.open.miiClaimUnresolved && !r.data,"remaining path reserved across pause");
    m.bus.nowUs = deadline;
    m.reset();
    check(rig.owner.startup(2*deadline,{2,1,1}).detail.code == C::Success,"reset and startup");
    m.phys[1][13] = 0x4003;
    m.phys[1][14] = 22;
    m.log.clear();
    m.bus.sessions = 0;
    r = rig.finish(rig.work.startMmdRead(P::B,status,2*deadline,2,1));
    check(r.data == 0x8000 && r.detail.attempts == 536 && !m.extended[1].consumed &&
          m.phys[1][13] == 0x401E && m.phys[1][14] == 8,"full reselection after loss");
}

enum class Path { Observe, Consume, EdpdRead, Update, Enable, Advertise };
void faults(Part p, Path path) {
    const bool update = path == Path::Update || path == Path::Enable;
    const bool direct = path == Path::EdpdRead || update;
    const bool advertise = path == Path::Advertise;
    const bool consume = path == Path::Consume;
    const bool write = update || advertise;
    Trace t(p,40000000,0,advertise ? adv : consume ? errors : status,
            advertise ? std::optional<Word>{2} : std::nullopt);
    if (direct) {
        std::optional<Word> merged;
        if (update) merged = path == Path::Enable ? 5u : 3u;
        t.frames = wire(p,40000000,0,16,merged,1);
        t.commands = {20};
        if (update) t.commands.push_back(37);
    }
    // Exercise every MI command launch and completion, the claim, data,
    // release, and both sides of the final selector-to-data boundary.
    const auto size = t.frames.size();
    for (std::size_t n = 1; n <= size; ++n) {
        const auto i = (n-1)/4, off = (n-1)%4;
        bool selected = i == 0 || i == 3 || i >= size/4-14 || i >= t.commands.back()-9;
        for (auto cmd : t.commands) if (i == cmd || i == cmd+2) selected = true;
        if (!selected) continue;
        for (unsigned k = 0; k < 7; ++k) {
            Rig rig(p);
            auto& m = rig.m;
            auto& e = m.extended[0];
            e.errors = 9;
            if (advertise) m.phys[0][16] = 5;
            auto& f = m.fault(n);
            if (!k) f.refuse = true;
            if (k == 1) f.stopAfter = t.frames[n-1].size()-1;
            if (k == 2) f.loseAfter = 0;
            if (k == 3) f.lateAfter = 1;
            if (k == 4) f.resetAfter = t.frames[n-1].size();
            if (k >= 5) f.releaseAfter = 1;
            if (k == 6) f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Possible};
            auto& w = rig.work;
            MiiResult r{};
#if defined(LAN925X_ENABLE_PHY_EEE_WRITE) && LAN925X_ENABLE_PHY_EEE_WRITE
            if (advertise) r = w.startEeeAdvertisement(P::A,true,deadline,2,1);
            else if (path == Path::Enable) r = w.startEeeEnable(P::A,true,deadline,2,1);
            else
#endif
            if (path == Path::EdpdRead) r = w.startEdpdRead(P::A,deadline,2,1);
            else if (update) r = w.startEdpdUpdate(P::A,2,2,deadline,2,1);
            else if (consume) r = w.startConsumeWakeErrors(P::A,deadline,2,1);
            else r = w.startMmdRead(P::A,status,deadline,2,1);
            r = rig.finish(r);
            const auto& d = r.detail;
            constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                                C::Invalidated,C::CleanupError,C::TransferError};
            const bool wr = t.frames[4*i+1][2] == 0 && t.frames[4*i+1][0] == 2;
            const bool launch = k && off == (wr ? 2u : 1u);
            const bool poll = off == (wr ? 3u : 2u);
            auto progress = [&](std::size_t field, unsigned delay) {
                if (i > field+delay) return Effect::Completed;
                return i > field || (i == field && (launch || poll)) ? Effect::Possible : Effect::None;
            };
            bool pending{}, uncertain{};
            for (std::size_t j = 0; j < t.commands.size(); ++j) {
                const auto effect = progress(t.commands[j],2);
                const auto slot = j + (advertise ? 0u : 1u);
                if (!direct) check(r.mmd && r.mmd->commands[slot] == effect,"MMD command progress");
                if (effect == Effect::Possible) {
                    pending = true;
                    uncertain = direct ? j == 1 : slot == 1 || slot == 3 || slot == 5 || (advertise && slot == 7);
                }
            }
            const auto target = progress(t.commands.back(),2);
            if (n == 4*t.commands.back()+3 && k == 2)
                check(write ? !r.writePolls && !r.writeStatus : !r.readPolls && !r.readStatus,
                      "lost final launch has no poll from a previous command");
            const bool changed = launch || (wr && (poll || (k && off == 1))) || uncertain;
            check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.data &&
                  r.claim == progress(3,0) && r.release == progress(size/4-2,0) &&
                  (write ? r.write : r.read) == target && m.bus.sessions == n - (k ? 0u : 1u) &&
                  flags(d.open,r.claim != Effect::None,pending,launch || poll,changed,k >= 5) &&
                  d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
                  d.attempt.lateReturn() == (k == 3) && w.check().detail.code == C::InvalidRequest,
                  "fault result and obligations");
            if (path == Path::EdpdRead)
                check(d.operation == Operation::EdpdRead && !r.mmd && r.write == Effect::None &&
                      !m.miWrites && m.phys[0][16] == 1,"EDPD read never writes the PHY");
            if (n == 1 && !k) continue;
            check(rig.owner.state() == (k == 4 ? AccessState::Closed : AccessState::Uncertain) &&
                  w.startMmdRead(P::A,status,deadline,2,1).detail.code == C::NotReady &&
                  m.log.size() == n,"no replay");
            if (k >= 5) m.release();
            if (m.busy()) { Session complete{}; m.advanceCsr(complete); }
            m.finishMi();
            const auto at = 4*t.commands.back()+3;
            const bool accepted = n > at || (n == at && k >= 2);
            if (k == 4) check(!e.consumed && !e.advertisement && !m.core[0x517],"reset domain");
            else if (consume) check(e.consumed == unsigned(accepted) && e.errors == (accepted ? 0 : 9),
                                     "actual consume once");
            else if (advertise) check(e.advertisement == (accepted ? 2 : 0),"actual advertisement");
            else if (path == Path::EdpdRead) check(m.miReads == unsigned(accepted) && !m.miWrites &&
                                                   m.phys[0][16] == 1,"actual EDPD read once");
            else if (update) check(m.phys[0][16] == (accepted ? (path == Path::Enable ? 5 : 3) : 1),
                                   "actual EDPD update");
        }
    }
}
#else
static_assert(!hasMmd<Work> && !hasEnable<Work> && !hasAdv<Work>);
#endif
} // namespace

int main() {
    for (auto p : mii_test::parts) {
        rawRefusals(p);
#if defined(LAN925X_ENABLE_PHY_MMD) && LAN925X_ENABLE_PHY_MMD
        for (auto hz : {20000000u,40000000u,80000000u}) observations(p,hz);
        refusals(p);
        edpd(p);
        limits(p);
        interruptions(p);
        faults(p,Path::Observe);
        faults(p,Path::EdpdRead);
        faults(p,Path::Update);
        if (!p.first()) faults(p,Path::Consume);
#if defined(LAN925X_ENABLE_PHY_EEE_WRITE) && LAN925X_ENABLE_PHY_EEE_WRITE
        eee(p);
        if (!p.first()) {
            faults(p,Path::Enable);
            faults(p,Path::Advertise);
        }
#endif
#endif
    }
    return mii_test::failures ? 1 : 0;
}
