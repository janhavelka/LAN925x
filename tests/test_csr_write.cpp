#include <LAN925x/Controller.h>
#include "ControllerSession.h"
#include "FieldAccess.h"
#include "support/ChipModel.h"

#include <cstdio>
#include <type_traits>

namespace lan925x {
struct ControllerTest {
    using Access = Controller::Session;
};
} // namespace lan925x

namespace {
using namespace lan925x;
using namespace fixture;
using A = AccessState;
using C = OperationCode;
using P = OperationPhase;
using Op = Operation;
constexpr std::int64_t deadline = 100000;
static_assert(!std::is_copy_constructible_v<Controller::UserRam> &&
              !std::is_move_constructible_v<Controller::UserRam>);

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok && ++failures <= 12) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (map.part != 0x9252) b.spiConfiguration = 0;
        return b;
    }
    SpiProfile profile(Word hz) const {
        return {device, SpiPdi::Compatibility, 0x1234, 3, hz, 80'000'000, true};
    }
};

struct Rig {
    ChipModel chip;
    Controller owner;
    explicit Rig(Part p, Word hz = 40'000'000)
        : chip(p.map), owner(chip.port(), p.profile(hz), p.board()) {
        chip.elapsed = 0;
        check(owner.startup(deadline, {1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
        chip.core[0x220] = 0x71;
        chip.changedManagers = 1;
    }
};

bool flags(const OpenConditions& o, bool outstanding = false, bool write = false, bool bus = false) {
    return o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == bus && !o.transferNotRetired && !o.fifoEngineActive &&
           !o.bufferPossiblyOpened;
}

// Independent wire images for the three possible core widths. All end at 0FFF.
void frames(Part p, Word hz) {
    Rig rig(p, hz);
    auto& chip = rig.chip;
    const bool first = p.map.part == 0x9252;
    const Byte end = first ? 0 : 255;
    const Bytes cmd = hz <= 30'000'000 ? Bytes{3,3,4,0,0,0,end} :
        first ? Bytes{11,3,4,0,0,0,0,0} : Bytes{11,3,4,4,0,0,0,0,0};
    auto data = cmd;
    data[2] = 0;
    struct Vector { Byte index, width; Word value, mask; Bytes stage, launch; };
    Controller::UserRam op(rig.owner);
    for (const auto& v : {
        Vector{127,1,0,0xFF,{2,3,0,0,0,0,0},{2,3,4,255,15,1,128}},
        Vector{126,2,0x1234,0xFFFF,{2,3,0,0x34,0x12,0,0},{2,3,4,254,15,2,128}},
        Vector{124,4,0x89ABCDEF,0xFFFFFFFF,{2,3,0,0xEF,0xCD,0xAB,0x89},{2,3,4,252,15,4,128}}}) {
        chip.busyReads = 1;
        chip.log.clear();
        chip.bus.sessions = 0;
        const auto address = 0xF80u + v.index;
        auto expected = chip.core;
        for (unsigned i = 0; i < v.width; ++i) expected[address + i] = Byte(v.value >> (8 * i));
        auto w = op.startWrite(v.index, v.width, v.value, deadline, 2);
        for (unsigned i = 3; i <= 4; ++i) {
            check(w.detail.code == C::Pending && w.detail.attempts == i &&
                  flags(w.detail.open, true, true) && chip.busy() && !w.value &&
                  rig.owner.state() == A::Validating, "pending through busy, no early confirmation");
            w = op.check();
        }
        check(w.detail.code == C::Success && w.detail.phase == P::CsrWait &&
              w.detail.operation == Op::UserRamWrite && w.detail.offset == 0x304 &&
              w.detail.attempts == 5 && w.detail.sent == 14 + 3 * cmd.size() &&
              w.detail.received == w.detail.sent && flags(w.detail.open) && !w.value &&
              w.target && w.target->path == RegisterPath::EscCsr && w.target->address == address &&
              w.target->widthBytes == v.width && w.mask == v.mask &&
              w.lastCommand == ((Word{v.width} << 16) | address) &&
              chip.core == expected && chip.changedManagers == 1, "confirmed write, neighbors preserved");
        auto r = op.startRead(v.index, v.width, deadline, 2);
        check(r.detail.code == C::Pending && r.detail.attempts == 2, "read launched");
        r = op.check();
        check(r.detail.code == C::Pending && r.detail.attempts == 3, "read busy");
        r = op.check();
        check(r.detail.operation == Op::UserRamRead && r.detail.code == C::Success &&
              r.value == v.value && r.mask == v.mask && r.detail.sent == 7 + 4 * cmd.size() &&
              r.detail.received == r.detail.sent && flags(r.detail.open) && chip.core == expected &&
              rig.owner.state() == A::Ready, "readback low bytes");
        auto read = v.launch;
        read.back() = 192;
        const Bytes wire[]{cmd, v.stage, v.launch, cmd, cmd, cmd, read, cmd, cmd, data};
        check(chip.bus.sessions == 10 && chip.log.size() == 10, "exact CS count");
        if (chip.log.size() != 10) continue;
        for (unsigned i = 0; i < 10; ++i) {
            const auto& s = chip.log[i];
            check(s.requested == wire[i] && s.miso.size() == wire[i].size() &&
                  s.reported.received == wire[i].size() && s.clocked == wire[i].size() &&
                  s.error == Error::None && s.released && s.deadline == deadline &&
                  s.staged == (i == 1) && s.launched == (i == 2 || i == 6) &&
                  s.coreWrite == (i == 4) && s.coreRead == (i == 8) &&
                  s.coreBytesWritten == (i == 4 ? v.width : 0) && !s.acknowledged, "wire and effect");
        }
    }

    // Equality with the rounded minimum is too late, even with a frozen clock.
    for (bool merge : {false,true}) {
        const auto bytes = 14 + 2 * cmd.size() + (merge ? 7 + 3 * cmd.size() : 0);
        const auto us = static_cast<std::int64_t>((bytes * 8'000'000ULL + hz - 1) / hz);
        chip.busyReads = 0;
        chip.log.clear();
        chip.core[0xF82] = 0x34;
        chip.core[0xF83] = 0x12;
        for (int extra : {0,1}) {
            const auto w = rig.owner.writeUserRam(2, 2, 0x50, chip.bus.nowUs + us + extra,
                                                  1, merge ? 0xF0 : 0xFFFF);
            check(w.detail.code == (extra ? C::Success : C::Deadline) &&
                  w.detail.sent == (extra ? bytes : 0) && w.detail.received == w.detail.sent &&
                  chip.log.size() == (extra ? (merge ? 8u : 4u) : 0u), "full deadline reservation");
        }
        check(rig.owner.readUserRam(2,2,deadline,1).value == (merge ? 0x1254 : 0x50),
              "masked word preserves only unselected bits");
    }
}

void refusals(Part p) {
    Rig rig(p);
    auto& c = rig.owner;
    unsigned samples{};
    rig.chip.hooks.observing = [&] { ++samples; };
    for (std::size_t i = 0; i <= 129; ++i) {
        for (std::size_t n = 0; n <= 5; ++n) {
            if ((n == 1 || n == 2 || n == 4) && !(i % n) && i + n <= 128) continue;
            check(c.writeUserRam(i,n,0,deadline,1).detail.code == C::InvalidRequest &&
                  c.readUserRam(i,n,deadline,1).detail.code == C::InvalidRequest, "invalid span");
        }
    }
    check(c.writeUserRam(SIZE_MAX,1,1,deadline,1).detail.code == C::InvalidRequest &&
          c.writeUserRam(0,SIZE_MAX,1,deadline,1).detail.code == C::InvalidRequest &&
          c.writeUserRam(0,1,0,deadline,0).detail.code == C::InvalidRequest &&
          c.writeUserRam(0,1,0x100,deadline,1).detail.code == C::InvalidRequest &&
          c.writeUserRam(0,1,1,deadline,1,2).detail.code == C::InvalidRequest &&
          c.writeUserRam(0,2,0,deadline,1,0x10000).detail.code == C::InvalidRequest &&
          c.writeUserRam(0,4,0,deadline,1,0).detail.code == C::InvalidRequest, "bad value or mask");
    using D = detail::Direction;
    using O = detail::FieldOwner;
    const auto ram = detail::fieldRule(p.device,SpiPdi::Compatibility,EscRegister::UserRam,0);
    check(!ram.permits(O::UserRam,static_cast<D>(9),RegisterPath::EscCsr,1,255) &&
          !ram.permits(O::UserRam,D::Read,RegisterPath::EscCsr,1,1) &&
          !ram.permits(O::UserRam,D::Write,RegisterPath::System,1,255), "wrong direction or route");
    ControllerTest::Access access(c, deadline);
    for (Word a : {0x10u,0x12u,0x100u,0x110u,0x120u,0x130u,0x134u,0x200u,0x204u,0x210u,0x220u}) {
        const Word width = a == 0x100 || a == 0x204 || a == 0x220 ? 4 : 2;
        check(access.startCore({a,width,1},1,detail::csrMask(width)).detail.code == C::InvalidRequest,
              "no generic DL, station, AL or network event writes");
    }
    for (Word a : {0x400u,0x410u,0x420u,0x440u,0x442u,0x443u}) {
        const Word width = a >= 0x442 ? 1 : 2;
        check(access.startCore({a,width,0},1,detail::csrMask(width)).detail.code == C::InvalidRequest,
              "no generic watchdog programming, acknowledgement or counter clear");
    }
    for (Word a : {0x900u,0x904u,0x908u,0x910u,0x914u,0x918u,0x91Cu,0x92Cu,
                   0x932u,0x990u,0x994u,0x998u,0x99Cu,0x9A0u,0x9A4u,0x9F0u,0x9F8u,0x9FCu,
                   0x9B0u,0x9B4u,0x9B8u,0x9BCu,0x9C0u,0x9C4u,0x9C8u,0x9CCu}) {
        const Word width = a == 0x932 ? 2 : 4;
        check(access.startCore({a,width,0},1,detail::csrMask(width)).detail.code == C::InvalidRequest,
              "no generic DC capture, comparison or diagnostic writes");
    }
    for (Word a : {0x120u,0x140u,0x220u,0x304u,0x440u,0x502u,0x600u,0x60Cu,
                   0x804u,0x806u,0x807u,0x9A8u,0x9A9u,0x9AEu,0x9AFu,0xF10u,0xF7Fu,0x1000u}) {
        check(access.startCore({a,1,1},1,1).detail.code == C::InvalidRequest, "no generic merge");
    }
    check(access.startCore({0xF80,1},1,1).detail.code == C::InvalidRequest &&
          access.startCore({0xF80,1,0},1).detail.code == C::InvalidRequest &&
          !samples && rig.chip.log.empty(), "direction mismatch silent");
    ++rig.chip.generation;
    const auto r = c.writeUserRam(0,1,1,deadline,1);
    check(r.detail.code == C::Invalidated && r.detail.attempt.generationChanged &&
          flags(r.detail.open) && c.state() == A::Closed && rig.chip.log.empty(), "old generation");
}

void startupGate(Part p) {
    Rig rig(p);
    auto& chip = rig.chip;
    auto& c = rig.owner;
    chip.core[0x140] = 0x82;
    check(c.startup(deadline,{1,1,1}).detail.code == C::ConfigurationMismatch, "failed revalidation");
    const auto count = chip.log.size();
    unsigned samples{};
    chip.hooks.observing = [&] { ++samples; };
    check(c.writeUserRam(0,1,1,deadline,1).detail.code == C::NotReady &&
          c.readUserRam(0,1,deadline,1).detail.code == C::NotReady &&
          !samples && chip.log.size() == count, "failed startup cannot stage");
    chip.core[0x140] = 0x80;
    check(c.probeHost(deadline,1).matched() &&
          c.writeUserRam(0,1,1,deadline,1).detail.code == C::NotReady, "probe cannot unlock");
    chip.log.clear();
    check(c.startup(deadline,{1,1,1}).detail.code == C::Success, "revalidate");
    bool first = true;
    for (const auto& s : chip.log) {
        if (s.requested[0] != 2) continue;
        check(!s.staged && s.launched && s.requested.back() == 0xC0, "only read commands");
        if (first) check(s.requested == Bytes{2,3,4,0x40,1,1,192}, "first write checks PDI");
        first = false;
    }
    chip.log.clear();
    check(!first && c.writeUserRam(0,1,1,deadline,1).detail.code == C::Success &&
          chip.log.size() == 4 && chip.log[1].staged, "first DATA only after startup");
}

void indistinguishable(Part p) {
    // After six complete bytes the high CMD byte never arrives.
    // At seven bytes the device can execute, even with no reported progress.
    for (bool accepted : {false,true}) {
        Rig rig(p);
        auto& chip = rig.chip;
        chip.core[0xFFF] = 0xA7;
        chip.fault(3).stopAfter = accepted ? 7 : 6;
        chip.fault(3).report = SpiTransfer{0,0,-5,0,ClockActivity::Unknown};
        auto w = rig.owner.writeUserRam(127,1,0x35,deadline,2);
        Session completion;
        chip.advanceCsr(completion);
        const auto& d = w.detail;
        check(d.code == C::TransferError && d.phase == P::CsrLaunch && d.offset == 0x304 &&
              d.nativeError == -5 && !d.cleanupError && d.attempts == 3 && !d.attempt.sent &&
              !d.attempt.received && flags(d.open,true,true) && !w.value &&
              rig.owner.state() == A::Uncertain && chip.log.back().released &&
              chip.log.back().launched == accepted && completion.coreWrite == accepted &&
              chip.core[0xFFF] == (accepted ? 0x35 : 0xA7), "same report, opposite outcomes");
        check(rig.owner.writeUserRam(127,1,0x35,deadline,2).detail.code == C::NotReady &&
              chip.log.size() == 3 && chip.bus.sessions == 3, "no replay");
    }
    Rig lost(p);
    lost.chip.fault(4).loseAfter = 0;
    const auto w = lost.owner.writeUserRam(127,1,0x35,deadline,2);
    check(w.detail.code == C::LengthMismatch && flags(w.detail.open,true,true) &&
          w.detail.phase == P::CsrWait && lost.owner.state() == A::Uncertain &&
          lost.chip.log.size() == 4 && lost.chip.log.back().coreWrite &&
          lost.chip.core[0xFFF] == 0x35 && !lost.chip.busy(), "accepted, lost final reply");
}

void faults(Part p) {
    enum FaultKind { Refusal, Short, Late, Reset, Release, Combined };
    // Index in a four-frame write or the eight-frame masked operation.
    for (bool merge : {false,true}) {
        const unsigned base = merge ? 4u : 0u;
        for (unsigned i = 1; i <= base + 4; ++i) {
            for (auto fault : {Refusal, Short, Late, Reset, Release, Combined}) {
                Rig rig(p,20'000'000);
                auto& chip = rig.chip;
                auto& f = chip.fault(i);
                C code{};
                switch (fault) {
                case Refusal: f.refuse = true; code = C::TransferError; break;
                case Short: f.stopAfter = 6; code = C::LengthMismatch; break;
                case Late: f.lateAfter = 7; code = C::Deadline; break;
                case Reset: f.resetAfter = 7; code = C::Invalidated; break;
                case Release: f.releaseAfter = 7; code = C::CleanupError; break;
                case Combined:
                    f.report = SpiTransfer{7,0,-5,-6,ClockActivity::Possible};
                    f.releaseAfter = f.lateAfter = 7;
                    code = C::TransferError;
                    break;
                }
                const auto w = rig.owner.writeUserRam(0,1,2,deadline,2,merge ? 3 : 255);
                const auto& d = w.detail;
                const bool possible = fault != Refusal;
                const bool bus = fault == Release || fault == Combined;
                const bool readCmd = merge && i == 2 && possible;
                const bool stage = i == base + 2 && possible;
                const bool launch = i == base + 3 && possible;
                const bool poll = i == base + 4;
                const bool unresolved = readCmd || (merge && i == 3) || launch || poll;
                const P phases[]{P::CsrIdle,P::CsrLaunch,P::CsrWait,P::CsrData,
                                 P::CsrIdle,P::CsrStage,P::CsrLaunch,P::CsrWait};
                const auto phase = phases[i - 1 + (merge ? 0 : 4)];
                check(d.code == code && d.phase == phase && d.operation == Op::UserRamWrite &&
                      d.offset == (phase == P::CsrStage || phase == P::CsrData ? 0x300u : 0x304u) &&
                      d.attempts == i && d.attempt.deviceEffectPossible == possible &&
                      d.attempt.lateReturn() == (fault == Late || fault == Combined) &&
                      d.attempt.generationChanged == (fault == Reset) && !w.value &&
                      d.nativeError == (fault == Combined ? -5 : possible ? 0 : -9) &&
                      d.cleanupError == (bus ? -6 : 0) &&
                      flags(d.open,unresolved,readCmd || stage || launch || poll,bus),
                      "physical fault and independent obligations");
                if (merge && i == 5)
                    check(w.lastCommand == 0x40010F80u, "retain read CMD when next idle fails");
                const bool unstarted = i == 1 && !possible;
                check(chip.bus.sessions == (possible ? i : i - 1) &&
                      rig.owner.state() == (unstarted ? A::Ready : fault == Reset ? A::Closed : A::Uncertain),
                      "failure state");
                if (!unstarted)
                    check(rig.owner.writeUserRam(0,1,2,deadline,2).detail.code == C::NotReady,
                          "no repeat after failure");
                check(chip.log.size() == i && (fault == Reset || chip.core[0x220] == 0x71),
                      "no retry or unrelated clear");
            }
        }
    }
}

void ownership(Part p) {
    Rig rig(p), other(p);
    auto& chip = rig.chip;
    auto& c = rig.owner;
    chip.core[0xF80] = 0xA5;
    Controller::UserRam op(c);
    chip.hooks.selected = [&] {
        check(op.check().detail.code == C::Busy && !c.invalidate() &&
              c.writeUserRam(0,1,1,deadline,1).detail.code == C::Busy, "no reentry");
    };
    chip.busyReads = 1;
    auto w = op.startWrite(0,1,0x08,deadline,2,0x0F);
    for (unsigned n : {2u,3u,5u,8u,9u}) {
        check(w.detail.code == C::Pending && w.detail.attempts == n && !w.value &&
              flags(w.detail.open,n != 5,n >= 8) && !c.invalidate() &&
              c.readField(EscRegister::Type,deadline,1).detail.code == C::Busy &&
              op.startRead(0,1,deadline,1).detail.code == C::Busy, "exclusive across merge");
        if (n == 5) check(other.owner.writeUserRam(0,1,0x33,deadline,1).detail.code == C::Success,
                          "independent controller");
        w = op.check();
    }
    check(w.detail.code == C::Success && w.detail.attempts == 10 && w.mask == 15 &&
          chip.core[0xF80] == 0xA8 && other.chip.core[0xF80] == 0x33 &&
          chip.log.size() == 10 && chip.log[5].requested == chip.log[0].requested &&
          chip.log[6].requested == Bytes{2,3,0,0xA8,0,0,0} &&
          op.check().detail.code == C::InvalidRequest, "fresh idle and exact merged stage");
    chip.hooks.selected = {};
    {
        Controller::UserRam abandoned(c);
        check(abandoned.startWrite(0,1,0,deadline,2).detail.code == C::Pending, "abandon launch");
    }
    check(c.state() == A::Uncertain && chip.busy() &&
          c.writeUserRam(0,1,1,deadline,1).detail.code == C::NotReady, "abandon closes access");
}

void observations(Part p) {
    // At DATA completion and CMD admission the part has no new command.
    // After launch even a publication failure must retain both obligations.
    for (unsigned phase : {2u,3u,4u}) {
        for (bool reset : {false,true}) {
            Rig rig(p);
            auto& chip = rig.chip;
            unsigned observations{};
            chip.hooks.observing = [&] {
                if (chip.log.size() == phase && ++observations == 2) {
                    if (reset) ++chip.generation;
                    else chip.bus.nowUs = deadline;
                }
            };
            const auto w = rig.owner.writeUserRam(0,1,1,deadline,1);
            const auto& d = w.detail;
            check(d.code == (reset ? C::Invalidated : C::Deadline) &&
                  d.phase == (phase == 4 ? P::CsrWait : P::CsrLaunch) &&
                  d.attempt.deadlineAfterReturn == (!reset && phase != 2) &&
                  flags(d.open,phase != 2,phase != 2) && d.attempts == phase &&
                  chip.log.size() == phase && chip.log[1].staged &&
                  chip.busy() == (phase == 3) && chip.log.back().coreWrite == (phase == 4) &&
                  rig.owner.state() == (reset ? A::Closed : A::Uncertain),
                  "loss after staging, launch or final poll");
        }
    }
    Rig rig(p);
    rig.chip.fault(8).refuse = true; // Three host reads and one four-frame PDI read.
    const auto next = rig.owner.startup(deadline,{1,1,1});
    check(next.detail.code == C::TransferError && next.target && next.target->address == 0x141 &&
          !next.lastCommand, "a different field cannot inherit the last sample");
}

void engine(Part p) {
    Rig stale(p);
    auto port = stale.chip.port();
    const Byte previous[]{2,3,4,0x40,1,1,0xC0};
    Byte rx[7]{};
    stale.chip.busyReads = 1;
    (void)port.exchange(port.context,previous,rx,7,deadline);
    const auto busy = stale.owner.writeUserRam(0,1,1,deadline,1);
    check(busy.detail.code == C::Busy && busy.detail.phase == P::CsrIdle &&
          flags(busy.detail.open,true) && stale.owner.state() == A::Uncertain &&
          stale.chip.log.size() == 2 && !stale.chip.log.back().staged, "prior busy blocks DATA");
    for (Word echo : {0x40010F80u,0x00020F80u,0x00010F81u,0xC0010F80u,0x80010F80u}) {
        Rig rig(p);
        rig.chip.fault(4).corruptReply = echo;
        const auto r = rig.owner.writeUserRam(0,1,0,deadline,1);
        check(r.detail.code == (echo == 0x80010F80 ? C::NotReady : C::Invalidated) &&
              r.lastCommand == echo && flags(r.detail.open,true,true) &&
              rig.owner.state() == A::Uncertain && rig.chip.log.size() == 4, "unresolved completion");
    }
    for (bool generation : {false,true}) {
        Rig rig(p);
        Controller::UserRam op(rig.owner);
        check(op.startWrite(0,1,1,deadline,1,1).detail.code == C::Pending &&
              op.check().detail.code == C::Pending, "merge read ended");
        if (generation) ++rig.chip.generation;
        else rig.chip.bus.nowUs = deadline;
        const auto r = op.check();
        check(r.detail.code == (generation ? C::Invalidated : C::Deadline) &&
              flags(r.detail.open) && r.lastCommand == 0x40010F80u &&
              rig.chip.log.size() == 4 && rig.owner.state() != A::Ready,
              "check before second command");
    }
}
} // namespace

int main() {
    for (Part p : {Part{Device::Lan9252,compat52}, Part{Device::Lan9253,compat53},
                   Part{Device::Lan9254,compat54}}) {
        for (Word hz : {20'000'000u,30'000'000u,30'000'001u,40'000'000u,80'000'000u}) frames(p,hz);
        refusals(p);
        startupGate(p);
        indistinguishable(p);
        faults(p);
        ownership(p);
        observations(p);
        engine(p);
    }
    return failures ? 1 : 0;
}
