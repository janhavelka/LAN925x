#include <LAN925x/Controller.h>
#include "support/SpiVectors.h"

#include <cstdio>
#include <type_traits>
#include <vector>

namespace {
using namespace lan925x;
using namespace fixture;
using A = AccessState;
using C = OperationCode;
using P = OperationPhase;
using S = ResetScope;
constexpr std::int64_t deadline = 100'000;
constexpr S scopes[]{S::Chip, S::Digital, S::EtherCatCore, S::PhyA, S::PhyB};
static_assert(!std::is_copy_constructible_v<Controller::Reset> &&
              !std::is_move_constructible_v<Controller::Reset>);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool direct() const { return map.pdi == 0x82; }
    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (map.part != 0x9252) b.spiConfiguration = 0;
        return b;
    }
    SpiProfile profile(Word hz = 0) const {
        return testSpi(device,map,hz);
    }
};

struct Rig {
    ChipModel chip;
    ParitySetup setup;
    Controller owner;
    Controller::Reset op{owner};
    explicit Rig(Part p, Word hz = 0)
        : chip(p.map),
        setup(chip,p.rate,p.profile(hz), p.board()),
        owner(setup.port,setup.spi,setup.board) {
        chip.elapsed = 0;
        check(owner.startup(deadline, {1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
        chip.phyNasrModified = {true, true};
        if (p.direct()) chip.hooks.observing = [this] {
            if (!chip.log.empty() && chip.log.back().requested[0] == 2 &&
                chip.log.back().requested[2] == 0x41) chip.bus.advance(1);
        };
        chip.core[0x140] = 0x81; // Distinguish the EEPROM reload.
    }

    ResetResult run(S scope, std::uint16_t limit = 2) {
        auto r = op.start(scope, deadline, limit);
        for (int i = 0; i < 24 && r.detail.code == C::Pending; ++i) {
            if (r.checkAfterUs) chip.bus.nowUs = *r.checkAfterUs;
            if (scope == S::PhyA || scope == S::PhyB) chip.bus.advance(102);
            r = op.check();
        }
        check(r.detail.code != C::Pending, "bounded operation");
        return r;
    }
};

bool flags(const OpenConditions& o, bool csr = false, bool write = false, bool bus = false) {
    return o.csrCommandOutstanding == csr && o.writePossiblyCommitted == write &&
           o.busNotReleased == bus && !o.transferNotRetired && !o.fifoEngineActive &&
           !o.bufferPossiblyOpened;
}

void frames(Part p, Word hz, S scope) {
    Rig rig(p, hz);
    auto& chip = rig.chip;
    auto& c = rig.owner;
    const bool first = p.map.part == 0x9252;
    const bool phy = scope == S::PhyA || scope == S::PhyB;
    const bool whole = scope == S::Chip;
    const auto read = [=](Byte hi, Byte lo) -> Bytes {
        if (p.direct()) hi = Byte(hi+0x30);
        const Byte end = first ? 0 : 255;
        if (p.rate.configure) return configuredRead(hi,lo);
        if (hz <= 30'000'000) return {3,hi,lo,0,0,0,end};
        if (first) return {11,hi,lo,0,0,0,0,0};
        return {11,hi,lo,4,0,0,0,0,0};
    };
    const auto cmd = read(3,4);
    const auto signature = read(0,0x64);
    const auto ready = read(0,0x74);
    const Byte mask = scope == S::Digital ? 1 : scope == S::EtherCatCore ? 64 :
                      scope == S::PhyA ? 2 : 4;
    std::vector<Bytes> wire{signature,ready};
    if (whole) {
        chip.busyReads = 1;
        for (Byte key : Bytes{0x52,0x45,0x53}) {
            if (p.direct()) {
                wire.push_back({2,0x40,0x41,key});
                continue;
            }
            wire.push_back(cmd);
            wire.push_back({2,3,0,key,0,0,0});
            wire.push_back({2,3,4,0x41,0,1,0x80});
            if (key != 0x53) wire.insert(wire.end(), 2, cmd);
        }
    } else {
        if (phy) wire.push_back(read(1,0xF8));
        wire.push_back({2,Byte(p.direct() ? 0x31 : 1),0xF8,mask,0,0,0});
    }
    if (phy) wire.insert(wire.end(), 2, read(1,0xF8));
    else if (p.rate.configure && (whole || scope == S::Digital)) {
        // System reset restores READ defaults before the recovery polls.
        const Bytes test{3,0x30,0x64,0,0,0,255}, hw{3,0x30,0x74,0,0,0,255};
        wire.insert(wire.end(), {test,test,hw,hw});
    } else wire.insert(wire.end(), {signature,signature,ready,ready});

    unsigned reloads{};
    chip.hooks.reset = [&](bool) { ++reloads; };
    chip.hooks.selected = [&] {
        check(c.state() == A::Validating && !c.invalidate() &&
              !c.notify(OwnerEvent::BusLoss) && rig.op.check().detail.code == C::Busy &&
              rig.op.start(scope,deadline,2).detail.code == C::Busy, "no reentry");
    };
    auto r = rig.op.start(scope,deadline,2);
    check(r.detail.code == C::Pending && r.detail.attempts == 2 && flags(r.detail.open),
          "live signature and READY before write");
    r = rig.op.check();
    check(r.detail.code == C::Pending && r.detail.attempts == (whole && !p.direct() ? 5u : phy ? 4u : 3u) &&
          flags(r.detail.open, whole && !p.direct(), true) && r.scope == scope &&
          r.straps == (!whole ? StrapSampling::Unchanged : first ? StrapSampling::All :
                       StrapSampling::ExceptClock), "request and expected straps");
    const auto afterKeys = p.direct() ? 5u : 15u;
    bool waited{};
    for (unsigned i = 0; i < 18 && r.detail.code == C::Pending; ++i) {
        check(c.state() == A::Validating && c.startup(deadline,{1,1,1}).detail.code == C::Busy &&
              c.readUserRam(0,1,deadline,1).detail.code == C::Busy, "exclusive pending reset");
        const auto before = chip.log.size();
        if (r.checkAfterUs) {
            check(whole && !waited && before == afterKeys && chip.drivingReset() &&
                  *r.checkAfterUs == chip.bus.nowUs + 80'001, "chip hold from last key");
            chip.hooks.observing = {};
            chip.bus.advance(79'999);
            check(p.direct() || chip.drivingReset(), "RST# low for 80 ms");
            chip.bus.advance(1);
            r = rig.op.check();
            check(r.detail.phase == P::ResetHold && r.detail.code == C::Pending &&
                  flags(r.detail.open,!p.direct(),true) && chip.log.size() == before, "no CS while held");
            chip.bus.advance(1);
            waited = true;
        }
        if (!phy && before == (whole ? afterKeys : 3u)) chip.readyLowReads = 1;
        if (phy) chip.bus.advance(i == 0 ? 101 : 1);
        r = rig.op.check();
        check(chip.log.size() <= before + 3 && r.detail.attempts == chip.log.size(),
              "bounded incremental progress");
        if (phy && !i) check(r.sample == mask && r.detail.code == C::Pending, "self-clear pending");
    }
    chip.hooks.selected = {};
    check(r.detail.code == C::Success && r.detail.operation == Operation::Reset &&
          r.detail.phase == (phy ? P::ResetPoll : P::HwCfg) && flags(r.detail.open) &&
          r.sample == (phy ? 0u : 0x08000004u) && waited == whole &&
          c.state() == (phy ? A::Ready : A::Closed) && chip.generation == 4 &&
          rig.op.check().detail.code == C::InvalidRequest, "terminal recovery");
    check(chip.phyNasrModified[0] == (!whole && scope != S::PhyA) &&
          chip.phyNasrModified[1] == (!whole && scope != S::PhyB) &&
          chip.core[0x140] == (phy ? 0x81 : p.map.pdi) &&
          reloads == (whole || scope == S::Digital ? 1u : 0u), "domain effects");
    check(chip.bus.sessions == wire.size() && chip.log.size() == wire.size(), "exact CS count");
    if (chip.log.size() != wire.size()) return;
    std::size_t bytes{};
    for (std::size_t i = 0; i < wire.size(); ++i) {
        const auto& s = chip.log[i];
        bytes += wire[i].size();
        check(s.requested == wire[i] && s.clocked == wire[i].size() && s.deadline == deadline &&
              s.reported.received == s.clocked && s.miso.size() == s.clocked &&
              s.error == Error::None && s.released &&
              s.coreWrite == (whole && (p.direct() ? i >= 2 && i <= 4 : i == 6 || i == 11 || i == 14)) &&
              (!s.coreWrite || (p.direct() ? s.directAddresses == std::vector<std::uint16_t>{0x41} :
                                            s.csrWidth == 1 && s.csrAddress == 0x41)) &&
              s.reset == (!phy && i == (whole ? afterKeys-1 : 2u)), "wire, RX and effects");
    }
    check(r.detail.sent == bytes && r.detail.received == bytes, "full duplex totals");
    if (p.rate.held())
        chip.hooks.observing = [&chip] { if (chip.bus.selected) chip.bus.advance(1); };
    if (!phy) {
        check(c.readUserRam(0,1,deadline,1).detail.code == C::NotReady &&
              c.startup(deadline,{1,1,1}).detail.code == C::Invalidated &&
              c.probeHost(deadline,1).detail.code == C::Invalidated &&
              chip.log.size() == wire.size(), "same generation cannot reopen");
        // A core-only reset retains configured system framing. Restore
        // SPI defaults externally before advertising the new generation.
        if (p.rate.configure && scope == S::EtherCatCore) {
            chip.reset();
            chip.waitingForRise = false;
        } else ++chip.generation;
        chip.busyReads = 0;
        check(c.startup(deadline,{1,1,1}).detail.code == C::Success, "fresh startup");
    }
    check(c.readUserRam(0,1,deadline,1).detail.code == C::Success, "ready again");
}

void faults(Part p, S scope) {
    const bool whole = scope == S::Chip;
    const bool phy = scope == S::PhyA || scope == S::PhyB;
    const unsigned count = whole ? (p.direct() ? 6 : 14) : phy ? 3 : 4;
    const unsigned request = phy ? 2 : 1;
    for (unsigned call = 1; call <= count + 2; ++call) {
        const unsigned n = call <= 2 ? 0 : call - 2; // After signature and READY.
        for (unsigned fault = 0; fault < 7; ++fault) {
            Rig rig(p);
            auto& chip = rig.chip;
            auto& f = chip.fault(call);
            const bool directKey = p.direct() && whole && n && n <= 3;
            const auto size = directKey ? 4u : 7u;
            switch (fault) {
            case 0: f.refuse = true; break;
            case 1: f.stopAfter = size-1; break;
            case 2: f.lateAfter = size; break;
            case 3: f.loseAfter = 0; break;
            case 4: {
                const bool writeFrame = whole ? (n == 2 || n == 3 || n == 6 || n == 7 ||
                                                  n == 10 || n == 11) : n == request;
                f.resetAfter = p.direct() ? size : writeFrame ? 7 : p.map.part == 0x9252 ? 8 : 9;
                break;
            }
            case 5: f.releaseAfter = size; break;
            case 6: f.releaseAfter = f.lateAfter = size;
                    f.report = SpiTransfer{0,0,-12,-6,ClockActivity::Unknown}; break;
            }
            constexpr C codes[]{C::TransferError,C::LengthMismatch,C::Deadline,C::LengthMismatch,
                                C::Invalidated,C::CleanupError,C::TransferError};
            const auto r = rig.run(scope);
            const auto& d = r.detail;
            const bool launched = whole && (n == 3 || n == 7 || n == 11);
            const bool csr = !p.direct() && whole && (n == 4 || n == 8 || n > 11 || (launched && fault));
            const bool write = whole && !p.direct() ? (n >= 4 || ((n == 2 || n == 3) && fault)) :
                               n > request || (n == request && fault);
            const bool bus = fault >= 5;
            check(d.code == codes[fault] && d.attempts == call && d.operation == Operation::Reset &&
                  flags(d.open,csr,write,bus) && d.cleanupError == (bus ? -6 : 0) &&
                  d.nativeError == (!fault ? -9 : fault == 6 ? -12 : 0) &&
                  d.attempt.lateReturn() == (fault == 2 || fault == 6) &&
                  d.attempt.generationChanged == (fault == 4), "fault outcome and obligations");
            check(rig.op.check().detail.code == C::InvalidRequest && chip.log.size() == call &&
                  chip.bus.sessions == (fault ? call : call - 1) &&
                  rig.owner.state() == (!fault && call == 1 ? A::Ready :
                                        fault == 4 ? A::Closed : A::Uncertain), "stop once");
            if (p.direct()) {
                check(!r.lastCommand,"direct reset never launches a CSR");
                if (directKey && fault == 3)
                    check(chip.log.back().coreWrite && chip.drivingReset() == (n == 3) &&
                          chip.core[0x41] == n%3,"lost direct key accepted once");
            } else if (whole && launched && fault == 3) {
                if (n != 11) chip.advanceCsr(chip.log.back());
                check(chip.log.back().coreWrite && chip.drivingReset() == (n == 11) &&
                      chip.core[0x41] == (n == 3 ? 1 : n == 7 ? 2 : 0),
                      "lost reply hides accepted key");
            }
            if (bus) {
                check(chip.bus.selected == &chip, "bus held");
                chip.release();
                check(!chip.bus.selected, "restore bus before owner reset");
            }
        }
    }
}

void refusalsAndBounds(Part p) {
    Rig rig(p);
    auto& c = rig.owner;
    auto& chip = rig.chip;
    unsigned samples{};
    chip.hooks.observing = [&] { ++samples; };
    for (auto scope : {S::Network, static_cast<S>(255)}) {
        check(rig.op.start(scope,deadline,3).detail.code == C::InvalidRequest, "network or invalid");
    }
    check(rig.op.start(S::Chip,deadline,0).detail.code == C::InvalidRequest &&
          !c.notify(static_cast<OwnerEvent>(255)) && !samples && chip.log.empty(), "silent refusals");
    for (auto scope : scopes) {
        const auto size = p.direct() ? 7 : p.map.part == 0x9252 ? 8 : 9;
        const bool phy = scope == S::PhyA || scope == S::PhyB;
        const auto bytes = scope == S::Chip ? (p.direct() ? 47 : 42 + 10 * size) : 7 + 4 * size;
        const auto hold = scope == S::Chip ? 80'001 : phy ? 102 : 0;
        const auto at = chip.bus.nowUs + hold + (p.direct() ?
            (bytes*2+2)/3 + (scope == S::Chip ? 6 : 0) : (bytes + 4) / 5);
        check(rig.op.start(scope,at,2).detail.code == C::Deadline &&
              c.state() == A::Ready && chip.log.empty(), "reserve all mandatory clocks and hold");
    }
    check(c.invalidate() && rig.op.start(S::Chip,deadline,1).detail.code == C::NotReady &&
          chip.log.empty(), "no reset on closed binding");
    for (auto scope : scopes) {
        if (scope == S::Chip && p.direct()) continue; // No CSR busy bit.
        Rig timeout(p);
        if (scope == S::Chip) timeout.chip.stuck = true;
        const auto r = timeout.run(scope,1);
        if (scope == S::Chip) {
            check(r.detail.code == C::NotReady && flags(r.detail.open,true,true) &&
                  r.key == 0x52 && timeout.chip.log.size() == 6, "first key stuck");
        } else if (scope == S::Digital || scope == S::EtherCatCore) {
            check(r.detail.code == C::ByteOrder && flags(r.detail.open,false,true) &&
                  timeout.chip.log.size() == 4, "ignored wake exhausts cap");
        } else {
            check(r.detail.code == C::Success, "PHY clear on first poll");
        }
    }
    if (!p.direct()) {
        Rig stuck(p);
        stuck.chip.fault(13).stickAfter = 6;
        const auto r = stuck.run(S::Chip);
        check(r.detail.code == C::Invalidated && flags(r.detail.open,true,true) &&
              stuck.chip.busy() && stuck.chip.log.size() == 14 && !stuck.chip.drivingReset(),
              "stuck final command cannot masquerade as recovery");
    }
    Rig hold(p);
    auto h = hold.op.start(S::Chip,deadline,2);
    for (int i = 0; i < (p.direct() ? 3 : 5); ++i) h = hold.op.check();
    check(h.checkAfterUs && hold.op.check().detail.code == C::Pending &&
          hold.op.check().detail.code == C::NotReady && hold.chip.log.size() == (p.direct() ? 5u : 13u), "frozen clock");
    Rig slow(p);
    check(slow.op.start(S::PhyA,deadline,1).detail.code == C::Pending &&
          slow.op.check().detail.code == C::Pending &&
          slow.op.check().detail.code == C::NotReady && slow.owner.state() == A::Uncertain,
          "PHY timeout");
    Rig late(p);
    check(late.op.start(S::Digital,deadline,3).detail.code == C::Pending, "delayed recovery");
    check(late.op.check().detail.code == C::Pending, "digital request");
    late.chip.bus.nowUs = deadline;
    const auto d = late.op.check().detail;
    check(d.code == C::Deadline && !d.attempt.requested && flags(d.open,false,true) &&
          late.chip.log.size() == 3, "deadline between calls");
    Rig low(p);
    check(low.op.start(S::EtherCatCore,deadline,2).detail.code == C::Pending, "core request");
    check(low.op.check().detail.code == C::Pending, "core pending");
    low.chip.readyLowReads = 3;
    for (int i = 0; i < 3; ++i) check(low.op.check().detail.code == C::Pending, "ready wait");
    check(low.op.check().detail.code == C::NotReady && low.chip.log.size() == 7, "ready cap");
}

void phyAdmission(Part p) {
    for (auto scope : {S::PhyA, S::PhyB}) {
        const Byte bit = scope == S::PhyA ? 2 : 4;
        // A prior reset will finish one microsecond after our request.
        // A second write would be ignored, even with a full SPI transfer.
        Rig prior(p);
        auto& chip = prior.chip;
        const auto port = chip.port();
        const Bytes tx{2,Byte(p.direct() ? 0x31 : 1),0xF8,bit,0,0,0};
        Bytes rx(tx.size());
        const auto sent = port.exchange(port.context,tx.data(),rx.data(),tx.size(),deadline);
        chip.bus.advance(101);
        auto r = prior.op.start(scope,deadline,1);
        check(sent.sent == 7 && r.detail.code == C::Pending, "previous PHY request");
        r = prior.op.check();
        chip.bus.advance(1);
        check(r.detail.code == C::Busy && r.detail.phase == P::ResetPoll && r.sample == bit &&
              r.detail.attempts == 3 && flags(r.detail.open) && chip.log.size() == 4 &&
              chip.log.back().requested[0] == (p.direct() ? 3 : 11) && prior.owner.state() == A::Uncertain &&
              prior.op.check().detail.code == C::InvalidRequest, "do not join an active PHY reset");

        for (unsigned call : {3u,5u}) {
            for (Word word : {1u,64u,0xFFFFFFFFu}) {
                Rig conflict(p);
                conflict.chip.fault(call).corruptReply = word;
                const auto result = conflict.run(scope);
                const bool floating = word == 0xFFFFFFFFu;
                check(result.detail.code == (floating ? C::FloatingBus : C::Invalidated) &&
                      result.detail.phase == P::ResetPoll && result.sample == word &&
                      flags(result.detail.open,false,call == 5) && conflict.owner.state() == A::Uncertain &&
                      (floating || conflict.owner.startup(deadline,{1,1,1}).detail.code == C::Invalidated) &&
                      conflict.chip.log.size() == call, "invalid PHY status stops before further traffic");
            }
        }

        // A delay before write admission or after poll completion cannot
        // make a premature clear credible. Keep the 102 us boundary valid.
        for (unsigned gap : {0u,3u,5u}) {
            for (int elapsed : {101,102}) {
                Rig timed(p);
                auto& model = timed.chip;
                const auto start = model.bus.nowUs;
                const bool early = elapsed == 101;
                if (early) model.fault(5).corruptReply = 0;
                unsigned observations{};
                model.hooks.observing = [&] {
                    if (gap && model.log.size() == gap && ++observations == (gap == 3 ? 3u : 2u))
                        model.bus.advance(1);
                };
                check(timed.op.start(scope,deadline,1).detail.code == C::Pending &&
                      timed.op.check().detail.code == C::Pending, "PHY reset issued");
                model.bus.advance(elapsed);
                r = timed.op.check();
                model.hooks.observing = {};
                check(model.bus.nowUs == start + elapsed + (gap ? 1 : 0) && model.log.size() == 5 &&
                      r.sample == 0 && flags(r.detail.open,false,early) &&
                      r.detail.code == (early ? C::Invalidated : C::Success) &&
                      timed.owner.state() == (early ? A::Uncertain : A::Ready),
                      "PHY hold excludes admission and publication delays");
            }
        }

        Rig other(p);
        for (unsigned call : {3u,5u}) other.chip.fault(call).corruptReply = bit == 2 ? 4 : 2;
        r = other.run(scope,1);
        check(r.detail.code == C::Success && flags(r.detail.open) && other.owner.state() == A::Ready &&
              other.chip.log.size() == 5 && other.chip.log[3].requested == tx,
              "only the selected PHY bit controls admission and completion");
    }
}

void admission(Part p) {
    for (auto scope : scopes) {
        Rig rig(p);
        rig.chip.asleep = true;
        const auto d = rig.run(scope).detail;
        check(d.code == C::ByteOrder && d.phase == P::ByteTest && flags(d.open) &&
              rig.chip.log.size() == 1 && rig.chip.log.front().wake &&
              rig.owner.state() == A::Uncertain, "wake cannot stand in for reset");
    }

    // With N = 2 use both completion slots on each of the first two
    // keys and both polls on each host register after the ignored read.
    Rig maximum(p);
    maximum.chip.busyReads = 1;
    maximum.chip.fault(17).corruptReply = 0;
    maximum.chip.fault(19).corruptReply = 0;
    const auto full = maximum.run(S::Chip);
    check(full.detail.code == C::Success && full.detail.attempts == 20 &&
          maximum.chip.log.size() == 20 && flags(full.detail.open), "chip exchange limit");

    Rig conflict(p);
    conflict.chip.fault(10).corruptReply = 0x00010040;
    const auto wrong = conflict.run(S::Chip);
    check(wrong.detail.code == C::Invalidated && wrong.key == 0x45 &&
          wrong.lastCommand == 0x00010040 && flags(wrong.detail.open,true,true) &&
          conflict.chip.log.size() == 10 && !conflict.chip.drivingReset(), "stop on mismatched CMD");

    // One extra READY poll exactly consumes this exclusive budget.
    Rig rig(p);
    const auto size = p.direct() ? 7 : p.map.part == 0x9252 ? 8 : 9;
    const auto bytes = 42 + 11 * size;
    const auto until = rig.chip.bus.nowUs + 80'001 + (bytes + 4) / 5;
    auto r = rig.op.start(S::Chip,until,2);
    for (int i = 0; i < 16 && r.detail.code == C::Pending; ++i) {
        if (r.checkAfterUs) {
            rig.chip.readyLowReads = 1;
            rig.chip.bus.nowUs = *r.checkAfterUs;
        }
        r = rig.op.check();
    }
    check(r.detail.code == C::Deadline && r.detail.phase == P::HwCfg &&
          flags(r.detail.open,true,true) && rig.chip.log.size() == 16,
          "hold still counts against total wire budget after release");
}

void publicationAndRecovery(Part p) {
    // Fault after a complete exchange, during the final publication sample.
    for (auto scope : scopes) {
        const bool chip = scope == S::Chip;
        const bool phy = scope == S::PhyA || scope == S::PhyB;
        for (bool atLaunch : {true,false}) {
            Rig rig(p);
            const auto call = atLaunch ? (chip ? 13u : phy ? 4u : 3u) : chip ? 16u : phy ? 5u : 6u;
            unsigned samples{};
            rig.chip.hooks.observing = [&] {
                if (rig.chip.log.size() == call && ++samples == 2) rig.chip.bus.nowUs = deadline;
            };
            const auto r = rig.run(scope);
            rig.chip.hooks.observing = {};
            check(r.detail.code == C::Deadline && r.detail.attempt.deadlineAfterReturn &&
                  !r.detail.attempt.lateReturn() && r.detail.attempts == call && !r.sample &&
                  flags(r.detail.open,chip,true) && rig.owner.state() == A::Uncertain,
                  "publication expiry cannot confirm a reset");
        }
        Rig low(p);
        low.chip.readyLowReads = 1;
        const auto d = low.run(scope).detail;
        check(d.code == C::NotReady && d.phase == P::HwCfg && flags(d.open) &&
              d.attempts == 2 && low.chip.log.size() == 2, "no write while READY low");
    }

    for (unsigned call : {5u,9u,13u}) {
        Rig interrupted(p);
        interrupted.chip.fault(call).loseAfter = 0;
        const auto r = interrupted.run(S::Chip);
        check(r.detail.code == C::LengthMismatch && flags(r.detail.open,true,true) &&
              r.key == (call == 5 ? 0x52 : call == 9 ? 0x45 : 0x53) &&
              interrupted.owner.startup(deadline,{2,1,1}).detail.code == C::Invalidated &&
              interrupted.chip.log.size() == call, "key interruption stays closed");
        interrupted.chip.bus.advance(80'000);
        interrupted.chip.reset();
        check(interrupted.owner.notify(OwnerEvent::ExternalReset) &&
              interrupted.owner.startup(deadline,{2,1,1}).detail.code == C::Success &&
              interrupted.chip.core[0x41] == 0, "external reset clears key uncertainty");
    }

    Rig stage(p);
    stage.chip.core[0x140] = 0x80;
    const auto prior = stage.chip.core[0xF80];
    stage.chip.fault(2).loseAfter = 0;
    const auto failed = stage.owner.writeUserRam(0,1,0x33,deadline,1).detail;
    check(failed.phase == P::CsrStage && flags(failed.open,false,true) &&
          stage.owner.startup(deadline,{2,1,1}).detail.code == C::Success &&
          stage.owner.readUserRam(0,1,deadline,1).value == prior, "discard staged DATA");
}

void recovery(Part p) {
    for (auto event : {OwnerEvent::PowerLoss, OwnerEvent::ExternalReset, OwnerEvent::BusLoss}) {
        Rig rig(p);
        auto& c = rig.owner;
        check(c.notify(event) && c.state() == A::Closed &&
              c.startup(deadline,{2,1,1}).detail.code == C::Invalidated && rig.chip.log.empty(),
              "loss notification revokes old generation");
        rig.chip.reset();
        check(c.startup(deadline,{2,1,1}).detail.code == C::Success, "owner recovery");
        check(rig.op.start(S::Digital,deadline,2).detail.code == C::Pending, "before interruption");
        check(rig.op.check().detail.code == C::Pending, "reset issued");
        rig.chip.reset();
        const auto n = rig.chip.log.size();
        const auto d = rig.op.check().detail;
        check(d.code == C::Invalidated && d.attempt.generationChanged && flags(d.open,false,true) &&
              rig.op.check().detail.code == C::InvalidRequest && rig.chip.log.size() == n,
              "no resumed reset after external event");
    }

    // Reconstruct just the host. A surviving engine must not be overwritten.
    Rig rig(p);
    auto& chip = rig.chip;
    chip.core[0x140] = 0x80;
    {
        Controller::UserRam op(rig.owner);
        chip.stuck = true;
        const auto d = op.startWrite(0,1,0x33,deadline,1).detail;
        check(d.code == C::Pending && flags(d.open,true,true), "abandoned write");
    }
    check(rig.owner.state() == A::Uncertain && chip.busy(), "host lost");
    Controller reboot(chip.port(), p.profile(), p.board());
    auto d = reboot.startup(deadline,{2,1,1}).detail;
    check(d.code == C::Busy && d.phase == P::CsrIdle && flags(d.open,true) &&
          d.attempts == 4 && chip.log.size() == 7 && chip.busy(), "restart stops before DATA");
    chip.reset();
    check(reboot.notify(OwnerEvent::ExternalReset) &&
          reboot.startup(deadline,{2,1,1}).detail.code == C::Success &&
          reboot.readUserRam(0,1,deadline,1).value != 0x33, "external reset, no replay");

    Rig ambiguous(p);
    ambiguous.chip.core[0x140] = 0x80;
    ambiguous.chip.fault(3).loseAfter = 0;
    d = ambiguous.owner.writeUserRam(0,1,0x39,deadline,1).detail;
    check(flags(d.open,true,true) && d.code == C::LengthMismatch, "lost write");
    ambiguous.chip.advanceCsr(ambiguous.chip.log.back());
    check(ambiguous.owner.startup(deadline,{1,1,1}).detail.code == C::Success &&
          ambiguous.owner.readUserRam(0,1,deadline,1).value == 0x39, "idle then verify, no repeat");

    Bus bus;
    ChipModel one(p.map,bus), two(p.map,bus);
    Controller a(one.port(),p.profile(),p.board()), b(two.port(),p.profile(),p.board());
    check(a.startup(deadline,{1,1,1}).detail.code == C::Success &&
          b.startup(deadline,{1,1,1}).detail.code == C::Success, "two ready");
    one.fault(one.log.size() + 3).releaseAfter = 7;
    Controller::Reset reset(a);
    check(reset.start(S::Digital,deadline,2).detail.code == C::Pending, "shared bus guard");
    d = reset.check().detail;
    check(d.code == C::CleanupError && flags(d.open,false,true,true) &&
          bus.selected == &one && b.state() == A::Ready, "hold all traffic");
    one.release();
    check(b.readUserRam(0,1,deadline,1).detail.code == C::Success, "other chip still ready");
    one.reset();
    check(a.startup(deadline,{2,1,1}).detail.code == C::Success, "released and externally reset");
    {
        Controller::Reset abandoned(a);
        check(abandoned.start(S::Chip,deadline,2).detail.code == C::Pending &&
              abandoned.check().detail.code == C::Pending, "abandon first key");
    }
    check(a.state() == A::Uncertain && a.startup(deadline,{2,1,1}).detail.code == C::Invalidated &&
          b.state() == A::Ready, "abandonment revokes only its binding");
}
// The driver sees whole microseconds and the CS edges fall in between.
struct FineClock {
    ChipModel& chip;
    SpiPort inner;
    std::int64_t ns{};
    std::vector<std::int64_t> falls, rises;
    std::int64_t wireNs{}, sampleNs{};

    static SpiObservation observe(void* p) {
        auto& self = *static_cast<FineClock*>(p);
        self.ns += self.sampleNs;
        self.chip.bus.nowUs = self.ns / 1000;
        return self.inner.observe(self.inner.context);
    }
    static SpiTransfer exchange(void* p, const Byte* tx, Byte* rx, std::size_t n, std::int64_t until) {
        auto& self = *static_cast<FineClock*>(p);
        self.falls.push_back(self.ns);
        const auto result = self.inner.exchange(self.inner.context,tx,rx,n,until);
        self.ns += self.wireNs * static_cast<std::int64_t>(n);
        self.rises.push_back(self.ns);
        self.ns += 60; // 50 ns minimum between CS sessions.
        return result;
    }
    SpiPort port() { return {this,inner.maxBytes,observe,exchange}; }
};

void physicalHold(Part p) {
    for (std::int64_t phase = 0; phase < 1000; phase += 10) {
        ChipModel chip(p.map);
        chip.elapsed = 0;
        const auto profile = p.profile();
        // Direct writes wait two microsecond ticks within a few samples.
        const std::int64_t sample = p.direct() ? 700 : 30;
        FineClock clock{chip,chip.port(),1'000'000+phase,{},{},8'000'000'000LL / profile.clockHz,sample};
        Controller owner(clock.port(),profile,p.board());
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "fine clock startup");
        Controller::Reset op(owner);
        auto r = op.start(S::Chip,deadline,3);
        while (r.detail.code == C::Pending && !r.checkAfterUs) r = op.check();
        check(r.checkAfterUs && chip.drivingReset(), "fine clock hold");
        if (!r.checkAfterUs) return;
        const auto due = *r.checkAfterUs * 1000;
        const auto frames = clock.falls.size();
        clock.ns = due - sample - 1;
        r = op.check();
        check(r.detail.code == C::Pending && clock.falls.size() == frames, "early by one nanosecond");
        clock.ns = due - sample;
        r = op.check();
        check(clock.falls.size() == frames + 1 &&
              clock.falls[frames] - clock.rises[frames-1] >= 80'000'000, "80 ms between the CS edges");
        while (r.detail.code == C::Pending) r = op.check();
        check(r.detail.code == C::Success, "recovery after the hold");
    }
}
} // namespace

int main() {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    for (auto p : directParts<Part>) {
        eachRate(p,[](Part q) {
            for (auto scope : scopes) frames(q,q.rate.hz,scope);
        });
        for (auto scope : scopes) {
            for (auto hz : {10000000u,12000000u}) frames(p,hz,scope);
            faults(p,scope);
        }
        refusalsAndBounds(p);
        physicalHold(p);
        phyAdmission(p);
    }
#endif
    for (auto p : {Part{Device::Lan9252,compat52}, Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        for (auto scope : scopes) {
            for (auto hz : {20'000'000u,30'000'000u,30'000'001u,40'000'000u,80'000'000u})
                frames(p,hz,scope);
            faults(p,scope);
        }
        refusalsAndBounds(p);
        physicalHold(p);
        phyAdmission(p);
        admission(p);
        publicationAndRecovery(p);
        recovery(p);
    }
    std::printf("Controller %zu bytes, Reset %zu bytes, failures %u\n",
                sizeof(Controller), sizeof(Controller::Reset), failures);
    return failures ? 1 : 0;
}
