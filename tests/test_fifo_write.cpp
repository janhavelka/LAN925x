#include "support/FifoRig.h"

#include <limits>

namespace {
using namespace fifo_test;
using Write = Controller::FifoWrite;
constexpr auto output = SmDirection::PdiWrite;

Bytes pattern(std::size_t n) {
    Bytes bytes{guard};
    for (std::size_t i = 0; i < n; ++i)
        bytes.push_back(static_cast<Byte>(11 + 13*i + i/7));
    bytes.push_back(guard);
    return bytes;
}

RamBuffer source(const Bytes& bytes) {
    return {nullptr,bytes.data()+1,bytes.size()-2};
}

Bytes command(Part p, Word hz) {
    if (p.lanes.active()) {
        Bytes tx{p.lanes.read,3,20};
        if (p.modern()) tx.push_back(4);
        tx.resize(tx.size()+p.lanes.dummy+4);
        return tx;
    }
    if (hz <= 30000000) return {3,3,20,0,0,0,Byte(p.modern() ? 255 : 0)};
    if (p.modern()) return {11,3,20,4,0,0,0,0,0};
    return {11,3,20,0,0,0,0,0};
}

// Independent lane oracle. Walk absolute aligned addresses, then pack complete
// words under the wire cap. Neither the driver planner nor model chooses lanes.
void scratch(Part p, Word hz, std::size_t address, std::size_t n, std::size_t cap = 64,
             FifoWindow range = FifoWindow::Lower) {
    Rig rig(p,hz,cap);
    auto& chip = rig.chip;
    const auto bytes = pattern(n);
    const auto before = bytes;
    chip.ram.fill(0x5C);
    auto expected = chip.ram;
    const auto status = command(p,hz);
    std::vector<Bytes> wire{status,
        {p.lanes.write,3,16,Byte(address),Byte(address >> 8),Byte(n),Byte(n >> 8)},
        {p.lanes.write,3,20,0,0,0,128}};
    Write work(rig.owner);
    auto r = work.startScratch({address,n,output,range},{address,n,source(bytes)},deadline,1);
    check(r.detail.code == C::Pending && r.detail.phase == P::FifoLaunch &&
          flags(r.detail.open,true,false) && chip.bus.sessions == 3, "scratch launch");
    std::size_t cursor = address - address%4, valid = 0, words = 0;
    while (cursor < address+n && r.detail.code == C::Pending) {
        const auto previous = valid;
        Bytes tx{p.lanes.write,0,32};
        for (unsigned w = 0; w < 16 && tx.size()+4 <= cap && cursor < address+n; ++w) {
            for (unsigned lane = 0; lane < 4; ++lane, ++cursor) {
                Byte value{};
                if (cursor >= address && cursor < address+n) {
                    value = bytes.at(1+cursor-address);
                    expected.at(cursor-0x1000) = value;
                    ++valid;
                }
                tx.push_back(value);
            }
            ++words;
        }
        wire.push_back(status);
        wire.push_back(tx);
        r = work.check();
        check(r.detail.code == C::Pending && r.detail.phase == P::FifoData &&
              r.lastCommand == 0x80001001u && r.detail.attempts == wire.size() &&
              r.hostWords == words && r.hostBytes == valid && r.coreBytes == previous &&
              r.possibleBytes == valid && flags(r.detail.open,true,false,true) && !r.next &&
              chip.writer.hostWords == words && chip.writer.coreBytes == valid &&
              chip.ram == expected, "separate host and core progress");
    }
    wire.push_back(status);
    r = work.check();
    check(r.detail.operation == Operation::PramWrite && r.detail.code == C::Success &&
          r.detail.phase == P::FifoComplete && r.lastCommand == 0x1001 &&
          !r.spanValid() && !r.imageValid() && !r.next && r.opened == E::None && r.closed == E::None &&
          r.address == address && r.length == n && r.coreBytes == n && r.possibleBytes == n &&
          flags(r.detail.open,false,false) && chip.ram == expected && bytes == before &&
          chip.writer.address == address+n && !chip.writer.busy, "scratch completion and guards");
    check(chip.bus.sessions == wire.size() && chip.log.size() == wire.size() &&
          r.detail.attempts == wire.size() && wire.size() <= 4+2*words, "CS ceiling");
    std::size_t total{};
    for (std::size_t i = 0; i < wire.size(); ++i) {
        const auto& s = chip.log.at(i);
        const auto size = wire[i].size();
        total += size;
        check(s.requested == wire[i] && size <= cap && s.miso.size() == size && s.clocked == size &&
              s.reported.sent == size && s.reported.received == size && s.released &&
              s.error == Error::None && s.deadline == deadline && s.staged == (i == 1) &&
              s.launched == (i == 2), "exact MOSI, RX, CS and setup");
    }
    check(r.detail.sent == total && r.detail.received == total, "wire totals");
}

enum class GrantCase { Complete, Tight, Lost };

void grants(Part p, GrantCase scenario) {
    Rig rig(p,20000000);
    auto& chip = rig.chip;
    auto& fifo = chip.writer;
    const auto bytes = pattern(112);
    const ManagerSpan sm{2,output,SmMode::Buffered,0x1100,112};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    Write work(rig.owner);
    // At 20 MHz the ideal 160 bytes need 64 us plus exclusive deadline margin.
    const auto now = chip.bus.nowUs;
    check(work.startImage(window,source(bytes),now+64,2).detail.code == C::Deadline &&
          chip.log.empty(), "minimum time before first CS");
    auto r = work.startImage(window,source(bytes),now+65,2);
    r = work.check();
    r = work.check();
    check(r.detail.code == C::Pending && r.hostWords == 28 && r.hostBytes == 112 &&
          r.coreBytes == 60 && r.closed == E::Possible && !r.next &&
          chip.log.at(4).clocked == 63 && chip.log.at(6).clocked == 55 &&
          !fifo.busy && chip.bus.sessions == 7, "last push still pending");
    r = work.check();
    check(r.detail.code == C::Success && r.next && r.next->closed() == E::Completed &&
          r.detail.sent == 160 && r.detail.received == 160 && chip.bus.sessions == 8,
          "ideal completion");
    if (!r.next) return;
    const auto next = *r.next;
    chip.log.clear();
    chip.bus.sessions = 0;
    chip.ram.fill(4);
    fifo.stall = true;
    r = work.startImage(next,source(bytes),scenario == GrantCase::Tight ? now+65 : deadline,2);
    r = work.check();
    check(fifo.words.size() == 15 && r.hostBytes == 60 && !r.coreBytes &&
          r.possibleBytes == 60 && r.opened == E::Possible && r.closed == E::None &&
          chip.log.at(4).clocked == 63 && chip.ram[256] == 4, "queued first burst");
    const auto drain = [&](unsigned words) {
        fixture::Session s{};
        fifo.stall = false;
        chip.advanceFifo(true,s,words);
        fifo.stall = true;
    };
    drain(4);
    if (scenario == GrantCase::Lost)
        chip.fault(7).report = SpiTransfer{0,0,-31,0,ClockActivity::Unknown};
    r = work.check();
    check(r.lastCommand == 0x80000501u && r.coreBytes == 16 && r.opened == E::Completed,
          "five slots after four deliveries");
    if (scenario == GrantCase::Lost) {
        check(r.detail.code == C::TransferError && r.detail.phase == P::FifoData &&
              r.hostBytes == 60 && r.possibleBytes == 80 && r.closed == E::None && !r.next &&
              flags(r.detail.open,true,true,true) && chip.bus.sessions == 7 &&
              chip.log.at(6).clocked == 23 && fifo.words.size() == 16,
              "lost second burst covers only its five slots");
        drain(16);
        check(fifo.coreBytes == 80 && chip.ram[336] == 4 &&
              std::equal(bytes.data()+1,bytes.data()+81,chip.ram.data()+256) &&
              work.startImage(next,source(bytes),deadline,1).detail.code == C::NotReady &&
              chip.log.size() == 7, "possible progress realized without retry");
        return;
    }
    if (scenario == GrantCase::Tight) {
        check(r.detail.code == C::Deadline && r.detail.phase == P::FifoData &&
              !r.detail.attempt.requested && r.hostBytes == 60 && r.possibleBytes == 60 &&
              chip.bus.sessions == 6 && flags(r.detail.open,true,true,true),
              "extra burst exceeds frozen clock budget");
        return;
    }
    check(chip.log.at(6).clocked == 23 && r.hostBytes == 80 && fifo.words.size() == 16,
          "short second grant");
    r = work.check();
    check(r.detail.phase == P::FifoCredits && r.detail.code == C::Pending &&
          r.lastCommand == 0x80000000u && r.hostWords == 20 && chip.bus.sessions == 8,
          "full queue takes only a poll");
    drain(8);
    r = work.check();
    check(r.detail.code == C::Pending && chip.log.at(9).clocked == 35 && r.coreBytes == 48 &&
          r.hostBytes == 112 && r.closed == E::Possible && !r.next && fifo.busy, "eight slots");
    r = work.check();
    check(r.detail.code == C::Pending && r.detail.phase == P::FifoComplete && !r.next &&
          r.coreBytes == 48 && r.possibleBytes == 112, "wait while final bytes queued");
    drain(16);
    r = work.check();
    check(r.detail.code == C::Success && r.next && r.closed == E::Completed && r.coreBytes == 112 &&
          flags(r.detail.open,false,false) && chip.bus.sessions == 12 && r.detail.sent == 184 &&
          r.detail.received == 184 && std::equal(bytes.begin()+1,bytes.end()-1,chip.ram.begin()+256),
          "confirmed on last permitted poll");
}

void readyLostAfterGrant(Part p, Word hz) {
    Rig rig(p,hz);
    auto& chip = rig.chip;
    const auto before = chip.ram;
    const auto bytes = pattern(59);
    const ManagerSpan sm{2,output,SmMode::Buffered,0x1101,59};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    Write work(rig.owner);
    auto r = work.startImage(window,source(bytes),deadline,1);
    chip.hooks.selected = [&] {
        if (chip.bus.sessions == 5) chip.readyLowReads = 1;
    };
    r = work.check();
    chip.hooks.selected = {};
    check(chip.bus.sessions == 5 && chip.log.back().error == Error::NotReady &&
          chip.log.back().clocked == 63 && !chip.writer.hostWords && !chip.writer.coreBytes &&
          chip.writer.words.empty() && chip.ram == before, "READY low prevents every push");
    check(r.lastCommand == 0x80001001u && r.detail.phase == P::FifoData &&
          r.detail.code == C::TransferError && flags(r.detail.open,true,true,true) &&
          !r.hostBytes && !r.coreBytes && r.possibleBytes == 59 && !r.next &&
          r.opened == E::Possible && r.closed == E::Possible &&
          rig.owner.state() == AccessState::Uncertain &&
          work.startImage(window,source(bytes),deadline,1).detail.code == C::NotReady &&
          chip.log.size() == 5, "a failed reply cannot prove the model refused the burst");
}

void lostReply(Part p, std::size_t n, unsigned lane, std::size_t cut) {
    Rig rig(p,40000000);
    auto& chip = rig.chip;
    const auto bytes = pattern(n);
    const ManagerSpan sm{2,output,SmMode::Buffered,0x1100+lane,static_cast<Word>(n)};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    const auto prior = (n+lane-1)/60;
    const auto prefix = prior ? prior*60-lane : 0;
    const auto last = 5+2*prior;
    auto& fault = chip.fault(last);
    fault.stopAfter = cut;
    fault.report = SpiTransfer{0,0,-31,0,ClockActivity::Unknown};
    Write work(rig.owner);
    auto r = work.startImage(window,source(bytes),deadline,1);
    for (std::size_t i = 0; i <= prior && r.detail.code == C::Pending; ++i) r = work.check();
    const auto& d = r.detail;
    check(d.code == C::TransferError && d.phase == P::FifoData && d.nativeError == -31 &&
          d.attempts == last && chip.bus.sessions == last && d.attempt.clocks == ClockActivity::Unknown &&
          !d.attempt.sent && !d.attempt.received && d.attempt.lengthMismatch &&
          d.sent == 14 + (prior+2)*command(p,40000000).size() + prior*63 && d.received == d.sent &&
          flags(d.open,true,true,true) && !r.next && r.hostWords == prior*15 &&
          r.hostBytes == prefix && r.coreBytes == prefix && r.possibleBytes == n &&
          r.opened == (prior ? E::Completed : E::Possible) && r.closed == E::Possible,
          "identical lost reports cover rejection and acceptance");
    const auto delivered = prior*60 + (cut > 3 ? (cut-3)/4*4 : 0);
    const auto valid = delivered > lane ? (std::min)(n,delivered-lane) : 0;
    auto expected = chip.ram;
    expected.fill(4);
    std::copy_n(bytes.data()+1,valid,expected.data()+256+lane);
    check(chip.ram == expected && chip.writer.hostWords == delivered/4 && chip.writer.coreBytes == valid &&
          chip.writer.busy == (valid != n) && chip.log.back().clocked == cut, "actual retained prefix");
    check(work.startImage(window,source(bytes),deadline,1).detail.code == C::NotReady &&
          rig.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
          chip.log.size() == last, "no retry or discovery");
    Controller::FifoAbort abort(rig.owner);
    check(abort.start(deadline,1).detail.code == C::Pending, "abort once");
    const auto done = abort.check();
    check(done.detail.code == C::Success && flags(done.detail.open,false,true,true) &&
          done.direction == FifoDirection::Write && chip.ram == expected &&
          chip.log.at(last).requested == Bytes{2,3,20,0,0,0,64} &&
          chip.log.at(last+1).requested == command(p,40000000) &&
          work.startImage(window,source(bytes),deadline,1).detail.code == C::NotReady &&
          chip.log.size() == last+2, "abort preserves visibility and write inhibition");
}

enum class Stop { Refused, Launch, Short, Late, Release, Reset, Generation, Remap,
                  LostIdle, Stuck, FinalRemap, Abandon };

void interrupted(Part p, Stop stop) {
    Rig rig(p,40000000), peer(p,40000000);
    auto& chip = rig.chip;
    const auto bytes = pattern(112);
    const ManagerSpan sm{2,output,SmMode::Buffered,0x1100,112};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    auto code = C::Invalidated;
    auto phase = P::FifoData;
    unsigned calls = 7;
    switch (stop) {
    case Stop::Refused: chip.fault(7).refuse = true; code = C::TransferError; break;
    case Stop::Launch:
        chip.fault(3).loseAfter = 0; code = C::LengthMismatch; calls = 3; phase = P::FifoLaunch; break;
    case Stop::Short: chip.fault(7).stopAfter = 54; code = C::LengthMismatch; break;
    case Stop::Late: chip.fault(7).lateAfter = 55; code = C::Deadline; break;
    case Stop::Release: chip.fault(7).releaseAfter = 55; code = C::CleanupError; break;
    case Stop::Reset: chip.fault(7).resetAfter = 55; break;
    case Stop::Generation:
    case Stop::Remap: calls = 5; phase = P::FifoCredits; break;
    case Stop::LostIdle:
        chip.fault(8).loseAfter = 0; calls = 8; code = C::LengthMismatch; phase = P::FifoComplete; break;
    case Stop::Stuck:
        chip.writer.holdCompletion = true; calls = 10; code = C::NotReady; phase = P::FifoComplete; break;
    case Stop::FinalRemap: calls = 8; phase = P::FifoComplete; break;
    case Stop::Abandon: code = C::Pending; break;
    }
    {
        Write work(rig.owner);
        unsigned samples{};
        chip.hooks.observing = [&] {
            check(work.check().detail.code == C::Busy &&
                  work.startImage(window,source(bytes),deadline,1).detail.code == C::Busy, "no reentry");
            if (stop == Stop::FinalRemap && chip.bus.sessions == 8 && ++samples == 2)
                rig.owner.revokeMappings();
        };
        auto r = work.startImage(window,source(bytes),deadline,3);
        for (unsigned i = 0; i < 6 && r.detail.code == C::Pending; ++i) {
            if (chip.bus.sessions == 5) {
                if (stop == Stop::Generation) ++chip.generation;
                if (stop == Stop::Remap) rig.owner.revokeMappings();
            }
            if (chip.bus.sessions == 7 && stop == Stop::Abandon) break;
            r = work.check();
        }
        chip.hooks.observing = {};
        const auto& d = r.detail;
        const auto possible = calls == 3 ? 0u : (calls == 5 || stop == Stop::Refused) ? 60u : 112u;
        const auto confirmed = calls == 3 ? 0u : calls >= 8 || stop == Stop::Abandon ? 112u : 60u;
        check(d.code == code && d.phase == phase && d.operation == Operation::PramWrite &&
              d.attempts == calls && chip.bus.sessions == calls-(stop == Stop::Refused) &&
              d.attempt.generationChanged == (stop == Stop::Generation || stop == Stop::Reset) &&
              d.attempt.lateReturn() == (stop == Stop::Late) &&
              d.cleanupError == (stop == Stop::Release ? -6 : 0) &&
              flags(d.open,true,calls != 3,true,stop == Stop::Release) &&
              !r.next && !r.spanValid() && !r.imageValid() && r.hostBytes == confirmed &&
              r.possibleBytes == possible && (r.closed != E::None) == (possible == 112) &&
              peer.owner.state() == AccessState::Ready && peer.chip.log.empty(),
              "failed or pending write obligations and independent peer");
        if (stop == Stop::FinalRemap)
            check(samples == 2 && r.lastCommand == 0x1001 && r.coreBytes == 112,
                  "publication can fail after verified idle");
        if (stop == Stop::Stuck)
            check(r.coreBytes == 112 && r.lastCommand == 0x80001001u && r.closed == E::Completed,
                  "all words drained with BUSY still set");
    }
    Write next(rig.owner);
    if (stop == Stop::Release) chip.release();
    check(next.startImage(window,source(bytes),deadline,1).detail.code == C::NotReady &&
          chip.log.size() == calls, "inhibit new write");
    Controller::FifoAbort abort(rig.owner);
    if (stop == Stop::Generation || stop == Stop::Reset) {
        check(abort.start(deadline,1).detail.code == C::Invalidated && chip.log.size() == calls,
              "no abort across generation");
        return;
    }
    check(abort.start(2*deadline,1).detail.code == C::Pending, "explicit recovery");
    const auto done = abort.check();
    check(done.detail.code == C::Success && flags(done.detail.open,false,calls != 3,true) &&
          chip.log.size() == calls+2 && !chip.writer.busy, "only engine cleared");
    check(rig.owner.startup(2*deadline,{1,1,1}).detail.code == C::Success &&
          next.startImage(window,source(bytes),2*deadline,1).detail.code == C::InvalidRequest,
          "startup still needs a fresh mapping");
}

enum class Tail { Success, Rejected, Accepted };

void spans(Part p, Tail tail) {
    Rig rig(p,40000000), peer(p,40000000);
    auto& chip = rig.chip;
    const auto bytes = pattern(112);
    const ManagerSpan sm{1,output,SmMode::Mailbox,0x1101,112};
    const ImageWindow window(*rig.owner.bindMapping(sm),sm);
    Write work(rig.owner);
    const auto buf = source(bytes);
    const auto run = [&](ImageWindow w, std::size_t address, std::size_t n) {
        auto r = work.startSpan(w,{address,n,buf},deadline,1);
        for (unsigned i = 0; i < 4 && r.detail.code == C::Pending; ++i) {
            check(!r.next, "no pending successor");
            r = work.check();
        }
        return r;
    };
    check(run(window,0x1102,3).detail.code == C::InvalidRequest &&
          Write(peer.owner).startImage(window,buf,deadline,1).detail.code == C::InvalidRequest &&
          chip.log.empty() && peer.chip.log.empty(), "wrong first byte or foreign token");
    auto r = run(window,0x1101,1);
    check(r.next && r.opened == E::Completed && flags(r.detail.open,false,true), "first byte alone");
    if (!r.next) return;
    r = run(*r.next,0x1101,66);
    check(r.next && r.opened == E::Completed && r.closed == E::None &&
          flags(r.detail.open,false,true) && r.hostWords == 17, "restart then header and payload");
    if (!r.next) return;
    const auto calls = chip.log.size();
    check(run(*r.next,0x1142,2).detail.code == C::InvalidRequest && chip.log.size() == calls,
          "overlap refused");
    if (tail != Tail::Success) {
        auto& fault = chip.fault(calls+5);
        fault.stopAfter = tail == Tail::Accepted ? 7 : 6;
        fault.report = SpiTransfer{0,0,-31,0,ClockActivity::Unknown};
    }
    r = run(*r.next,0x1170,1);
    if (tail != Tail::Success) {
        check(r.detail.code == C::TransferError && r.detail.nativeError == -31 &&
              !r.next && r.opened == E::None && r.closed == E::Possible &&
              !r.hostBytes && !r.coreBytes && r.possibleBytes == 1 &&
              flags(r.detail.open,true,true,true) && chip.log.size() == calls+5 &&
              chip.log.back().requested == Bytes{2,0,32,bytes[1],0,0,0} &&
              chip.ram[368] == (tail == Tail::Accepted ? bytes[1] : 4) &&
              chip.ram[367] == 4 && chip.ram[369] == 4 &&
              work.startImage(window,buf,deadline,1).detail.code == C::NotReady &&
              chip.log.size() == calls+5, "lost mailbox tail can close buffer even with zero progress");
        return;
    }
    check(r.next && r.next->closed() == E::Completed && r.opened == E::None &&
          r.closed == E::Completed && flags(r.detail.open,false,false) &&
          chip.ram[256] == 4 && std::equal(bytes.data()+1,bytes.data()+67,chip.ram.data()+257) &&
          std::all_of(chip.ram.data()+323,chip.ram.data()+368,[](Byte b) { return b == 4; }) &&
          chip.ram[368] == bytes[1] && chip.ram[369] == 4, "last byte alone preserves gap");
}

void invalid(Part p) {
    Rig rig(p,20000000);
    Write work(rig.owner);
    constexpr ScratchWindow region{0x1000,112,output};
    auto bytes = pattern(112);
    const auto b = source(bytes);
    constexpr auto big = (std::numeric_limits<std::size_t>::max)();
    for (auto span : {RamSpan{0x1000,0,b},RamSpan{0x1001,112,b},RamSpan{big,4,b},
                      RamSpan{0x1000,big,b},RamSpan{0x1000,112,{nullptr,b.source,111}},
                      RamSpan{0x1000,112,{bytes.data(),b.source,112}},RamSpan{0x1000,1,{}}})
        check(work.startScratch(region,span,deadline,1).detail.code == C::InvalidRequest,"invalid span");
    check(work.startScratch({0x1000,112,SmDirection::PdiRead},
                            {0x1000,112,{bytes.data(),nullptr,112}},deadline,1).detail.code ==
          C::InvalidRequest && work.startScratch(region,{0x1000,112,b},deadline,0).detail.code ==
          C::InvalidRequest && work.check().detail.code == C::InvalidRequest &&
          rig.chip.log.empty(), "cannot read or accept zero polls");
}
} // namespace

int main() {
    for (auto p : {Part{Device::Lan9252,compat52},Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        eachLane(p,[](Part q) {
            scratch(q,80'000'000,0x1000,4096,72);
            scratch(q,20'000'000,0x1F01,255,12);
        });
        for (auto hz : {20000000u,30000000u,30000001u,40000000u,80000000u}) {
            for (std::size_t lane = 0; lane < 4; ++lane)
                for (auto n : {1u,2u,3u,4u,5u,6u,7u,8u,63u,64u,65u,112u,255u,256u,257u,400u})
                    scratch(p,hz,0x1100+lane,n);
            scratch(p,hz,0x1000,4096,67);
            scratch(p,hz,0x1F01,255,9);
            readyLostAfterGrant(p,hz);
        }
#if defined(LAN925X_ENABLE_UPPER_FIFO_WINDOW) && LAN925X_ENABLE_UPPER_FIFO_WINDOW
        if (p.modern()) scratch(p,40000000,0x1000,8192,64,FifoWindow::ExtendedUnverified);
#endif
        for (auto n : {2u,112u,255u,256u,257u,400u})
            for (unsigned lane = 0; lane < 4; ++lane)
                for (unsigned cut = 0; cut <= 7+4*(((n+lane-1)%60)/4); ++cut)
                    lostReply(p,n,lane,cut);
        for (auto scenario : {GrantCase::Complete,GrantCase::Tight,GrantCase::Lost})
            grants(p,scenario);
        for (auto tail : {Tail::Success,Tail::Rejected,Tail::Accepted}) spans(p,tail);
        invalid(p);
        for (auto stop : {Stop::Refused,Stop::Launch,Stop::Short,Stop::Late,Stop::Release,Stop::Reset,
                          Stop::Generation,Stop::Remap,Stop::LostIdle,Stop::Stuck,Stop::FinalRemap,Stop::Abandon})
            interrupted(p,stop);
    }
    return failures ? 1 : 0;
}
