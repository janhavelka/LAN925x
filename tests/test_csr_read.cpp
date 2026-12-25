#include "ControllerSession.h"
#include "support/ChipModel.h"

#include <cstdio>

namespace lan925x {
struct ControllerTest {
    using Session = Controller::Session;

    // Isolate one post-validation operation from the startup exchanges.
    static void ready(Controller& owner) {
        owner.last_ = owner.port_.observe(owner.port_.context);
        owner.state_ = AccessState::Ready;
    }
};
} // namespace lan925x

namespace {
using namespace lan925x;
using namespace fixture;
using detail::CoreRequest;
using detail::CoreReply;
using Access = ControllerTest::Session;
using C = OperationCode;
using P = OperationPhase;
using A = AccessState;

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", message);
    }
}

struct Part {
    Device device;
    Map map;
    SpiProfile profile(std::uint32_t hz) const {
        return {device, SpiPdi::Compatibility, 0x1234, 3, hz, 80'000'000, true};
    }
    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (map.part != 0x9252) b.spiConfiguration = 0;
        return b;
    }
};

struct Rig {
    ChipModel chip;
    Controller owner;
    Rig(Part part, std::uint32_t hz)
        : chip(part.map), owner(chip.port(), part.profile(hz), part.board()) {
        chip.elapsed = 0;
        ControllerTest::ready(owner);
    }
};

constexpr CoreRequest pdi{0x140, 1}, dl{0x110, 2}, event{0x220, 4};
constexpr std::int64_t deadline = 100;
CoreReply read(Controller& owner, CoreRequest field, std::uint16_t limit = 1) {
    Access access(owner, deadline);
    auto r = access.startCore(field, limit);
    for (unsigned i = 0; i < limit && r.detail.code == C::Pending; ++i)
        r = access.checkCore();
    return r;
}

bool flags(const OpenConditions& o, bool outstanding, bool write = false, bool release = false) {
    return o.csrCommandOutstanding == outstanding && o.writePossiblyCommitted == write &&
           o.busNotReleased == release && !o.transferNotRetired && !o.fifoEngineActive &&
           !o.bufferPossiblyOpened;
}

// Independent fixed-address vectors. One full duplex DWORD per CS.
void frames(Part part, std::uint32_t hz) {
    const bool first = part.map.part == 0x9252;
    const bool slow = hz <= 30'000'000;
    const Byte end = first ? 0 : 255;
    const Bytes cmd = slow ? Bytes{3,3,4,0,0,0,end} :
        first ? Bytes{11,3,4,0,0,0,0,0} : Bytes{11,3,4,4,0,0,0,0,0};
    const Bytes data = slow ? Bytes{3,3,0,0,0,0,end} :
        first ? Bytes{11,3,0,0,0,0,0,0} : Bytes{11,3,0,4,0,0,0,0,0};
    struct Vector { CoreRequest field; Bytes launch; Word value; };
    for (auto v : {Vector{pdi, {2,3,4,0x40,1,1,0xC0}, 0x80},
                   Vector{dl, {2,3,4,0x10,1,2,0xC0}, 0x1235},
                   Vector{{0xFFC,4}, {2,3,4,0xFC,15,4,0xC0}, 0x89ABCDEF},
                   Vector{{0xFFE,2}, {2,3,4,0xFE,15,2,0xC0}, 0x89AB},
                   Vector{{0xFFF,1}, {2,3,4,0xFF,15,1,0xC0}, 0x89}}) {
        Rig rig(part, hz);
        auto& chip = rig.chip;
        chip.core[0x110] = 0x35;
        chip.core[0x111] = 0x12;
        chip.core[0xFFC] = 0xEF;
        chip.core[0xFFD] = 0xCD;
        chip.core[0xFFE] = 0xAB;
        chip.core[0xFFF] = 0x89;
        chip.busyReads = 2;
        Access access(rig.owner, deadline);
        auto r = access.startCore(v.field, 3);
        check(r.detail.phase == P::CsrLaunch && chip.bus.sessions == 2 && chip.busy(),
              "idle and one launch");
        for (unsigned i = 0; i < 3; ++i) {
            check(r.detail.code == C::Pending && flags(r.detail.open, true) && !r.value &&
                  chip.bus.sessions == 2 + i && rig.owner.state() == A::Validating,
                  "one poll per check, exclusive while pending");
            r = access.checkCore();
        }
        const auto& d = r.detail;
        check(d.operation == Operation::CoreRead && d.phase == P::CsrData &&
              d.space == RegisterPath::System && d.offset == 0x300 && d.code == C::Success &&
              r.field.address == v.field.address && r.field.width == v.field.width &&
              r.value == v.value && flags(d.open, false) && d.attempts == 6 &&
              d.sent == 7 + 5 * cmd.size() && d.received == d.sent &&
              !chip.busy() && rig.owner.state() == A::Ready, "only valid low bytes");
        check(chip.log.size() == 6 && chip.bus.sessions == 6, "bounded CS count");
        if (chip.log.size() != 6) continue;
        for (unsigned i = 0; i < 6; ++i) {
            const auto& s = chip.log[i];
            const auto& tx = i == 1 ? v.launch : i == 5 ? data : cmd;
            check(s.requested == tx && s.clocked == tx.size() && s.miso.size() == tx.size() &&
                  s.reported.received == tx.size() && s.deadline == deadline && s.released &&
                  s.error == Error::None && !s.coreWrite && !s.staged && s.launched == (i == 1) &&
                  s.completed == (i == 4) && s.coreRead == (i == 4), "exact frame and effect");
        }
        check(chip.log[4].csrAddress == v.field.address && chip.log[4].csrWidth == v.field.width,
              "no widening or alignment shift");
    }

    // Exclusive wire budget for three reads and a seven-byte write.
    const auto minimum = static_cast<std::int64_t>(((3 * cmd.size() + 7) * 8'000'000ULL + hz - 1) / hz);
    for (int extra : {0, 1}) {
        Rig rig(part, hz);
        Access access(rig.owner, rig.chip.bus.nowUs + minimum + extra);
        auto r = access.startCore(pdi, 1);
        if (extra) r = access.checkCore();
        check(r.detail.code == (extra ? C::Success : C::Deadline) &&
              rig.chip.bus.sessions == (extra ? 4u : 0u), "reserve the whole minimum sequence");
    }
}

void refusals(Part part) {
    Rig rig(part, 40'000'000);
    unsigned samples{};
    rig.chip.hooks.observing = [&] { ++samples; };
    for (auto field : {CoreRequest{0,0}, {0,3}, {0,5}, {0x111,2}, {0x111,4}, {0x112,4},
                       {0xFFF,2}, {0xFFE,4}, {0x1000,1}, {0x2000,4}, {0x10000,1},
                       {UINT32_MAX,1}, {0,UINT32_MAX}, {0x140,1,0},
                       // Low 16 bits alone would look like a legal width.
                       {0,0x10001u}, {0,0x10002u}, {0,0x10004u}}) {
        const auto r = read(rig.owner, field);
        check(r.detail.code == C::InvalidRequest && !r.value && !r.detail.attempts,
              "invalid span or write");
    }
    check(read(rig.owner, pdi, 0).detail.code == C::InvalidRequest, "zero poll limit");
    auto profile = part.profile(20'000'000);
    Controller closed(rig.chip.port(), profile, part.board());
    check(read(closed, pdi).detail.code == C::NotReady, "closed");
    profile.pdi = SpiPdi::Direct;
    Controller direct(rig.chip.port(), profile, part.board());
    check(read(direct, pdi).detail.code == C::InvalidRequest &&
          !direct.probeHost(deadline, 1).matched(), "no compatibility command for direct map");
    check(!samples && rig.chip.log.empty(), "no callbacks for bad requests");
}

void validation(Part part) {
    ChipModel chip(part.map);
    Controller owner(chip.port(), part.profile(40'000'000), part.board());
    Access access(owner, deadline, 1);
    check(access.startCore(pdi, 1).detail.code == C::InvalidRequest, "no read before validation");
    auto* recipe = access.validation();
    unsigned samples{};
    chip.hooks.observing = [&] { ++samples; };
    check(recipe && access.startCore(dl, 1).detail.code == C::InvalidRequest &&
          access.startCore({0x140,2}, 1).detail.code == C::InvalidRequest &&
          access.startCore({0x140,1,0}, 1).detail.code == C::InvalidRequest &&
          !samples && chip.log.size() == 3, "only next recipe field");
    check(access.startCore(pdi, 1).detail.code == C::Pending &&
          access.finish().status == ProbeStatus::Busy && !access.validation(),
          "cannot release or restart validation during command");
    const auto first = access.checkCore();
    check(first.value == 0x80 && first.detail.attempts == 7 && recipe &&
          recipe->result().value == 0x80 && recipe->next() && recipe->next()->address == 0x141,
          "live observation advances the private recipe");
    check(access.startCore(pdi, 1).detail.code == C::InvalidRequest &&
          chip.log.size() == 7, "no repeated field");
    check(access.startCore({0x141,1}, 1).detail.code == C::Pending, "next byte");
    ++chip.generation;
    const auto r = access.checkCore();
    check(!r.value && r.detail.code == C::Invalidated && r.detail.attempts == 9 &&
          flags(r.detail.open, true) && chip.log.size() == 9, "no poll after reset");
    const auto end = access.finish();
    check(!end.matched() && !end.value && owner.state() == A::Closed,
          "failed validation cannot republish the earlier host ID");
}

void interruption(Part part) {
    // AN1995 pp. 8-9. A notification after CMD must not replace the AL
    // Control result with AL Event, even after BUSY has cleared.
    for (bool expire : {false, true}) {
        Rig rig(part, 40'000'000);
        auto& chip = rig.chip;
        chip.core[0x220] = 0x41;
        Access access(rig.owner, deadline);
        const auto start = access.startCore({0x120,2}, 1);
        check(start.detail.code == C::Pending && chip.log.size() == 2 &&
              chip.log.back().requested == Bytes{2,3,4,0x20,1,2,0xC0}, "AL Control launched");
        fixture::Session effect;
        chip.advanceCsr(effect);
        check(effect.acknowledged == 1 && chip.core[0x220] == 0x40 && !chip.busy(),
              "AL acknowledgement can precede retrieval");
        const auto nested = [&] {
            check(read(rig.owner, event).detail.code == C::Busy &&
                  access.startCore(event, 1).detail.code == C::Busy &&
                  rig.owner.probeHost(deadline, 1).status == ProbeStatus::Busy &&
                  !rig.owner.invalidate(), "no second request or invalidation");
        };
        nested();
        check(chip.log.size() == 2, "pending ownership spans CS sessions");
        if (expire) chip.bus.nowUs = deadline;
        chip.hooks.selected = [&] {
            nested();
            check(access.checkCore().detail.code == C::Busy, "no recursive check");
        };
        auto r = access.checkCore();
        chip.hooks.selected = {};
        if (expire) {
            check(!r.value && r.detail.code == C::Deadline && flags(r.detail.open, true) &&
                  rig.owner.state() == A::Uncertain && read(rig.owner, event).detail.code == C::NotReady &&
                  chip.log.size() == 2, "timeout cannot consume DATA or service another read");
        } else {
            check(r.value == 1 && chip.log.size() == 4 && read(rig.owner, event).value == 0x40 &&
                  chip.log.size() == 8 && chip.log[5].requested == Bytes{2,3,4,0x20,2,4,0xC0},
                  "original result first, then pending notification");
        }
    }
}

void busyAndStale(Part part) {
    Rig rig(part, 20'000'000);
    auto& chip = rig.chip;
    chip.stuck = true;
    const auto r = read(rig.owner, dl, 3);
    check(r.detail.code == C::NotReady && flags(r.detail.open, true) && !r.value &&
          r.lastCommand == 0xC0020110 && chip.bus.sessions == 5 && chip.busy() &&
          rig.owner.state() == A::Uncertain, "stuck busy with frozen time stops after three polls");
    // Simulate a different host lifetime with an engine still running.
    ControllerTest::ready(rig.owner);
    auto idle = read(rig.owner, pdi);
    check(idle.detail.code == C::Busy && idle.detail.phase == P::CsrIdle &&
          flags(idle.detail.open, true) && chip.bus.sessions == 6 && !chip.log.back().launched &&
          idle.lastCommand == 0xC0020110, "pre-existing busy never overwritten");
    for (Word echo : {0u, 0x40010141u, 0x40020140u, 0x00010140u, 0x7FF90140u}) {
        Rig other(part, 20'000'000);
        other.chip.fault(3).corruptReply = echo;
        const auto sample = read(other.owner, pdi);
        const bool same = echo == 0x7FF90140u;
        check(sample.lastCommand == echo && sample.detail.code == (same ? C::Success : C::Invalidated) &&
              sample.value.has_value() == same && flags(sample.detail.open, !same) &&
              other.chip.bus.sessions == (same ? 4u : 3u), "ignore reserved bits only");
    }
    // The next poll would match and clear BUSY. A conflicting first
    // sample already calls ownership into question, even while busy.
    for (Word echo : {0xC0020110u, 0xC0010141u, 0xC0020140u, 0x80010140u, 0xFFF90140u}) {
        Rig other(part, 40'000'000);
        other.chip.busyReads = 1;
        other.chip.fault(3).corruptReply = echo;
        Access access(other.owner, deadline);
        check(access.startCore(pdi, 2).detail.code == C::Pending, "launch before busy echo");
        const auto poll = access.checkCore();
        const bool same = echo == 0xFFF90140u;
        check(poll.lastCommand == echo && poll.detail.phase == P::CsrWait &&
              poll.detail.code == (same ? C::Pending : C::Invalidated) &&
              !poll.value && flags(poll.detail.open, true) && other.chip.bus.sessions == 3 &&
              other.chip.busy(), "verify busy command identity before another poll");
        const auto next = access.checkCore();
        if (same) {
            check(next.value == 0x80 && other.chip.bus.sessions == 5,
                  "reserved bits during busy do not prevent completion");
        } else {
            check(!next.value && other.owner.state() == A::Uncertain &&
                  read(other.owner, dl).detail.code == C::NotReady && other.chip.log.size() == 3,
                  "no further poll, DATA or relaunch after a conflicting busy sample");
        }
    }
    Rig abandoned(part, 20'000'000);
    {
        Access access(abandoned.owner, deadline);
        check(access.startCore(pdi, 1).detail.code == C::Pending, "pending before abandonment");
    }
    check(abandoned.owner.state() == A::Uncertain && !read(abandoned.owner, pdi).value &&
          abandoned.chip.bus.sessions == 2, "abandonment closes access");
}

void faults(Part part, std::uint32_t hz) {
    const std::size_t n = hz == 20'000'000 ? 7u : part.map.part == 0x9252 ? 8u : 9u;
    const P phases[]{P::CsrIdle, P::CsrLaunch, P::CsrWait, P::CsrData};
    enum Failure { Refuse, Short, Lost, Late, Reset, Held, Combined, Unknown };
    for (unsigned i = 1; i <= 4; ++i) {
        for (auto fault : {Refuse, Short, Lost, Late, Reset, Held, Combined, Unknown}) {
            Rig rig(part, hz);
            auto& chip = rig.chip;
            auto& f = chip.fault(i);
            const auto width = i == 2 ? 7u : n;
            C code{};
            switch (fault) {
            case Refuse: f.refuse = true; code = C::TransferError; break;
            case Short: f.stopAfter = width - 1; code = C::LengthMismatch; break;
            case Lost: f.loseAfter = 0; code = C::LengthMismatch; break;
            case Late: f.lateAfter = width; code = C::Deadline; break;
            case Reset: f.resetAfter = width; code = C::Invalidated; break;
            case Held: f.releaseAfter = width; code = C::CleanupError; break;
            case Combined:
                f.resetAfter = f.releaseAfter = f.lateAfter = width;
                f.report = SpiTransfer{width, 0, -8, -6, ClockActivity::Possible};
                code = C::TransferError;
                break;
            case Unknown: f.report = SpiTransfer{0,0,-3,0}; code = C::TransferError; break;
            }
            const auto r = read(rig.owner, pdi);
            const auto& d = r.detail;
            const bool ambiguous = i == 2 && fault != Refuse;
            const bool release = fault == Held || fault == Combined;
            const bool silent = i == 1 && fault == Refuse;
            check(!r.value && d.phase == phases[i-1] && d.code == code && d.attempts == i &&
                  d.offset == (i == 4 ? 0x300u : 0x304u) && d.attempt.requested == width &&
                  d.deviceEffectPossible != silent && d.attempt.deviceEffectPossible == (fault != Refuse) &&
                  flags(d.open, ambiguous || i == 3, ambiguous, release), "failed stage and open flags");
            check(chip.log.size() == i && chip.bus.sessions == (fault == Refuse ? i-1 : i) &&
                  rig.owner.state() == (silent ? A::Ready : fault == Reset ? A::Closed : A::Uncertain),
                  "one attempt and correct terminal state");
            if (chip.log.size() != i) continue;
            const auto& s = chip.log.back();
            const auto before = (i-1) * n - (i > 2 ? n-7 : 0);
            check(d.sent == before + s.reported.sent && d.received == before + s.reported.received &&
                  d.nativeError == s.reported.nativeError && d.cleanupError == s.reported.cleanupError &&
                  d.attempt.generationChanged == (fault == Reset || fault == Combined) &&
                  d.attempt.lateReturn() == (fault == Late || fault == Combined),
                  "cumulative progress and independent faults");
            if (i == 2)
                check(s.launched == (fault != Refuse && fault != Short), "uncertain launch may differ");
            if (!silent) check(!read(rig.owner, pdi).value && chip.log.size() == i, "no replay");
            if (release) chip.release();
        }
    }
}

void boundaries(Part part) {
    // Frozen clock, opening sample, then before/after each exchange,
    // with an additional publication sample after launch and after DATA.
    for (unsigned at = 1; at <= 11; ++at) {
        for (int fault : {0, 1, 2}) {
            Rig rig(part, 40'000'000);
            auto& chip = rig.chip;
            unsigned samples{};
            chip.hooks.observing = [&] {
                if (++samples != at) return;
                if (fault == 0) ++chip.generation;
                if (fault == 1) chip.bus.nowUs = deadline;
                if (fault == 2) --chip.bus.nowUs;
            };
            const auto r = read(rig.owner, dl);
            const auto& d = r.detail;
            const unsigned count = at < 3 ? 0 : at < 5 ? 1 : at < 8 ? 2 : at < 10 ? 3 : 4;
            check(!r.value && d.code == (fault == 0 ? C::Invalidated :
                                         fault == 1 ? C::Deadline : C::ClockError) &&
                  d.attempts == count && chip.bus.sessions == count &&
                  d.open.csrCommandOutstanding == (at >= 5 && at <= 8) &&
                  d.attempt.deadlineAfterReturn == (fault == 1 && (at == 6 || at == 11)),
                  "generation and time checked at every boundary");
        }
    }
}

void reservations(Part part) {
    // At 20 MHz the four frames cost 11.2 us. After idle, the mandatory
    // write and two reads need 8.4 us. Neither rounded limit admits equality.
    Rig delayed(part, 20'000'000);
    delayed.chip.elapsed = 4;
    Access access(delayed.owner, delayed.chip.bus.nowUs + 13);
    const auto r = access.startCore(pdi, 1);
    check(r.detail.code == C::Deadline && r.detail.phase == P::CsrLaunch &&
          flags(r.detail.open, false) && delayed.chip.bus.sessions == 1 && !delayed.chip.busy(),
          "recheck the remaining wire time before launch");

    Rig frozen(part, 20'000'000);
    frozen.chip.stuck = true;
    Access bounded(frozen.owner, frozen.chip.bus.nowUs + 13);
    check(bounded.startCore(pdi, 2).detail.code == C::Pending &&
          bounded.checkCore().detail.code == C::Pending, "first poll and DATA fit");
    const auto timeout = bounded.checkCore();
    check(timeout.detail.code == C::Deadline && timeout.detail.phase == P::CsrWait &&
          flags(timeout.detail.open, true) && frozen.chip.bus.sessions == 3,
          "second poll cannot spend the reserved DATA time");

    // Same callback result, opposite device states. Neither permits replay.
    for (bool accepted : {false, true}) {
        Rig lost(part, 20'000'000);
        auto& f = lost.chip.fault(2);
        f.stopAfter = accepted ? 7 : 6;
        f.report = SpiTransfer{0,0,-3,0};
        const auto failed = read(lost.owner, pdi);
        check(failed.detail.code == C::TransferError && flags(failed.detail.open, true, true) &&
              failed.detail.sent == 7 && failed.detail.received == 7 &&
              lost.chip.busy() == accepted && !read(lost.owner, pdi).value &&
              lost.chip.bus.sessions == 2, "unknown launch cannot be repeated");
    }
}

void shared(Part part) {
    Bus bus;
    ChipModel chip(part.map, bus), other(part.map, bus);
    Controller one(chip.port(), part.profile(20'000'000), part.board());
    Controller two(other.port(), part.profile(20'000'000), part.board());
    ControllerTest::ready(one);
    ControllerTest::ready(two);
    chip.fault(2).releaseAfter = 7;
    const auto r = read(one, pdi);
    check(flags(r.detail.open, true, true, true) && bus.selected == &chip &&
          one.state() == A::Uncertain && two.state() == A::Ready && other.log.empty(),
          "stop shared traffic until release");
    chip.release();
    check(read(two, dl).value == 1 && other.log.size() == 4 && chip.log.size() == 2 &&
          one.state() == A::Uncertain, "second controller independent after release");
}
} // namespace

int main() {
    for (auto part : {Part{Device::Lan9252, compat52}, Part{Device::Lan9253, compat53},
                      Part{Device::Lan9254, compat54}}) {
        for (auto hz : {20'000'000u, 30'000'000u, 30'000'001u, 40'000'000u, 80'000'000u})
            frames(part, hz);
        refusals(part);
        validation(part);
        interruption(part);
        busyAndStale(part);
        faults(part, 20'000'000);
        faults(part, 40'000'000);
        boundaries(part);
        reservations(part);
        shared(part);
    }
    return failures ? 1 : 0;
}
