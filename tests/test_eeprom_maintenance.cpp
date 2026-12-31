#include <LAN925x/Controller.h>
#include <type_traits>

template<class T, class = void> struct HasMaintenance : std::false_type {};
template<class T> struct HasMaintenance<T,std::void_t<typename T::EepromMaintenance>> : std::true_type {};

#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
#include <LAN925x/ConfigArea.h>
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
#include "support/ParallelModel.h"
#endif
#include "support/SpiVectors.h"

#include <cstdio>
#include <cstdlib>

namespace {
using namespace lan925x;
using namespace fixture;
using Work = Controller::EepromMaintenance;
using C = OperationCode;
using A = AccessState;
using Effect = CoreEffect;
using Result = EepromMaintenanceResult;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
constexpr std::int64_t deadline = 100000;

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#test); std::abort(); } } while (false)

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool direct() const { return map.pdi == 0x82; }
    bool first() const { return map.part == 0x9252; }
};
constexpr Part parts[]{{Device::Lan9252,compat52},{Device::Lan9253,compat53},{Device::Lan9254,compat54}};

// Synthetic SPI 80h and 82h images, alias 3412h. Only 53/54 have ERRLED.
// CRC-8 over bytes 0..13, initial FFh, polynomial 07h.
std::array<Byte,16> configuration(Part p, bool link) {
    const Byte led = p.first() ? 0 : 0x40;
    const Byte crc = p.rate.pin() ? (link ? 0x7E : 0x20) :
                     p.direct() ? (link ? 0x23 : 0x7D) :
                     link ? (p.first() ? 0x68 : 0xEE) : (p.first() ? 0x36 : 0xB0);
    return {p.map.pdi,Byte(link ? 0x72 : 0),Byte(p.rate.pin()),0x41,0,0,0,0,0x12,0x34,0,
            Byte(led | (link ? 0x80 : 0)),0,0,crc,0};
}

struct Rig {
    ChipModel m;
    ParitySetup setup;
    Controller owner;
    Work work{owner};
    explicit Rig(Part p, Word capacity = 64, Word hz = 0) : m(p.map),
        setup(m,p.rate,testSpi(p.device,p.map,hz),
              {0x5678,0,Byte(capacity <= 1024 ? 1 : 2),p.first() ? std::nullopt : std::optional<Byte>{0}}),
        owner(setup.port,setup.spi,setup.board) {
        m.elapsed = 0;
        if (capacity > 1024) {
            m.core[0x502] |= 128;
            m.core[0xE04] = p.first() ? 4 : 0xE8;
        }
        CHECK(work.startReload(deadline,2,1).detail.code == C::NotReady && m.log.empty());
        CHECK(owner.startup(deadline,{1,1,1}).detail.code == C::Success);
        m.log.clear();
        m.bus.sessions = 0;
        if (p.direct()) m.hooks.observing = [this] { m.bus.advance(1); };
        m.core[0x500] = 1;
        m.core[0x502] |= 1;
        m.core[0x220] = 32;
        m.eeprom.resize(2*capacity,0xA6);
        const auto image = configuration(p,hz != 20000000 && hz != 10000000);
        std::copy(image.begin(),image.end(),m.eeprom.begin());
        m.eeprom[32] = 0x34;
        m.eeprom[33] = 0x12;
    }
    Result start(bool reload = false, std::uint16_t limit = 2, std::uint16_t csr = 1) {
        return reload ? work.startReload(deadline,limit,csr) :
                        work.startWrite(16,64,0x1234,0xCDBA,deadline,limit,csr);
    }
    Result advance(Result r, unsigned until = 10000) {
        for (unsigned i = 0; r.detail.code == C::Pending && r.detail.attempts < until; ++i) {
            CHECK(i < 1000 && owner.state() == A::Validating);
            CHECK(start().detail.code == C::Busy && start(true).detail.code == C::Busy);
            const auto prior = r.detail.attempts;
            r = work.check();
            CHECK(r.detail.attempts-prior <= 3);
        }
        CHECK(until != 10000 || r.detail.code != C::Pending);
        return r;
    }
};

// Independently construct each CSR frame, including the last partial
// window at the end of the image. Every command uses one CSR poll.
std::vector<Bytes> transcript(Part p, Word hz, bool reload, Word word, Word capacity) {
    std::vector<Bytes> frames;
    auto read = [&](Byte lo) {
        if (hz <= 30000000) return Bytes{3,3,lo,0,0,0,Byte(p.first() ? 0 : 255)};
        return p.first() ? Bytes{11,3,lo,0,0,0,0,0} : Bytes{11,3,lo,4,0,0,0,0,0};
    };
    auto csr = [&](Byte lo, Byte width, std::optional<Word> data = {}) {
        if (p.direct()) {
            frames.push_back(directWord(lo == 16 ? 0x110u : 0x500u+lo,width,data));
            return;
        }
        frames.push_back(read(4));
        if (data) frames.push_back({2,3,0,Byte(*data),Byte(*data>>8),Byte(*data>>16),0});
        frames.push_back({2,3,4,lo,Byte(lo == 16 ? 1 : 5),width,Byte(data ? 128 : 192)});
        if (p.direct()) {
            frames.push_back(directWord(lo == 16 ? 0x110u : 0x500u+lo,width,data));
            return;
        }
        frames.push_back(read(4));
        if (!data) frames.push_back(read(0));
    };
    auto owner = [&] { csr(1,1); csr(0,1); };
    auto guard = [&] { owner(); csr(2,2); };
    auto command = [&](Word value) { guard(); csr(2,2,value); csr(2,2); csr(2,2); };
    auto address = [&](Word w) { guard(); csr(4,4,w); csr(4,4); };
    auto sample = [&] {
        const auto first = (std::min)(word,capacity-(p.first() ? 2u : 4u));
        address(first);
        command(256);
        owner();
        csr(word-first < 2 ? 8 : 12,4);
    };
    csr(16,2);
    csr(2,2);
    owner();
    csr(1,1,1);
    if (reload) command(1024);
    else {
        sample();
        address(word);
        guard();
        csr(8,2,0xCDBA);
        csr(8,4);
        command(512);
        sample();
    }
    owner();
    csr(1,1,0);
    csr(1,1);
    return frames;
}

void flags(const OpenConditions& o, bool claim = false, bool command = false,
           bool csr = false, bool write = false, bool cs = false) {
    CHECK(!o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
          !o.miiClaimUnresolved && !o.miiCommandOutstanding);
    CHECK(o.eepromClaimUnresolved == claim && o.eepromCommandOutstanding == command);
    CHECK(o.csrCommandOutstanding == csr && o.writePossiblyCommitted == write && o.busNotReleased == cs);
}

void success(Part p, Word hz, bool reload, Word capacity, Word word) {
    Rig rig(p,capacity,hz);
    auto& m = rig.m;
    if (reload) {
        m.core[0x502] &= 0xFE;
        m.core[0x12] = 0x89;
        m.core[0x13] = 0x67;
        m.core[0x141] = 0x0C;
#if defined(LAN925X_ENABLE_CONFIG_AREA) && LAN925X_ENABLE_CONFIG_AREA
        ConfigImage image{};
        std::copy_n(m.eeprom.begin(),image.size(),image.begin());
        ConfigArea fields{};
        CHECK(decodeConfigArea(p.device,p.map.pdi,image,fields).ok());
#endif
        if ((hz == 20000000 || hz == 10000000)) {
            m.core[0x141] |= 0x72;
            m.core[0x143] = 0x80;
            m.core[0x510] |= 4;
        }
    } else {
        m.eeprom[2*word] = 0x34;
        m.eeprom[2*word+1] = 0x12;
    }
    auto expected = m.eeprom;
    auto r = reload ? rig.start(true) : rig.work.startWrite(word,capacity,0x1234,0xCDBA,deadline,2,1);
    CHECK(r.detail.attempts == (p.direct() ? 1u : 2u));
    r = rig.advance(r);
    const auto& d = r.detail;
    const auto frames = transcript(p,hz,reload,word,capacity);
    CHECK(d.code == C::Success && d.operation == (reload ? Operation::EepromReload : Operation::EepromWrite));
    CHECK(frames.size() == (reload ? 15u : 53u)*(p.direct() ? 1u : 4u) && d.attempts == frames.size());
    if (p.direct()) CHECK(!r.lastCommand);
    CHECK(m.log.size() == frames.size() && m.bus.sessions == frames.size());
    std::size_t bytes{};
    for (std::size_t n = 0; n < frames.size(); ++n) {
        const auto& s = m.log[n];
        const auto size = frames[n].size();
        bytes += size;
        CHECK(s.requested == frames[n] && s.miso.size() == size && s.clocked == size &&
              s.reported.received == size && s.released && s.deadline == deadline && s.error == Error::None);
    }
    CHECK(d.sent == bytes && d.received == bytes && r.claim == Effect::Completed &&
          r.change.launch == Effect::Completed && r.change.polls == 2 && r.change.sawBusy &&
          r.release == Effect::Completed && r.access == 0 && r.configuration == 1 &&
          !m.core[0x501] && m.core[0x500] == 1 && m.core[0x220] == 32);
    flags(d.open);
    CHECK(rig.work.check().detail.code == C::InvalidRequest);
    CHECK(!r.refusal && !r.releaseFailure);
    if (reload) {
        CHECK(m.eepromReloads == 1 && !m.eepromReads && !m.eepromWrites && !r.before && !r.after);
        CHECK(m.core[0x12] == 0x89 && m.core[0x13] == 0x67 && m.core[0x151] == 0x41);
        CHECK(m.core[0x141] == ((hz == 20000000 || hz == 10000000) ? 0x7E : 0x0C));
        CHECK((m.core[0x510] & 4) == ((hz == 20000000 || hz == 10000000) ? 4 : 0));
        CHECK(m.core[0x143] == (((hz == 20000000 || hz == 10000000) ? 0x80 : 0) | (p.first() ? 0 : 0x40)));
        CHECK(rig.owner.state() == A::Closed && rig.start().detail.code == C::NotReady &&
              rig.start(true).detail.code == C::NotReady && m.log.size() == frames.size());
        CHECK(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
              rig.owner.probeHost(deadline,1).detail.code == C::Invalidated && m.log.size() == frames.size());
        // Preserve the electrical route across manual reload. A new
        // generation must also start with reset SPI dummy counts.
        if (p.direct()) CHECK(m.core[0x150] == Byte(p.rate.pin()));
        if (p.rate.configure) {
            m.reset();
            m.waitingForRise = false;
        } else ++m.generation;
        CHECK(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success);
    } else {
        CHECK(r.wordAddress == word && r.before == 0x1234 && r.after == 0xCDBA);
        CHECK(r.preRead.sawBusy && r.verifyRead.sawBusy && r.dataWrite == Effect::Completed);
        CHECK(m.eepromReads == 2 && m.eepromWrites == 1 && !m.eepromReloads && rig.owner.state() == A::Ready);
        expected[2*word] = 0xBA;
        expected[2*word+1] = 0xCD;
    }
    CHECK(expected == m.eeprom);
}

void faults(Part p, bool reload) {
    const auto frames = transcript(p,40000000,reload,16,64);
    const unsigned change = reload ? 8 : 32;
    const unsigned release = reload ? 13 : 51;
    for (unsigned n = 1; n <= frames.size(); ++n) for (unsigned k = 0; k < 7; ++k) {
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
        const auto r = rig.advance(rig.start(reload));
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const ServiceFault fault(p.direct(),frames,n,k);

        auto active = [&](unsigned field) { return fault.effect(field) != Effect::None && fault.index <= field+2; };
        const bool command = active(change) || (!reload && (active(13) || active(43)));
        CHECK(d.code == codes[k] && d.attempts == n && m.log.size() == n && m.bus.sessions == n - (k ? 0u : 1u));
        CHECK(!r.refusal && r.releaseFailure.has_value() == (fault.index >= release-2));
        if (r.releaseFailure) CHECK(*r.releaseFailure == d.code);
        CHECK(r.claim == fault.effect(4) && r.change.launch == fault.effect(change) && r.release == fault.effect(release));
        flags(d.open,fault.effect(4) != Effect::None,command,fault.outstanding,
              fault.uncertainWrite || fault.effect(change) != Effect::None,k >= 5);
        CHECK(d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9));
        CHECK(d.attempt.lateReturn() == (k == 3) && rig.work.check().detail.code == C::InvalidRequest);
        if (n == 1 && !k) {
            CHECK(rig.owner.state() == A::Ready);
            continue;
        }
        CHECK(rig.owner.state() == (k == 4 ? A::Closed : A::Uncertain));
        CHECK(rig.start(reload).detail.code == C::NotReady && m.log.size() == n);
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
        }
        m.finishEeprom();
        if (k != 4) {
            CHECK(m.core[0x501] == unsigned(fault.committed(4) && !fault.committed(release)));
            CHECK(m.eepromWrites == unsigned(!reload && fault.committed(change)));
            CHECK(m.eepromReloads == unsigned(reload && fault.committed(change)));
            CHECK(m.eeprom[32] == (m.eepromWrites ? 0xBA : 0x34) && m.eeprom[33] == (m.eepromWrites ? 0xCD : 0x12));
        }
    }
}

void refusals(Part p) {
    Rig bad(p);
    unsigned observations{};
    bad.m.hooks.observing = [&] { ++observations; };
    for (Word cap : {0u,63u,1025u,2048u,0xFFFFFFFFu})
        CHECK(bad.work.startWrite(0,cap,0,1,deadline,2,1).detail.code == C::InvalidRequest);
    for (Word word : {64u,65536u,0xFFFFFFFFu})
        CHECK(bad.work.startWrite(word,64,0,1,deadline,2,1).detail.code == C::InvalidRequest);
    for (bool reload : {false,true}) {
        CHECK(bad.start(reload,1).detail.code == C::InvalidRequest);
        CHECK(bad.start(reload,2,0).detail.code == C::InvalidRequest);
        CHECK(bad.start(reload,65535,65535).detail.code == C::InvalidRequest);
        for (unsigned k = 0; k < 8; ++k) {
            Rig rig(p);
            auto& m = rig.m;
            if (k == 0) m.core[0x500] = 0;
            if (k == 1) m.core[0x500] = 3;
            if (k == 2) m.core[0x501] = 1;
            if (k == 3) m.core[0x503] = 0x82;
            if (k == 4) m.core[0x503] = 0x20;
            if (k == 5) m.core[0x502] |= 32;
            if (k == 6) m.ignoreClaim = true;
            if (k == 7) m.core[0x502] ^= 64;
            const auto r = rig.advance(rig.start(reload));
            CHECK(r.detail.code != C::Success && !m.eepromReads && !m.eepromWrites && !m.eepromReloads);
            CHECK(r.release == Effect::None && r.change.launch == Effect::None);
            flags(r.detail.open,k == 6);
        }
    }
    CHECK(!observations && bad.m.log.empty());
    for (unsigned k = 0; k < 8; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        if (!k) m.core[0x502] &= 0xFE;
        if (k == 1) m.eeprom[33] = 0;
        if (k == 2) m.ignoreRead = true;
        if (k == 3) m.readDelay = 0;
        if (k == 4) m.fault(p.direct() ? 24 : 96).corruptReply = 17;
        if (k == 5) m.fault(p.direct() ? 29 : 116).corruptReply = 0;
        auto r = rig.advance(rig.start(),p.direct() ? 29 : 116);
        if (k == 6) m.core[0x500] = 3;
        if (k == 7) m.core[0x502] &= 0xFE;
        r = rig.advance(r);
        CHECK(r.detail.code != C::Success && !m.eepromWrites && r.change.launch == Effect::None);
        if (k == 1) CHECK(r.before == 0x34 && r.detail.code == C::ConfigurationMismatch &&
                          r.refusal == C::ConfigurationMismatch && !r.releaseFailure);
        flags(r.detail.open,k >= 4 && k <= 6);
    }
}

void limits(Part p, bool reload) {
    // At 40 MHz one microsecond clocks five bytes. The short paths
    // use 44 reads and 9 writes, or 12 reads and 3 writes.
    const auto minimum = reload ? (p.first() ? 93 : 101) : (p.first() ? 327 : 357);
    for (int extra : {0,1}) {
        Rig rig(p);
        rig.m.bus.nowUs = deadline - minimum - extra;
        const auto r = rig.advance(rig.start(reload));
        CHECK(r.detail.code == (extra ? C::Success : C::Deadline));
        CHECK(rig.m.log.size() == (extra ? (reload ? 60u : 212u) : 0u));
    }
    Rig rig(p);
    const std::uint16_t last = reload ? 7277 : 401;
    CHECK(rig.start(reload,65535,std::uint16_t(last+1)).detail.code == C::InvalidRequest);
    CHECK(rig.m.log.empty());
    CHECK(rig.advance(rig.start(reload,65535,last)).detail.code == C::Success);

    // Both levels of polling reach the last allowed observation.
    Rig slow(p);
    slow.m.busyReads = 2;
    slow.m.readDelay = slow.m.writeDelay = slow.m.reloadDelay = 4;
    const auto done = slow.advance(slow.start(reload,5,3));
    CHECK(done.detail.code == C::Success && done.change.polls == 5);
    CHECK(done.detail.attempts == (reload ? 18u : 62u) * 6);
    CHECK(slow.m.eepromWrites + slow.m.eepromReloads == 1);
    CHECK(reload || (done.preRead.polls == 5 && done.verifyRead.polls == 5 && done.after == 0xCDBA));
    flags(done.detail.open);

    Rig abandoned(p);
    {
        Work local(abandoned.owner);
        auto r = reload ? local.startReload(deadline,2,1) :
                          local.startWrite(16,64,0x1234,0xCDBA,deadline,2,1);
        while (r.detail.code == C::Pending && !r.change.sawBusy) r = local.check();
        CHECK(r.detail.code == C::Pending && r.change.sawBusy);
        flags(r.detail.open,true,true,false,true);
    }
    CHECK(abandoned.owner.state() == A::Uncertain && abandoned.start(reload).detail.code == C::NotReady);
    CHECK(abandoned.m.log.size() == (reload ? 40u : 136u) && abandoned.m.core[0x501] == 1);
    if (reload) CHECK(abandoned.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
                      abandoned.m.log.size() == 40);
}

void reloadGeneration(Part p) {
    for (bool refused : {false,true}) {
        Rig rig(p);
        auto& m = rig.m;
        if (refused) m.fault(p.direct() ? 9 : 35).refuse = true;
        else m.fault(p.direct() ? 9 : 35).loseAfter = 0;
        const auto r = rig.advance(rig.start(true));
        CHECK(r.detail.code == (refused ? C::TransferError : C::LengthMismatch));
        CHECK(r.change.launch == (refused ? Effect::None : Effect::Possible));
        if (!refused) {
            CHECK(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated && m.log.size() == (p.direct() ? 9u : 35u));
            Session completion{};
            m.advanceCsr(completion);
            m.finishEeprom();
            ++m.generation;
        }
        CHECK(m.eepromReloads == unsigned(!refused));
        m.core[0x501] = 0; // Independent owner reconciled the claim.
        CHECK(rig.owner.startup(deadline,{1,1,1}).detail.code == C::Success);
    }
}

void failedRelease(Part p) {
    // Last exchange before cleanup on a wrong old word, a failed verify
    // or an acknowledgement error on WRITE or RELOAD.
    for (unsigned end : {76u,196u,140u,44u}) for (unsigned i = 1; i <= 16; ++i) {
        Rig rig(p);
        auto& m = rig.m;
        const bool reload = end == 44;
        if (end == 76) m.eeprom[33] = 0;
        if (end == 196) m.writeProtected = true;
        if (end == 140) m.writeError = 32;
        if (reload) m.reloadError = 32;
        const auto primary = end == 76 || end == 196 ? C::ConfigurationMismatch : C::NotReady;
        auto r = rig.advance(rig.start(reload),end);
        CHECK(r.detail.code == C::Pending && r.refusal == primary && !r.releaseFailure);
        m.fault(end+i).refuse = true;
        r = rig.advance(r);
        CHECK(r.detail.code == primary && r.refusal == primary && r.releaseFailure == C::TransferError);
        CHECK(r.detail.nativeError == -9 && r.detail.attempts == end+i && m.log.size() == end+i);
        CHECK(m.eepromWrites + m.eepromReloads == unsigned(end != 76));
        CHECK(r.detail.open.eepromClaimUnresolved && !r.detail.open.eepromCommandOutstanding);
        CHECK(rig.work.check().detail.code == C::InvalidRequest && m.log.size() == end+i);
        CHECK(rig.owner.state() == A::Uncertain);
    }
}

void storageTime(Part p) {
    for (unsigned ms : {0u,3u,5u,10u,1000u}) {
        Rig rig(p);
        auto& m = rig.m;
        m.storeUs = ms * 1000;
        m.hooks.observing = [&] { m.bus.advance(1); };
        auto r = rig.start();
        unsigned reads{};
        std::int64_t last{};
        for (unsigned i = 0; r.detail.code == C::Pending; ++i) {
            CHECK(i < 20000);
            const auto prior = r.detail.attempts;
            r = rig.work.check();
            CHECK(r.detail.attempts - prior <= 3 && m.eepromWrites <= 1);
            if (reads != m.eepromReads) {
                if (reads >= 2) CHECK(m.bus.nowUs - last >= 1000);
                reads = m.eepromReads;
                last = m.bus.nowUs;
            }
        }
        CHECK(m.eepromWrites == 1 && !m.eepromReloads && r.before == 0x1234);
        CHECK(r.verifyReadRepeats == reads - 2 && m.eepromClears == reads - 2);
        CHECK(r.release == Effect::Completed && r.access == 0 && !r.releaseFailure);
        if (ms == 1000) {
            CHECK(r.detail.code == C::NotReady && !r.after && r.refusal == C::NotReady);
            CHECK(reads == 17 && rig.owner.state() == A::Uncertain);
            flags(r.detail.open,false,false,false,true);
        } else {
            CHECK(r.detail.code == C::Success && r.after == 0xCDBA && !r.refusal);
            CHECK(r.verifyRead.sawBusy && r.verifyRead.polls == 2 && rig.owner.state() == A::Ready);
            CHECK(ms ? reads > 2 : reads == 2);
            flags(r.detail.open);
        }
    }
}

void repeatFaults(Part p) {
    // At zero model time, the first READ and the WRITE have completed
    // after 140 frames. The verification NACK can miss Busy entirely.
    for (unsigned k = 0; k < 9; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        m.storeUs = 1000;
        auto r = rig.advance(rig.start(),140);
        m.readDelay = 0;
        while (r.detail.code == C::Pending && !m.eepromClears) r = rig.work.check();
        CHECK(r.detail.code == C::Pending && r.verifyRead.polls == 1 && !r.verifyRead.sawBusy);
        CHECK(!r.verifyReadRepeats && r.lastStatus == (0x2000u | m.core[0x502]));
        CHECK(m.eepromClears == 1 && !m.core[0x503] && m.eepromReads == 2);
        const auto frames = m.log.size();
        m.bus.advance(999);
        for (int i = 0; i < 4; ++i) {
            r = rig.work.check();
            CHECK(r.detail.code == C::Pending && m.log.size() == frames);
        }
        m.bus.advance(1);
        m.readDelay = 1;
        if (k == 1) m.bus.nowUs = deadline;
        if (k == 2) ++m.generation;
        if (k == 3) m.core[0x501] = 0;
        if (k == 4) m.core[0x500] = 0;
        if (k == 5) m.core[0x503] = 32; // Error clear did not stick.
        if (k == 6) m.core[0x504] = 18;
        if (k == 7) m.fault(frames + 4*4 + 3).loseAfter = 0; // Repeated READ launch.
        if (k == 8) m.readError = 0x60;
        r = rig.advance(r);
        CHECK(m.eepromWrites == 1 && m.eepromClears == 1 && m.eepromReads <= 3);
        if (k == 0) {
            CHECK(r.detail.code == C::Success && r.after == 0xCDBA && r.verifyReadRepeats == 1);
            CHECK(r.verifyRead.sawBusy && r.verifyRead.polls == 2 && !m.core[0x501]);
            continue;
        }
        CHECK(!r.after && r.detail.open.writePossiblyCommitted);
        if (k == 1 || k == 2) {
            CHECK(m.log.size() == frames && r.detail.open.eepromClaimUnresolved);
            CHECK(r.detail.code == (k == 1 ? C::Deadline : C::Invalidated));
            CHECK(rig.owner.state() == (k == 1 ? A::Uncertain : A::Closed));
        }
        if (k < 7) CHECK(!r.verifyReadRepeats && m.eepromReads == 2 && r.detail.code != C::Success);
        if (k == 7) {
            CHECK(r.detail.code == C::LengthMismatch && r.verifyReadRepeats == 1);
            CHECK(r.verifyRead.launch == Effect::Possible && !r.verifyRead.sawBusy && !r.verifyRead.polls);
            flags(r.detail.open,true,true,true,true);
        }
        if (k == 8) CHECK(r.detail.code == C::NotReady && r.verifyReadRepeats == 1 && !m.core[0x501]);
        CHECK(rig.work.check().detail.code == C::InvalidRequest);
    }

    Rig before(p);
    before.m.readError = 32;
    const auto failed = before.advance(before.start());
    CHECK(failed.detail.code == C::NotReady && !failed.verifyReadRepeats && !before.m.eepromClears);
    CHECK(before.m.eepromReads == 1 && !before.m.eepromWrites);

    Rig exhausted(p);
    exhausted.m.storeUs = 100000;
    exhausted.m.ignoreRelease = true;
    exhausted.m.hooks.observing = [&] { exhausted.m.bus.advance(30); };
    const auto stopped = exhausted.advance(exhausted.start());
    CHECK(stopped.refusal == C::NotReady && stopped.detail.code == C::NotReady);
    CHECK(stopped.releaseFailure == C::CleanupError && stopped.verifyReadRepeats == 15);
    CHECK(exhausted.m.eepromWrites == 1 && exhausted.m.eepromReads == 17);
    flags(stopped.detail.open,true,false,false,true);
}

// The time runs out at any point of the verification. Another READ is
// optional, the checked release is not. Sweep the time left with a memory
// that acknowledges at once, late or never, without and with caller overhead.
void timeLeft(Part p) {
    for (unsigned overhead : {0u,2u}) for (unsigned store : {0u,4000u,1000000u}) {
        bool released{}, verified{};
        for (std::int64_t left = 100; left <= 26000; left += left < 2500 ? 10 : 50) {
            Rig rig(p,64,10000000);
            auto& m = rig.m;
            m.storeUs = store;
            // Stay below the shortest frame, 5.6 us for 80h and 7.2 us for 82h.
            m.elapsed = p.direct() ? 2 : 5;
            m.hooks.observing = [&] { m.bus.advance(overhead + p.direct()); };
            const auto end = m.bus.nowUs + left;
            auto r = rig.work.startWrite(16,64,0x1234,0xCDBA,end,2,1);
            for (unsigned i = 0; r.detail.code == C::Pending; ++i) {
                CHECK(i < 40000);
                const auto frames = m.log.size();
                r = rig.work.check();
                if (m.log.size() == frames) m.bus.advance(1); // Let the wait pass.
                CHECK(m.eepromWrites <= 1 && !m.eepromReloads);
            }
            const auto& o = r.detail.open;
            if (!overhead) CHECK(!r.detail.attempt.deadlineReached && m.bus.nowUs < end);
            CHECK(o.eepromClaimUnresolved || !m.core[0x501]);
            CHECK(m.eepromReads <= 17 && r.verifyReadRepeats <= Work::maxVerifyReadRepeats);
            if (r.detail.code == C::Deadline) {
                CHECK(!released && !r.verifyReadRepeats);
                CHECK(o.writePossiblyCommitted || r.change.launch == Effect::None);
                continue;
            }
            released = true;
            CHECK(r.change.launch == Effect::Completed && m.eepromWrites == 1);
            CHECK(r.release == Effect::Completed && r.access == 0 && !m.core[0x501] && !r.releaseFailure);
            if (r.detail.code == C::Success) {
                verified = true;
                CHECK(r.after == 0xCDBA && !r.refusal && rig.owner.state() == A::Ready);
                flags(o);
            } else {
                CHECK(!verified && store && r.detail.code == C::NotReady && r.refusal == C::NotReady);
                CHECK(!r.after && rig.owner.state() == A::Uncertain);
                flags(o,false,false,false,true);
            }
        }
        CHECK(released && verified == (store != 1000000));
    }

    // One late call at each step before the repeated READ. The release
    // takes at most 26 frames. The declared interval alone needs more than 600 us.
    for (std::int64_t left : {600,3}) for (unsigned late = 0; ; ++late) {
        Rig rig(p,64,10000000);
        auto& m = rig.m;
        m.storeUs = 1000000;
        auto r = rig.start();
        while (r.detail.code == C::Pending && !(r.verifyRead.polls && (*r.lastStatus & 0x2000)))
            r = rig.work.check();
        for (unsigned i = 0; i < late; ++i) {
            m.bus.advance(500);
            r = rig.work.check();
        }
        CHECK(r.detail.code == C::Pending);
        if (r.verifyReadRepeats) {
            CHECK(late >= 10);
            break;
        }
        const auto frames = m.log.size();
        const auto reads = m.eepromReads;
        m.bus.nowUs = deadline - left;
        r = rig.advance(r);
        CHECK(m.eepromWrites == 1 && m.eepromReads == reads && !r.after);
        flags(r.detail.open,left == 3,false,r.detail.open.csrCommandOutstanding,true);
        if (left == 600) {
            CHECK(r.detail.code == C::NotReady && r.refusal == C::NotReady && !r.releaseFailure);
            CHECK(r.release == Effect::Completed && !m.core[0x501] && !r.detail.open.csrCommandOutstanding);
        } else {
            CHECK(r.detail.code == C::Deadline && !r.refusal && r.release == Effect::None);
            CHECK(m.log.size() == frames && m.core[0x501] == 1);
        }
    }
}

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
// Indexed 16-bit host bus with CSR access.
struct HbiRig {
    struct Model : ParallelModel {
        using ParallelModel::ParallelModel;
        ParallelPort port() {
            auto result = ParallelModel::port();
            result.observe = [](void* context) {
                auto& chip = static_cast<ParallelModel*>(context)->chip;
                if (chip.hooks.observing) chip.hooks.observing();
                return SpiObservation{chip.bus.nowUs,chip.generation};
            };
            result.cycleUs = 8; // Every observation can take one more microsecond.
            return result;
        }
    } bus;
    ChipModel& m{bus.chip};
    ParallelBinding binding;
    Controller owner;
    Work work{owner};
    static ParallelProfile declaration(Device device) {
        ParallelProfile result;
        result.device = device;
        result.pdi = 0x8D;
        result.dataBits = 16;
        result.addressing = ParallelAddressing::Indexed;
        return result;
    }
    explicit HbiRig(Part p) : bus(p.map,0x8D), binding(bus.port(),declaration(p.device)),
                              owner(binding,0x1234,{0x5678,0,1}) {
        CHECK(owner.startup(deadline,{4,4,4}).detail.code == C::Success);
        m.core[0x500] = 1;
        m.core[0x502] |= 1;
        m.eeprom.resize(128,0xA6);
        m.eeprom[32] = 0x34;
        m.eeprom[33] = 0x12;
    }
};
#endif

// The wait before a repeated READ causes no traffic. Bound it by its checks
// if the clock stops there, but let a clock with coarse steps finish it.
template<class R>
void stoppedClock(bool writeHold, Part p) {
    constexpr unsigned last = Work::maxStalledChecks;
    static_assert(last == 65535);
    for (unsigned k = 0; k < (writeHold ? 2u : 3u); ++k) {
        R rig(p);
        auto& m = rig.m;
        m.storeUs = 3000;
        const auto begin = m.bus.nowUs;
        std::optional<std::int64_t> stopped;
        unsigned samples{};
        m.hooks.observing = [&] {
            if (k == 2) m.bus.nowUs = begin + samples++ / 60000 * 10000;
            else if (stopped) m.bus.nowUs = *stopped;
            else m.bus.advance(1);
        };
        auto r = rig.work.startWrite(16,64,0x1234,0xCDBA,deadline,2,4);
        auto prior = r.detail.attempts;
        const auto idle = [&](unsigned checks) {
            unsigned n{};
            while (n < checks && r.detail.code == C::Pending && r.detail.attempts == prior) {
                r = rig.work.check();
                ++n;
            }
            return n;
        };
        while (r.detail.code == C::Pending && !(m.eepromClears && r.detail.attempts == prior)) {
            prior = r.detail.attempts;
            r = rig.work.check();
        }
        CHECK(r.detail.code == C::Pending && r.change.launch == Effect::Completed && m.eepromWrites == 1);
        if (k < 2) {
            stopped = m.bus.nowUs;
            CHECK(idle(last - 1) == last - 1 && r.detail.attempts == prior && !r.refusal);
            if (k == 1) {
                // One microsecond of progress starts the count again.
                ++*stopped;
                CHECK(idle(last) == last && r.detail.attempts == prior && !r.refusal);
                stopped.reset();
            } else {
                CHECK(idle(2) == 1 && r.detail.code == C::Pending && r.refusal == C::NotReady);
            }
        }
        for (unsigned i = 0; r.detail.code == C::Pending; ++i) {
            CHECK(i < 200000);
            r = rig.work.check();
        }
        CHECK(m.eepromWrites == 1 && !m.eepromReloads && m.eepromClears == m.eepromReads - 1 - unsigned(k != 0));
        CHECK(r.change.launch == Effect::Completed && !m.core[0x501]);
        if (k) {
            CHECK(r.detail.code == C::Success && r.after == 0xCDBA && r.verifyReadRepeats == m.eepromReads - 2);
            CHECK(!r.refusal && (k == 1 || r.verifyReadRepeats == 1) && rig.owner.state() == A::Ready);
            flags(r.detail.open);
            continue;
        }
        CHECK(r.detail.code == C::NotReady && r.refusal == C::NotReady && !r.after && !r.verifyReadRepeats);
        CHECK(m.eepromReads == 2 && rig.owner.state() == A::Uncertain);
        // On 82h only a running clock can confirm the hold after the last write.
        CHECK(r.release == (writeHold ? Effect::Possible : Effect::Completed));
        CHECK(r.releaseFailure.has_value() == writeHold);
        flags(r.detail.open,writeHold,false,false,true);
    }
}

void completion(Part p) {
    for (bool reload : {false,true}) for (unsigned k = 0; k < 6; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        if (!k) (reload ? m.ignoreReload : m.ignoreWrite) = true;
        if (k == 1) (reload ? m.reloadDelay : m.writeDelay) = 0;
        if (k == 2) (reload ? m.reloadDelay : m.writeDelay) = 2;
        if (k == 3) (reload ? m.reloadError : m.writeError) = 32;
        if (k == 4) m.ignoreRelease = true;
        if (k == 5) m.fault(reload ? 40 : 136).corruptReply = 0x8300u | m.core[0x502];
        const auto r = rig.advance(rig.start(reload));
        CHECK(r.detail.code == (k == 4 ? C::CleanupError : k == 5 ? C::Invalidated : C::NotReady));
        if (k == 4) CHECK(r.releaseFailure == C::CleanupError && !r.refusal);
        CHECK(r.change.launch == Effect::Completed && m.eepromWrites + m.eepromReloads == unsigned(k != 0));
        flags(r.detail.open,k == 2 || k >= 4,k == 2 || k == 5,false,true);
        if (k == 3) CHECK(r.lastStatus == (0x2000u | m.core[0x502]));
        CHECK(rig.start(reload).detail.code == C::NotReady);
    }
    Rig protectedWord(p);
    protectedWord.m.writeProtected = true;
    const auto failed = protectedWord.advance(protectedWord.start());
    CHECK(failed.detail.code == C::ConfigurationMismatch && failed.after == 0x1234);
    flags(failed.detail.open,false,false,false,true);

    // The staged DATA still matches. Neither an ignored verification
    // READ nor a missed busy interval may turn that into success.
    for (bool ignored : {false,true}) {
        Rig rig(p);
        auto r = rig.advance(rig.start(),140);
        rig.m.ignoreRead = ignored;
        rig.m.readDelay = 0;
        r = rig.advance(r);
        CHECK(r.detail.code == C::NotReady && !r.after && rig.m.eepromWrites == 1);
        CHECK(!rig.m.core[0x501] && rig.m.core[0x508] == 0xBA && rig.m.core[0x509] == 0xCD);
        flags(r.detail.open,false,false,false,true);
    }

    Rig a(p), b(p);
    auto r = a.advance(a.start(),128);
    CHECK(b.advance(b.start(true)).detail.code == C::Success && a.m.log.size() == 128);
    a.m.core[0x502] &= 0xFE; // ECAT SOF after the final enable check.
    r = a.advance(r);
    CHECK(r.detail.code == C::NotReady && r.lastStatus == (0x4000u | a.m.core[0x502]) && !a.m.eepromWrites);

    Rig delayed(p);
    auto pending = delayed.advance(delayed.start(),136);
    CHECK(pending.change.sawBusy && delayed.m.eeprom[32] == 0x34);
    delayed.m.bus.nowUs = deadline;
    pending = delayed.advance(pending);
    CHECK(pending.detail.code == C::Deadline && delayed.m.log.size() == 136);
    flags(pending.detail.open,true,true,false,true);
    delayed.m.finishEeprom();
    CHECK(delayed.m.eeprom[32] == 0xBA && delayed.m.eeprom[33] == 0xCD);
    CHECK(delayed.start().detail.code == C::NotReady && delayed.m.eepromWrites == 1);
    delayed.m.reset();
    CHECK(delayed.owner.startup(2*deadline,{2,1,1}).detail.code == C::Success);
    delayed.m.core[0x500] = 1;
    delayed.m.core[0x502] |= 1;
    const auto fresh = delayed.advance(delayed.work.startWrite(16,64,0x1234,0xCDBA,2*deadline,2,1));
    CHECK(fresh.detail.code == C::ConfigurationMismatch && fresh.before == 0xCDBA && delayed.m.eepromWrites == 1);
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            success(q,q.rate.hz,true,64,0);
            success(q,q.rate.hz,false,64,59);
            success(q,q.rate.hz,false,2048,2046);
        });
        for (auto hz : {10000000u,12000000u}) {
            success(p,hz,true,64,0);
            for (auto capacity : {64u,1024u,2048u,262144u})
                for (auto delta : {1u,2u,3u,4u,5u}) success(p,hz,false,capacity,capacity-delta);
        }
        storageTime(p);
        timeLeft(p);
        stoppedClock<Rig>(true,p);
        refusals(p);
        reloadGeneration(p);
        faults(p,false);
        faults(p,true);
    }
#endif
    for (auto p : parts) {
        for (auto hz : {20000000u,40000000u,80000000u}) {
            success(p,hz,true,64,0);
            for (auto capacity : {64u,1024u,2048u,262144u})
                for (auto delta : {1u,2u,3u,4u,5u}) success(p,hz,false,capacity,capacity-delta);
        }
        storageTime(p);
        timeLeft(p);
        stoppedClock<Rig>(false,p);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
        stoppedClock<HbiRig>(false,p);
#endif
        refusals(p);
        limits(p,false);
        repeatFaults(p);
        limits(p,true);
        reloadGeneration(p);
        failedRelease(p);
        completion(p);
        faults(p,false);
        faults(p,true);
    }
}
#else
static_assert(!HasMaintenance<lan925x::Controller>::value);
int main() {}
#endif
