#include <LAN925x/Controller.h>
#include "support/ChipModel.h"

#include <cstdio>
#include <limits>

namespace {
using namespace fixture;
using namespace lan925x;
using Read = Controller::FifoRead;
using C = OperationCode;
using P = OperationPhase;
using E = CoreEffect;
constexpr auto input = SmDirection::PdiRead;
constexpr std::int64_t deadline = 100000;
constexpr Byte guard = 0xA7;
unsigned failures{};
void check(bool pass, const char* message) {
    if (!pass && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    bool modern() const { return map.part != 0x9252; }
};

struct Rig {
    ChipModel chip;
    Controller owner;
    explicit Rig(Part p, Word hz, std::size_t cap = 64) : chip(p.map),
        owner(chip.port(cap), {p.device, SpiPdi::Compatibility, 0x1234, 3, hz, 80000000, true},
              p.modern() ? StartupBoard{0x5678,0,1,0} : StartupBoard{0x5678,0,1}) {
        chip.elapsed = 0;
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
    }
};

// Fixed address, zero dummy on READ, one on FASTREAD. No production helpers.
Bytes frame(Part p, Word hz, bool status, std::size_t bytes) {
    const bool fast = hz > 30000000;
    Bytes tx{Byte(fast ? 11 : 3), Byte(status ? 3 : 0), Byte(status ? 12 : 0)};
    if (fast && p.modern()) tx.push_back(static_cast<Byte>(bytes));
    if (fast) tx.push_back(0);
    tx.resize(tx.size() + bytes);
    if (!fast && p.modern()) tx.back() = 255;
    return tx;
}

bool flags(const OpenConditions& o, bool engine, bool buffer, bool write = false, bool bus = false) {
    return o.fifoEngineActive == engine && o.bufferPossiblyOpened == buffer &&
           o.writePossiblyCommitted == write && o.busNotReleased == bus &&
           !o.csrCommandOutstanding && !o.transferNotRetired;
}

void scratch(Part p, Word hz, std::size_t address, std::size_t length, std::size_t cap = 64,
             FifoWindow range = FifoWindow::Lower) {
    Rig rig(p,hz,cap);
    auto& chip = rig.chip;
    auto& fifo = chip.reader;
    chip.ram.fill(0x55);
    Bytes expected(length+8,guard), output(length+8,guard);
    for (std::size_t i = 0; i < length; ++i) {
        const auto value = static_cast<Byte>(i * 13 + (i / 256) * 31 + 1);
        expected[4+i] = chip.ram[address-0x1000+i] = value;
    }
    const auto before = chip.ram;
    const auto status = frame(p,hz,true,4);
    std::vector<Bytes> wire{status,
        {2,3,8,Byte(address),Byte(address >> 8),Byte(length),Byte(length >> 8)}, {2,3,12,0,0,0,128}};
    fifo.stall = true;
    Read work(rig.owner);
    auto r = work.startScratch({address,length,input,range},
                               {address,length,{output.data()+4,nullptr,length}},deadline,2);
    check(r.detail.phase == P::FifoLaunch && r.detail.code == C::Pending &&
          chip.bus.sessions == 3 && !r.spanValid() && flags(r.detail.open,true,false), "scratch launch");
    // Walk aligned addresses, ignoring poison before and after the requested bytes.
    std::size_t cursor = address - address % 4;
    std::size_t valid = 0, words = 0, grants = 0;
    while (cursor < address + length && r.detail.code == C::Pending) {
        if (fifo.words.empty()) {
            wire.push_back(status);
            r = work.check();
            check(r.detail.code == C::Pending && r.detail.phase == P::FifoCredits &&
                  r.lastCommand == 0x80000000u && chip.bus.sessions == wire.size() &&
                  !r.spanValid() && r.hostBytes == valid, "zero credit has no pop");
            constexpr unsigned supply[]{16,1,7,3,12,2};
            fixture::Session step{};
            fifo.stall = false;
            chip.advanceFifo(false,step,supply[grants++ % 6]);
            fifo.stall = true;
        }
        const auto offered = fifo.words.size();
        if (!offered) { check(false,"missing modeled grant"); return; }
        std::size_t take = offered;
        while (frame(p,hz,false,4*take).size() > cap) --take;
        wire.push_back(status);
        wire.push_back(frame(p,hz,false,4*take));
        r = work.check();
        if (chip.log.size() != wire.size()) { check(false,"one fresh poll then one burst"); return; }
        const auto& data = chip.log.back();
        check(r.detail.code == C::Pending && r.detail.phase == P::FifoData &&
              r.lastCommand == (0x80000001u | (offered << 8)) && !r.spanValid() && !r.next &&
              r.coreBytes == fifo.coreBytes && flags(r.detail.open,true,false), "fresh count, pending drain");
        for (std::size_t i = 0; i < 4*take; ++i, ++cursor) {
            const bool inside = cursor >= address && cursor < address + length;
            const auto lane = inside ? before[cursor-0x1000] : Byte{0xDE};
            check(data.miso.at(status.size()-4+i) == lane, "physical lane or poison");
            if (inside) ++valid;
        }
        words += take;
        check(r.hostWords == words && r.hostBytes == valid && fifo.hostWords == words &&
              r.detail.attempts == wire.size(), "logical and physical progress");
    }
    fifo.stall = false;
    wire.push_back(status);
    r = work.check();
    check(r.spanValid() && !r.imageValid() && !r.next && r.lastCommand == 0 &&
          r.detail.phase == P::FifoComplete && r.address == address && r.length == length &&
          r.hostBytes == length && r.coreBytes == length && r.possibleBytes == length &&
          flags(r.detail.open,false,false) && r.opened == E::None && r.closed == E::None &&
          output == expected && chip.ram == before && !fifo.busy && !fifo.remaining &&
          fifo.words.empty() && fifo.address == address+length, "final idle, suffix and guards");
    check(chip.log.size() == wire.size() && chip.bus.sessions == wire.size() &&
          r.detail.attempts == wire.size() && wire.size() <= 3 + words + (words+1)*2, "CS ceiling");
    std::size_t total = 0;
    for (std::size_t i = 0; i < wire.size(); ++i) {
        const auto& s = chip.log.at(i);
        const auto n = wire[i].size();
        total += n;
        check(s.requested == wire[i] && n <= cap && s.miso.size() == n && s.clocked == n &&
              s.reported.sent == n && s.reported.received == n && s.released &&
              s.error == Error::None && s.deadline == deadline && s.staged == (i == 1) &&
              s.launched == (i == 2), "exact MOSI, RX and CS");
    }
    check(r.detail.sent == total && r.detail.received == total, "wire totals");
}

FifoResult finish(Read& work, FifoResult r) {
    for (unsigned i = 0; i < 32 && r.detail.code == C::Pending; ++i) {
        check(!r.spanValid() && !r.imageValid() && !r.next, "no early publication");
        r = work.check();
    }
    return r;
}

void mapped(Part p) {
    Rig rig(p,40000000), peer(p,40000000);
    auto& owner = rig.owner;
    const ManagerSpan sm{0,input,SmMode::Mailbox,0x1001,112};
    const ImageWindow window(*owner.bindMapping(sm),sm);
    Bytes out(112);
    const RamBuffer buf{out.data(),nullptr,112};
    for (unsigned i = 1; i <= 112; ++i) rig.chip.ram[i] = static_cast<Byte>(i);
    Read work(owner);
    auto r = finish(work,work.startImage(window,buf,deadline,1));
    check(r.imageValid() && r.spanValid() && r.next && r.next->closed() == E::Completed &&
          r.hostBytes == out.size() && r.hostWords == 29 && flags(r.detail.open,false,false) &&
          std::equal(out.begin(),out.end(),rig.chip.ram.begin()+1), "complete single image");
    if (!r.next) return;
    r = finish(work,work.startSpan(*r.next,{0x1001,6,buf},deadline,1));
    check(r.spanValid() && !r.imageValid() && r.next && r.next->opened() == E::Completed &&
          r.next->closed() == E::None && flags(r.detail.open,false,true), "header only");
    if (!r.next) return;
    const auto count = rig.chip.log.size();
    check(work.startSpan(*r.next,{0x1006,5,buf},deadline,1).detail.code == C::InvalidRequest &&
          rig.chip.log.size() == count, "cannot overlap header");
    r = finish(work,work.startSpan(*r.next,{0x1007,63,buf},deadline,1));
    check(r.spanValid() && !r.imageValid() && r.next && r.opened == E::None &&
          flags(r.detail.open,false,true) && out[0] == 7 && out[62] == 69, "middle span");
    if (!r.next) return;
    r = finish(work,work.startSpan(*r.next,{0x1070,1,buf},deadline,1));
    check(r.spanValid() && !r.imageValid() && r.next && r.next->closed() == E::Completed &&
          flags(r.detail.open,false,false) && out[0] == 112, "gapped final byte alone");
    owner.revokeMappings();
    const auto after = rig.chip.log.size();
    check(work.startImage(window,buf,deadline,1).detail.code == C::InvalidRequest &&
          Read(peer.owner).startImage(window,buf,deadline,1).detail.code == C::InvalidRequest &&
          rig.chip.log.size() == after && peer.chip.log.empty(), "foreign or revoked token");
}

void failuresAtWire(Part p, Word hz) {
    // All cutoffs of a maximum first burst have the same failed RX report.
    const std::size_t header = hz <= 30000000 ? 3 : p.modern() ? 5 : 4;
    const auto payload = (64-header)/4*4;
    for (std::size_t cut = 0; cut <= header+payload; ++cut) {
        Rig rig(p,hz);
        auto& chip = rig.chip;
        const ManagerSpan sm{2,input,SmMode::Buffered,0x1131,112};
        const ImageWindow window(*rig.owner.bindMapping(sm),sm);
        Bytes out(114,guard);
        const RamBuffer buf{out.data()+1,nullptr,112};
        auto& f = chip.fault(5);
        f.stopAfter = cut;
        f.report = SpiTransfer{0,0,-12,0,ClockActivity::Unknown};
        Read work(rig.owner);
        auto r = finish(work,work.startImage(window,buf,deadline,1));
        const auto popped = cut > header ? (cut-header+3)/4 : 0;
        check(chip.reader.hostWords == popped && chip.reader.coreBytes ==
              (std::min<std::size_t>)(112,63 + 4*popped) && chip.log.size() == 5 &&
              chip.bus.sessions == 5 && chip.log.back().clocked == cut, "pop at shift independent of RX");
        check(r.detail.code == C::TransferError && r.detail.phase == P::FifoData &&
              r.detail.attempt.requested == header+payload && r.detail.attempt.received == 0 &&
              r.detail.nativeError == -12 && flags(r.detail.open,true,true) &&
              !r.spanValid() && !r.imageValid() && !r.next && r.hostBytes == 0 && !r.hostWords &&
              r.coreBytes == 63 && r.possibleBytes == 112 && r.opened == E::Completed &&
              r.closed == E::Possible && out == Bytes(114,guard), "possible refill and lost burst");
        check(work.check().detail.code == C::InvalidRequest &&
              work.startImage(window,buf,deadline,1).detail.code == C::NotReady &&
              rig.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
              chip.bus.sessions == 5, "no automatic replay or startup bypass");
    }
}

void readyLostAfterGrant(Part p, Word hz) {
    Rig rig(p,hz);
    auto& chip = rig.chip;
    Bytes out(66,guard);
    Read work(rig.owner);
    auto r = work.startScratch({0x1001,64,input},{0x1001,64,{out.data()+1,nullptr,64}},deadline,1);
    const auto queued = chip.reader.words;
    chip.hooks.selected = [&] {
        if (chip.bus.sessions == 5) chip.readyLowReads = 1;
    };
    r = work.check();
    chip.hooks.selected = {};
    check(chip.bus.sessions == 5 && chip.log.back().error == Error::NotReady &&
          queued.size() == 16 && chip.reader.words == queued && !chip.reader.hostWords &&
          chip.reader.coreBytes == 63, "READY low forbids FIFO access even after a grant");
    check(r.lastCommand == 0x80001001u && r.detail.phase == P::FifoData &&
          r.detail.code == C::TransferError && flags(r.detail.open,true,false) &&
          !r.spanValid() && !r.hostBytes && out == Bytes(66,guard) &&
          rig.owner.state() == AccessState::Uncertain, "model refusal leaves the read unresolved");
}

void lostAfterPrefix(Part p) {
    Rig rig(p,40000000);
    auto& chip = rig.chip;
    const ManagerSpan sm{2,input,SmMode::Buffered,0x1103,400};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    Bytes out(402,guard);
    // Five FASTREAD bursts succeeded. Two more words start shifting, but
    // the adapter reports no progress on this burst. Allow for a full refill.
    const std::size_t prefix = p.modern() ? 277 : 297;
    auto& f = chip.fault(15);
    f.stopAfter = (p.modern() ? 5u : 4u) + 5;
    f.report = SpiTransfer{0,0,-12,0,ClockActivity::Unknown};
    Read work(rig.owner);
    const auto r = finish(work,work.startImage(window,{out.data()+1,nullptr,400},deadline,1));
    check(chip.bus.sessions == 15 && chip.reader.hostWords == r.hostWords + 2 &&
          chip.reader.coreBytes == prefix + 72 && r.hostBytes == prefix &&
          r.coreBytes == prefix + 64 && r.possibleBytes == (p.modern() ? 397u : 400u) &&
          r.opened == E::Completed && r.closed == (p.modern() ? E::None : E::Possible),
          "lost sixth burst bounds the last manager access");
    Bytes expected(402,guard);
    std::fill_n(expected.begin()+1,prefix,4);
    check(r.detail.code == C::TransferError && r.detail.phase == P::FifoData &&
          flags(r.detail.open,true,true) && !r.spanValid() && !r.imageValid() &&
          !r.next && out == expected, "confirmed prefix beyond 255 stays unusable");
}

enum class FaultAt { Refusal, Launch, Credits, Short, Late, Reset, Release, Last, Complete, Stuck };
void recover(Part p, FaultAt fault) {
    Rig rig(p,40000000), peer(p,40000000);
    auto& chip = rig.chip;
    const ManagerSpan sm{2,input,SmMode::Buffered,0x1130,112};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    Bytes out(114,guard);
    const RamBuffer buf{out.data()+1,nullptr,112};
    std::size_t attempts = 5;
    auto code = C::LengthMismatch;
    auto phase = P::FifoData;
    switch (fault) {
    case FaultAt::Refusal:
        attempts = 1; phase = P::FifoIdle; chip.fault(1).refuse = true; code = C::TransferError; break;
    case FaultAt::Launch:
        attempts = 3; phase = P::FifoLaunch; chip.fault(3).loseAfter = 0; break;
    case FaultAt::Credits:
        attempts = 4; phase = P::FifoCredits; chip.fault(4).loseAfter = 0; break;
    case FaultAt::Short: chip.fault(5).stopAfter = 10; break;
    case FaultAt::Late: chip.fault(5).lateAfter = 10; code = C::Deadline; break;
    // Reset cuts the frame short. LengthMismatch wins, generationChanged survives.
    case FaultAt::Reset: chip.fault(5).resetAfter = 10; break;
    case FaultAt::Release: chip.fault(5).releaseAfter = 10; code = C::CleanupError; break;
    case FaultAt::Last: attempts = 7; chip.fault(7).loseAfter = 0; break;
    case FaultAt::Complete:
        attempts = 8; phase = P::FifoComplete; chip.fault(8).loseAfter = 0; break;
    case FaultAt::Stuck:
        attempts = 10; phase = P::FifoComplete; chip.reader.holdCompletion = true; code = C::NotReady; break;
    }
    Read work(rig.owner);
    auto r = finish(work,work.startImage(window,buf,deadline,3));
    const auto& d = r.detail;
    const bool refused = fault == FaultAt::Refusal;
    const bool release = fault == FaultAt::Release;
    const auto copied = attempts >= 8 ? 112u : attempts == 7 ? (p.modern() ? 56u : 60u) : 0u;
    check(d.code == code && d.phase == phase && d.operation == Operation::PramRead &&
          d.attempts == attempts && chip.log.size() == attempts && chip.bus.sessions == attempts-refused &&
          flags(d.open,!refused,!refused,fault == FaultAt::Launch,release) &&
          d.attempt.generationChanged == (fault == FaultAt::Reset) &&
          d.attempt.lengthMismatch == (code == C::LengthMismatch || refused) &&
          d.attempt.lateReturn() == (fault == FaultAt::Late) && d.cleanupError == (release ? -6 : 0) &&
          !r.spanValid() && !r.imageValid() && !r.next && r.hostBytes == copied &&
          peer.owner.state() == AccessState::Ready && peer.chip.log.empty(), "failure and obligations");
    for (std::size_t i = 0; i < out.size(); ++i)
        check(out[i] == (i && i <= copied ? 4 : guard), "only confirmed bursts staged");
    if (refused) {
        check(rig.owner.state() == AccessState::Ready && r.opened == E::None, "silent refusal");
        return;
    }
    check(r.opened == (attempts <= 4 ? E::Possible : E::Completed) &&
          r.closed == (attempts <= 4 ? E::None : attempts == 5 ? E::Possible : E::Completed) &&
          work.startImage(window,buf,deadline,1).detail.code == C::NotReady &&
          chip.log.size() == attempts, "retain notification and inhibit reads");
    if (release) chip.release();
    Controller::FifoAbort abort(rig.owner);
    if (fault == FaultAt::Reset) {
        check(abort.start(deadline,1).detail.code == C::Invalidated &&
              chip.log.size() == attempts, "no abort across generation");
        return;
    }
    chip.bus.advance(1);
    check(abort.start(deadline*2,1).detail.code == C::Pending, "explicit recovery only");
    const auto done = abort.check();
    check(done.detail.code == C::Success && flags(done.detail.open,false,true,fault == FaultAt::Launch) &&
          chip.log.size() == attempts+2 && !chip.reader.busy &&
          work.startImage(window,buf,deadline*2,1).detail.code == C::NotReady, "abort clears only engine");
    check(rig.owner.startup(deadline*2,{1,1,1}).detail.code == C::Success &&
          work.startImage(window,buf,deadline*2,1).detail.code == C::InvalidRequest,
          "new startup invalidates the old mapping");
}

void limits(Part p) {
    Rig rig(p,20000000);
    auto& chip = rig.chip;
    Bytes bytes(112,guard);
    Read work(rig.owner);
    constexpr ScratchWindow region{0x1000,112,input};
    const RamBuffer b{bytes.data(),nullptr,112};
    const RamSpan span{0x1000,112,b};
    constexpr auto big = (std::numeric_limits<std::size_t>::max)();
    for (auto bad : {RamSpan{0x1000,0,b},RamSpan{0x1001,112,b},RamSpan{big,4,b},
                     RamSpan{0x1000,big,b},RamSpan{0x1000,112,{bytes.data(),nullptr,111}},
                     RamSpan{0x1000,112,{nullptr,bytes.data(),112}}})
        check(work.startScratch(region,bad,deadline,1).detail.code == C::InvalidRequest, "invalid span");
    check(work.startScratch({0x1000,112,SmDirection::PdiWrite},
                            {0x1000,112,{nullptr,bytes.data(),112}},deadline,1).detail.code ==
          C::InvalidRequest && work.startScratch(region,span,deadline,0).detail.code == C::InvalidRequest &&
          chip.log.empty(), "read cannot write or accept zero polls");
    // 21 setup + 14 grants + 63 + 55 data + 7 completion = 160 bytes, 64 us.
    const auto now = chip.bus.nowUs;
    check(work.startScratch(region,span,now+64,1).detail.code == C::Deadline &&
          chip.log.empty(), "minimum aggregate exclusive deadline");
    auto r = finish(work,work.startScratch(region,span,now+65,1));
    check(r.spanValid() && r.detail.sent == 160 && r.detail.attempts == 8 &&
          chip.bus.nowUs == now, "tight burst budget with frozen clock");
    chip.log.clear();
    chip.bus.sessions = 0;
    chip.reader.stall = true;
    r = work.startScratch(region,span,now+65,2);
    fixture::Session step{};
    chip.reader.stall = false;
    chip.advanceFifo(false,step,1);
    chip.reader.stall = true;
    r = work.check();
    check(r.detail.code == C::Deadline && r.detail.phase == P::FifoData &&
          !r.detail.attempt.requested && !r.spanValid() && chip.bus.sessions == 4 &&
          !chip.reader.hostWords && flags(r.detail.open,true,false), "short grant adds a future burst");
}

void revoke(Part p) {
    Rig rig(p,40000000);
    auto& chip = rig.chip;
    Bytes bytes(112,guard);
    Read work(rig.owner);
    const ManagerSpan sm{2,input,SmMode::Buffered,0x1130,112};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    const RamBuffer b{bytes.data(),nullptr,112};
    chip.hooks.observing = [&] {
        check(work.check().detail.code == C::Busy &&
              work.startImage(window,b,deadline,1).detail.code == C::Busy, "no reentry");
    };
    auto r = work.startImage(window,b,deadline,1);
    r = work.check();
    rig.owner.revokeMappings();
    r = work.check();
    chip.hooks.observing = {};
    check(r.detail.code == C::Invalidated && chip.log.size() == 5 && !r.next &&
          !r.spanValid() && r.hostBytes == (p.modern() ? 56u : 60u) &&
          flags(r.detail.open,true,true), "remap between bursts");
}

void publication(Part p, bool abandon) {
    Rig rig(p,40000000);
    auto& chip = rig.chip;
    Bytes bytes(112,guard);
    const ManagerSpan sm{2,input,SmMode::Buffered,0x1130,112};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    {
        Read work(rig.owner);
        auto r = work.startImage(window,{bytes.data(),nullptr,112},deadline,1);
        r = work.check();
        r = work.check();
        check(r.detail.code == C::Pending && r.hostBytes == 112 && !r.next &&
              !r.spanValid() && !r.imageValid() && !chip.reader.busy &&
              chip.bus.sessions == 7, "all bytes staged before final poll");
        if (!abandon) {
            unsigned samples = 0;
            chip.hooks.observing = [&] {
                if (chip.bus.sessions == 8 && ++samples == 2) rig.owner.revokeMappings();
            };
            r = work.check();
            chip.hooks.observing = {};
            check(samples == 2 && r.lastCommand == 0 && r.detail.phase == P::FifoComplete &&
                  r.detail.code == C::Invalidated && r.hostBytes == 112 && !r.spanValid() &&
                  !r.imageValid() && !r.next && flags(r.detail.open,true,true),
                  "publication can fail even after verified idle");
        }
    }
    const auto count = abandon ? 7u : 8u;
    check(rig.owner.state() == AccessState::Uncertain &&
          rig.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
          chip.log.size() == count, "cannot reuse after abandonment or failed publication");
    Controller::FifoAbort abort(rig.owner);
    check(abort.start(deadline,1).detail.code == C::Pending &&
          abort.check().detail.code == C::Success && chip.log.size() == count+2,
          "bounded recovery after drain");
}
} // namespace

int main() {
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        for (auto hz : {20000000u,30000000u,30000001u,40000000u,80000000u}) {
            for (std::size_t lane = 0; lane < 4; ++lane)
                for (auto n : {1u,2u,3u,4u,63u,64u,65u,112u,255u,256u,257u,400u})
                    scratch(p,hz,0x1100+lane,n);
            scratch(p,hz,0x1000,4096,69);
            scratch(p,hz,0x1F01,255,9);
            failuresAtWire(p,hz);
        }
#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
        if (p.modern()) scratch(p,40000000,0x1000,8192,64,FifoWindow::ExtendedUnverified);
#endif
        mapped(p);
        readyLostAfterGrant(p,20000000);
        readyLostAfterGrant(p,40000000);
        lostAfterPrefix(p);
        limits(p);
        revoke(p);
        publication(p,false);
        publication(p,true);
        for (auto f : {FaultAt::Refusal,FaultAt::Launch,FaultAt::Credits,FaultAt::Short,
                       FaultAt::Late,FaultAt::Reset,FaultAt::Release,FaultAt::Last,
                       FaultAt::Complete,FaultAt::Stuck}) recover(p,f);
    }
    return failures ? 1 : 0;
}
