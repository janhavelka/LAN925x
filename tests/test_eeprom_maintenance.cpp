#include <LAN925x/Controller.h>
#include <type_traits>

template<class T, class = void> struct HasMaintenance : std::false_type {};
template<class T> struct HasMaintenance<T,std::void_t<typename T::EepromMaintenance>> : std::true_type {};

#if defined(LAN925X_ENABLE_EEPROM_WRITE) && LAN925X_ENABLE_EEPROM_WRITE
#include <LAN925x/ConfigArea.h>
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
    const std::uint16_t last = reload ? 7277 : 2423;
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
        refusals(p);
        limits(p,false);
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
