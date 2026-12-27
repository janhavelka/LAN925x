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
using Work = Controller::EepromRead;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Work> && !std::is_move_constructible_v<Work>);
unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr,"FAIL: %s\n",message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool direct() const { return map.pdi == 0x82; }
    bool first() const { return map.part == 0x9252; }
    unsigned bytes() const { return first() ? 4u : 8u; }
};
constexpr Part parts[]{{Device::Lan9252,compat52},{Device::Lan9253,compat53},{Device::Lan9254,compat54}};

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
        check(work.start(0,capacity,deadline,2,1).detail.code == C::NotReady && m.log.empty(),"closed");
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success,"startup");
        m.log.clear();
        m.bus.sessions = 0;
        if (p.direct()) m.hooks.observing = [this] { m.bus.advance(1); };
        m.core[0x500] = 1;
        m.core[0x502] |= 1; // ECAT write enable is independent.
        m.core[0x220] = 0x20;
        m.eeprom.resize(2*capacity);
        for (unsigned i = 0; i < p.bytes(); ++i) m.eeprom[2*capacity-p.bytes()+i] = Byte(0xB0+i);
    }

    EepromReadResult finish(EepromReadResult r) {
        for (unsigned i = 0; i < 128 && r.detail.code == C::Pending; ++i) {
            Work other(owner);
            check(!r.data && owner.state() == A::Validating &&
                  other.start(0,64,deadline,2,1).detail.code == C::Busy &&
                  work.start(0,64,deadline,2,1).detail.code == C::Busy,"exclusive pending");
            const auto prior = r.detail.attempts;
            r = work.check();
            check(r.detail.attempts-prior <= 3,"bounded check");
        }
        check(r.detail.code != C::Pending,"bounded operation");
        return r;
    }
    EepromReadResult run(Word word = 0, Word capacity = 64, std::uint16_t limit = 2,
                         std::uint16_t polls = 1) {
        const auto r = work.start(word,capacity,deadline,limit,polls);
        check(r.detail.attempts <= 2,"bounded start");
        return finish(r);
    }
};

// Independent field sequences. The only commanded EEPROM action is 001.
std::vector<Bytes> wire(Part p, Word hz, Word word, unsigned polls) {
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
        for (unsigned i = 0; i < polls; ++i) frames.push_back(read(4));
        if (!data) frames.push_back(read(0));
    };
    auto owner = [&] { csr(1,1); csr(0,1); };
    csr(16,2);
    csr(2,2);
    owner();
    csr(1,1,1);
    owner();
    csr(2,2);
    csr(4,4,word);
    csr(4,4);
    owner();
    csr(2,2);
    csr(2,2,0x100);
    csr(2,2);
    csr(2,2);
    owner();
    csr(8,4);
    if (!p.first()) csr(12,4);
    owner();
    csr(1,1,0);
    csr(1,1);
    return frames;
}

bool flags(const OpenConditions& o, bool claim = false, bool command = false,
           bool csr = false, bool write = false, bool cs = false) {
    return !o.transferNotRetired && !o.fifoEngineActive && !o.bufferPossiblyOpened &&
           o.eepromClaimUnresolved == claim && o.eepromCommandOutstanding == command &&
           o.csrCommandOutstanding == csr && o.writePossiblyCommitted == write && o.busNotReleased == cs;
}

void transcript(Part p, Word capacity, Word hz) {
    Rig rig(p,capacity,hz);
    auto& m = rig.m;
    const auto word = capacity - p.bytes()/2;
    check(rig.run(word+1,capacity).detail.code == C::InvalidRequest && m.log.empty(),"crossing");
    m.busyReads = 1;
    const auto r = rig.run(word,capacity,2,2);
    const auto frames = wire(p,hz,word,2);
    const auto& d = r.detail;
    check(d.operation == Operation::EepromRead && d.code == C::Success && d.attempts == frames.size() &&
          m.bus.sessions == frames.size() && m.log.size() == frames.size() && flags(d.open) &&
          r.generation == m.generation && r.address == 0x501 && (p.direct() ? !r.lastCommand : r.lastCommand == 0x40010501) &&
          r.dlStatus == 1 && r.initialStatus == m.core[0x502] && r.lastStatus == r.initialStatus &&
          r.access == 0 && r.configuration == 1 && r.polls == 2 && r.sawReadBusy,"status and CS bound");
    std::size_t n{}, bytes{};
    for (const auto& frame : frames) {
        if (n >= m.log.size()) break;
        const auto& s = m.log[n++];
        bytes += frame.size();
        check(s.requested == frame && s.miso.size() == frame.size() && s.clocked == frame.size() &&
              s.reported.received == frame.size() && s.released && s.deadline == deadline &&
              s.error == Error::None,"exact MOSI, CS and RX");
    }
    if (p.direct()) check(n == 24 && bytes == 171,"direct EEPROM window cost");
    check(r.data && r.windowBytes == p.bytes() && r.wordAddress == word &&
          d.sent == bytes && d.received == bytes && r.claim == Effect::Completed &&
          r.addressWrite == Effect::Completed && r.command == Effect::Completed &&
          r.release == Effect::Completed && m.eepromReads == 1 && m.core[0x220] == 32 &&
          m.core[0x500] == 1 && !m.core[0x501] && rig.owner.state() == A::Ready,"completed and released");
    if (r.data) for (unsigned i = 0; i < 8; ++i)
        check((*r.data)[i] == (i < p.bytes() ? 0xB0+i : 0u),"final window low byte first");
}

void faults(Part p) {
    const auto frames = wire(p,40000000,0,1);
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
        const auto r = rig.run();
        const auto& d = r.detail;
        constexpr C codes[]{C::TransferError,C::LengthMismatch,C::LengthMismatch,C::Deadline,
                            C::Invalidated,C::CleanupError,C::TransferError};
        const ServiceFault fault(p.direct(),frames,n,k);
        const auto release = frames.size()/(p.direct() ? 1u : 4u)-2;

        const bool claim = fault.effect(4) != Effect::None;
        const bool command = fault.effect(13) != Effect::None && fault.index <= 15;
        check(d.code == codes[k] && d.attempts == n && m.log.size() == n && !r.data &&
              r.claim == fault.effect(4) && r.addressWrite == fault.effect(8) && r.command == fault.effect(13) &&
              r.release == fault.effect(release) && m.bus.sessions == n - (k ? 0u : 1u) &&
              flags(d.open,claim,command,fault.outstanding,fault.uncertainWrite,k >= 5) &&
              d.cleanupError == (k >= 5 ? -6 : 0) && d.nativeError == (k == 6 ? -12 : k ? 0 : -9) &&
              d.attempt.lateReturn() == (k == 3) && rig.work.check().detail.code == C::InvalidRequest,
              "failure and obligations");
        if (n == 1 && !k) {
            check(rig.owner.state() == A::Ready,"first CS refused");
            continue;
        }
        check(rig.owner.state() == (k == 4 ? A::Closed : A::Uncertain) &&
              rig.run().detail.code == C::NotReady && m.log.size() == n,"no replay");
        if (k >= 5) m.release();
        if (m.busy()) {
            Session completion{};
            m.advanceCsr(completion);
        }
        if (k != 4) {
            check(m.core[0x501] == unsigned(fault.committed(4) && !fault.committed(release)),
                  "actual claim and release after delayed completion");
            check(m.eepromReads == unsigned(fault.committed(13)),"possible command accepted once");
            if (fault.index > 1) check(r.initialStatus == m.core[0x502],"initial status survives faults");
        }
        // External recovery, including possible lingering claim or command.
        m.reset();
        // The first post-reset CS rise restores the host interface.
        check(rig.owner.startup(m.bus.nowUs + deadline,{2,1,1}).detail.code == C::Success &&
              m.core[0x501] == 0,"revalidate after isolation and external reset");
    }
}

void refusals(Part p) {
    Rig rig(p);
    auto& m = rig.m;
    unsigned observations{};
    m.hooks.observing = [&] { ++observations; };
    for (Word cap : {0u,63u,1025u,2048u,262145u,0xFFFFFFFFu})
        check(rig.run(0,cap).detail.code == C::InvalidRequest,"invalid capacity or algorithm");
    check(rig.run(0xFFFFFFFF).detail.code == C::InvalidRequest &&
          rig.run(0,64,1).detail.code == C::InvalidRequest &&
          rig.run(0,64,2,0).detail.code == C::InvalidRequest &&
          rig.run(0,64,65535,65535).detail.code == C::InvalidRequest &&
          !observations && m.log.empty(),"silent refusals and wire counter bounds");
    Rig large(p,2048);
    for (Word cap : {64u,1024u,2047u,262145u})
        check(large.run(0,cap).detail.code == C::InvalidRequest && large.m.log.empty(),"two-byte limits");
    Rig loading(p);
    loading.m.eepromBusyReads = 1;
    const auto load = loading.run();
    check(load.detail.code == C::NotReady && load.dlStatus == 0 &&
          load.initialStatus == (0x9000u | loading.m.core[0x502]) && load.lastStatus == load.initialStatus &&
          load.detail.attempts == (p.direct() ? 2u : 8u) && load.claim == Effect::None,"loading status pair survives refusal");
    for (unsigned value : {0u,2u,3u,255u,257u}) {
        Rig foreign(p);
        foreign.m.core[0x500] = Byte(value);
        foreign.m.core[0x501] = Byte(value>>8);
        const auto r = foreign.run();
        check(r.detail.code == (value == 257 ? C::Busy : C::ConfigurationMismatch) &&
              flags(r.detail.open) && r.claim == Effect::None && r.release == Effect::None &&
              foreign.m.core[0x501] == Byte(value>>8),"no release of another claim");
    }
    for (Word mask : {32u,64u,128u,256u,2048u,4096u,8192u,16384u,32768u,0x8100u}) {
        Rig bad(p);
        const Word status = bad.m.core[0x502] ^ mask;
        bad.m.core[0x502] = Byte(status);
        bad.m.core[0x503] = Byte(status>>8);
        const auto r = bad.run();
        check(r.initialStatus == status && r.lastStatus == status && r.detail.attempts == (p.direct() ? 2u : 8u) &&
              r.detail.code != C::Success && flags(r.detail.open) && !r.data &&
              r.claim == Effect::None && !bad.m.eepromReads,"raw preexisting error or busy");
    }
}

void completion(Part p) {
    for (unsigned k = 0; k < 6; ++k) {
        Rig rig(p);
        auto& m = rig.m;
        m.core[0x508] = 0xFF;
        m.ignoreRead = k == 0;
        if (k == 1) m.readDelay = 0;
        if (k == 2) m.readDelay = 3;
        if (k >= 3) m.readError = k == 3 ? 64 : 32;
        m.ignoreRelease = k == 5;
        const auto r = rig.run();
        check(r.detail.code == (k == 5 ? C::CleanupError : C::NotReady) && !r.data &&
              r.initialStatus == m.core[0x502] && r.lastStatus == (m.core[0x502] | (Word{m.core[0x503]}<<8)) &&
              r.sawReadBusy == (k >= 2) && r.polls == (k < 2 ? 1 : 2) &&
              flags(r.detail.open,k == 2 || k == 5,k == 2) && m.eepromReads == unsigned(k != 0) &&
              r.release == (k == 2 ? Effect::None : Effect::Completed),"idle errors, ignored or stuck command");
        for (const auto& s : m.log) check(!s.coreRead || (p.direct() ? s.directAddresses.front() : s.csrAddress) < 0x508,"no stale data");
    }
    Rig denied(p);
    denied.m.ignoreClaim = true;
    const auto no = denied.run();
    check(no.detail.code == C::Invalidated && no.addressWrite == Effect::None &&
          no.release == Effect::None && !denied.m.eepromReads,"verify claim");
    Rig cleanup(p);
    cleanup.m.ignoreRelease = true;
    const auto failed = cleanup.run();
    check(failed.detail.code == C::CleanupError && flags(failed.detail.open,true) &&
          failed.release == Effect::Completed && !failed.data && failed.access == 1,"verify release");
    Rig lost(p);
    lost.m.readError = 32;
    lost.m.fault(p.direct() ? 19 : 75).loseAfter = 0; // Error path skips owner/data and goes straight to release.
    const auto error = lost.run();
    check(error.detail.code == C::LengthMismatch && flags(error.detail.open,true,false,!p.direct(),true) &&
          error.initialStatus == lost.m.core[0x502] && error.lastStatus == (0x2000u | lost.m.core[0x502]) &&
          error.release == Effect::Possible && !error.data,"command error survives lost release");
    Rig address(p);
    address.m.fault(p.direct() ? 10 : 40).corruptReply = 1;
    const auto invalid = address.run();
    check(invalid.detail.code == C::Invalidated && invalid.address == 0x504 &&
          flags(invalid.detail.open,true) && invalid.command == Effect::None,"verify staged word");
    Rig conflict(p);
    conflict.m.fault(p.direct() ? 15 : 60).corruptReply = 0x8400u | conflict.m.core[0x502];
    const auto other = conflict.run();
    check(other.detail.code == C::Invalidated && flags(other.detail.open,true,true) &&
          !other.sawReadBusy && other.release == Effect::None && !other.data,"unexpected active command");
    Rig delayed(p);
    delayed.m.readDelay = 4;
    const auto last = delayed.run(0,64,5);
    check(last.detail.code == C::Success && last.polls == 5 && last.data &&
          last.detail.attempts == (p.direct() ? 27u : p.first() ? 104u : 108u),"completion on final poll");
    for (unsigned after : {20u,40u,64u,72u + (p.first() ? 4u : 8u)}) {
        Rig changed(p);
        auto r = changed.work.start(0,64,deadline,2,1);
        while (r.detail.code == C::Pending && r.detail.attempts < (p.direct() ? after/4 : after)) r = changed.work.check();
        changed.m.core[0x500] = 3;
        r = changed.finish(r);
        check(r.detail.code == C::ConfigurationMismatch && flags(r.detail.open,true) &&
              r.release == Effect::None && !r.data && changed.m.core[0x501] == 1 &&
              changed.m.eepromReads == unsigned(after >= 64),"assignment lost before next access");
    }
}

void pollBudget(Part p) {
    // At 40 MHz the first poll still needs a second poll, the owner
    // checks, DATA, release and readback. Eight or nine reads and one
    // write cost 278 or 338 wire bytes, rounded up to 56 or 68 us.
    for (int extra : {0,1}) {
        Rig rig(p);
        auto r = rig.work.start(0,64,deadline,2,1);
        while (r.detail.code == C::Pending && r.command != Effect::Completed) r = rig.work.check();
        check(r.detail.attempts == 56 && flags(r.detail.open,true,true),"before first poll");
        rig.m.bus.nowUs = deadline - (p.first() ? 56 : 68) - extra;
        r = rig.finish(r);
        if (!extra) {
            check(r.detail.code == C::Deadline && r.detail.attempts == 56 && rig.m.log.size() == 56 &&
                  !r.polls && !r.data && flags(r.detail.open,true,true) &&
                  rig.m.core[0x501] == 1 && rig.m.eepromReads == 1,"reserve both polls after pause");
        } else {
            check(r.detail.code == C::Success && r.polls == 2 && r.data && flags(r.detail.open) &&
                  rig.m.core[0x501] == 0,"minimum remaining poll budget");
        }
    }
}

void lifecycle(Part p) {
    Rig a(p), b(p);
    auto r = a.work.start(0,64,deadline,2,1);
    check(b.run().data.has_value() && a.m.log.size() == 2,"independent controller");
    check(b.run(1,64,65535,1).data.has_value() && b.run(2,64,2,65533).data.has_value() &&
          b.m.eepromReads == 3,"independent large limits and reuse");
    while (r.detail.code == C::Pending && !r.sawReadBusy) r = a.work.check();
    a.m.reset();
    r = a.finish(r);
    check(r.detail.code == C::Invalidated && !r.data && flags(r.detail.open,true,true) &&
          r.release == Effect::None && a.owner.state() == A::Closed,"reset between polls");
    Rig abandoned(p);
    {
        Work work(abandoned.owner);
        auto pending = work.start(0,64,deadline,2,1);
        while (pending.detail.code == C::Pending && pending.claim != Effect::Completed) pending = work.check();
    }
    check(abandoned.owner.state() == A::Uncertain && abandoned.m.core[0x501] == 1 &&
          abandoned.m.log.size() == 20,"destructor cannot release");
    Rig late(p);
    const auto expired = late.work.start(0,64,late.m.bus.nowUs+20,2,1);
    check(expired.detail.code == C::Deadline && late.m.log.empty(),"reserve complete sequence");
    Rig stuck(p);
    stuck.m.stuck = true;
    const auto busy = stuck.run();
    check(busy.detail.code == C::NotReady && flags(busy.detail.open,false,false,true) &&
          busy.detail.attempts == 3,"CSR poll exhaustion");
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (auto capacity : {64u,1024u,2048u,262144u}) transcript(q,capacity,q.rate.hz);
        });
        for (auto capacity : {64u,1024u,2048u,262144u})
            for (auto hz : {10000000u,12000000u}) transcript(p,capacity,hz);
        refusals(p);
        completion(p);
        faults(p);
    }
#endif
    for (auto p : parts) {
        for (auto capacity : {64u,1024u,2048u,262144u})
            for (auto hz : {20000000u,40000000u,80000000u}) transcript(p,capacity,hz);
        refusals(p);
        completion(p);
        pollBudget(p);
        lifecycle(p);
        faults(p);
    }
    return failures ? 1 : 0;
}
