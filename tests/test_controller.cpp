#include <LAN925x/Controller.h>
#include "ControllerSession.h"
#include "support/ChipModel.h"

#include <cstdio>
#include <type_traits>

namespace lan925x {
// Only this test can supply in-memory fields between discovery and release.
struct ControllerTest {
    template<class Observe>
    static ProbeResult startup(Controller& owner, Observe observe) {
        Controller::Session session(owner, 100, 1);
        if (auto* recipe = session.validation()) observe(*recipe);
        return session.finish();
    }
};
} // namespace lan925x

namespace {
using namespace lan925x;
using namespace fixture;
using A = AccessState;
using C = OperationCode;
using P = ProbeStatus;

static_assert(!std::is_copy_constructible_v<Controller> && !std::is_copy_assignable_v<Controller>);
static_assert(!std::is_move_constructible_v<Controller> && !std::is_move_assignable_v<Controller>);
static_assert(!std::is_constructible_v<Controller, ProbeResult>);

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
    Bytes first;
    SpiProfile profile() const {
        return {device, SpiPdi::Compatibility, 0x1234, 3, 40'000'000, 40'000'000, true};
    }
    StartupBoard board() const {
        StartupBoard b{0x5678, 0, 1};
        if (device != Device::Lan9252) b.spiConfiguration = 0;
        return b;
    }
};

struct Chip : ChipModel {
    using ChipModel::ChipModel;
    ~Chip() {
        for (const auto& s : log)
            check(s.requested.size() >= 3 && s.requested[0] == 11 && s.requested[1] == 0 &&
                  (s.requested[2] == 0x64 || s.requested[2] == 0x74 || s.requested[2] == 0x50) &&
                  !s.staged && !s.launched && !s.coreWrite && !s.coreRead && !s.systemWriteUncertain,
                  "only host reads, no CSR or data effects");
    }
};

bool onlyRelease(const OpenConditions& o, bool release) {
    return o.busNotReleased == release && !o.transferNotRetired && !o.csrCommandOutstanding &&
           !o.fifoEngineActive && !o.bufferPossiblyOpened && !o.writePossiblyCommitted;
}

// Model memory stands in for future live CSR reads. Keep the actual recipe.
void feed(StartupRecipe& recipe, const Chip& chip) {
    for (unsigned i = 0; i < 13; ++i) {
        const auto field = recipe.next();
        if (!field) break;
        const auto a = field->address;
        Word value = chip.core.at(a);
        if (field->widthBytes == 2) value |= Word{chip.core.at(a + 1)} << 8;
        if (recipe.observe(RegisterPath::EscCsr, a, field->widthBytes, value) != StartupStatus::Pending)
            break;
    }
}

void open(Controller& owner, const Chip& chip) {
    const auto host = ControllerTest::startup(owner, [&](StartupRecipe& recipe) { feed(recipe, chip); });
    check(host.matched() && owner.state() == A::Ready, "private complete recipe");
}

void admission(const Part& p) {
    Chip chip(p.map);
    unsigned samples{};
    chip.hooks.observing = [&] { ++samples; };
    auto profile = p.profile();
    auto board = p.board();
    auto port = chip.port();
    Controller owner(port, profile, board);
    profile.pdi = SpiPdi::Direct;
    board.addressBytes.reset();
    port.exchange = nullptr;
    Controller badMode(chip.port(), profile, p.board());
    Controller missing(chip.port(), p.profile(), board);
    Controller small(chip.port(p.first.size() - 1), p.profile(), p.board());
    Controller invalid(port, p.profile(), p.board());
    check(owner.state() == A::Closed && owner.probeHost(100, 0).status == P::InvalidProfile &&
          badMode.probeHost(100, 1).status == P::InvalidProfile &&
          missing.probeHost(100, 1).status == P::InvalidProfile &&
          small.probeHost(100, 1).status == P::FrameTooLarge &&
          invalid.probeHost(100, 1).status == P::InvalidPort && !samples && chip.log.empty(),
          "silent construction and declaration checks");

    chip.asleep = true;
    chip.readyLowReads = 1;
    chip.elapsed = 0;
    const auto detached = owner.probeHost(100, 2);
    check(detached.matched() && detached.attempts == 5 && chip.bus.sessions == 5 &&
          chip.log.size() == 5 && chip.log.front().wake && samples == 12 &&
          owner.state() == A::Closed && onlyRelease(detached.detail.open, false),
          "frozen clock, full bounded polling, no public grant");
    std::size_t i{};
    for (auto offset : {0x64, 0x64, 0x74, 0x74, 0x50}) {
        auto expected = p.first;
        expected[2] = static_cast<Byte>(offset);
        const auto& s = chip.log.at(i++);
        check(s.requested == expected && s.clocked == expected.size() && s.miso.size() == s.clocked &&
              s.reported.received == s.clocked && s.released && s.deadline == 100, "literal FASTREAD");
    }
    open(owner, chip);
    check(owner.invalidate() && owner.state() == A::Closed, "close before starting reset");
    chip.reset();
    check(detached.matched() && owner.state() == A::Closed, "old host identity cannot reopen");
}

void exclusive(const Part& p) {
    Chip chip(p.map), other(p.map);
    chip.generation = other.generation = UINT32_MAX;
    Controller first(chip.port(), p.profile(), p.board()), second(other.port(), p.profile(), p.board());
    const auto nested = [&] {
        const auto r = first.probeHost(100, 1);
        check(r.status == P::Busy && r.detail.code == C::Busy && !r.attempts && !r.value &&
              first.state() == A::Validating && !first.invalidate(), "reject reentry without recursion");
    };
    chip.hooks.observing = nested;
    chip.hooks.selected = [&] {
        nested();
        if (chip.log.size() == 1) open(second, other);
    };
    const auto host = ControllerTest::startup(first, [&](StartupRecipe& recipe) {
        nested();
        feed(recipe, chip);
        nested();
    });
    chip.hooks.observing = chip.hooks.selected = nullptr;
    check(host.matched() && chip.generation == other.generation && chip.log.size() == 3 &&
          other.log.size() == 3 && first.state() == A::Ready && second.state() == A::Ready,
          "same generation, independent nested sessions");
    chip.reset();
    const auto stale = first.probeHost(100, 1);
    check(chip.generation == 0 && stale.status == P::Invalidated && !stale.attempts &&
          stale.detail.attempt.generationChanged &&
          chip.log.size() == 3 && first.state() == A::Closed && second.state() == A::Ready,
          "generation between calls closes only the affected instance");
    other.reset();
    check(second.state() == A::Closed, "state rechecks generation");
}

void readyObservation(const Part& p) {
    Chip chip(p.map);
    Controller owner(chip.port(), p.profile(), p.board());
    open(owner, chip);
    unsigned samples{};
    chip.hooks.observing = [&] {
        if (++samples == 1) {
            check(owner.state() == A::Validating && !owner.invalidate() &&
                  owner.probeHost(100, 1).status == P::Busy, "ready observation excludes reentry");
        }
    };
    chip.bus.advance(5);
    check(owner.state() == A::Ready && samples == 1, "one sample refreshes the ready clock");
    // Still later than startup, but earlier than the last diagnostic sample.
    chip.bus.advance(-1);
    check(owner.state() == A::Closed && samples == 2 && chip.log.size() == 3,
          "clock regression during state check closes without traffic");
    chip.bus.advance(1);
    check(owner.state() == A::Closed && samples == 2, "clock recovery cannot restore readiness");
}

void boundaries(const Part& p) {
    // Entry, before/after each of three transfers, validation and publication.
    for (unsigned at = 2; at <= 9; ++at) {
        for (unsigned fault = 0; fault < 3; ++fault) {
            Chip chip(p.map);
            Controller owner(chip.port(), p.profile(), p.board());
            unsigned samples{};
            chip.hooks.observing = [&] {
                if (++samples != at) return;
                if (fault == 0) chip.reset();
                if (fault == 1) chip.bus.advance(-chip.elapsed - 1);
                if (fault == 2) chip.bus.nowUs = 100;
            };
            bool fed{};
            const auto r = ControllerTest::startup(owner, [&](StartupRecipe& recipe) {
                feed(recipe, chip);
                fed = true;
            });
            const auto count = (std::min)(3u, (at - 1) / 2);
            check(r.status == (fault == 0 ? P::Invalidated : fault == 1 ? P::ClockError : P::Deadline) &&
                  !r.value && r.attempts == count && chip.bus.sessions == count && chip.log.size() == count &&
                  fed == (at == 9) && owner.state() == (!count || !fault ? A::Closed : A::Uncertain),
                  "fault at each observation prevents stale validation");
            const auto& a = r.detail.attempt;
            check(a.generationChanged == (fault == 0) && a.invalidTime == (fault == 1) &&
                  a.deadlineReached == (fault == 2) &&
                  a.deadlineAfterReturn == (fault == 2 && at >= 8) &&
                  a.lateReturn() == (fault == 2 && at <= 7 && at % 2 == 1),
                  "distinguish late callback from expiry after return");
        }
    }
    Chip chip(p.map);
    Controller owner(chip.port(), p.profile(), p.board());
    open(owner, chip);
    const auto empty = ControllerTest::startup(owner, [](StartupRecipe&) {});
    check(empty.matched() && owner.state() == A::Closed, "unfinished revalidation closes access");
    chip.core[0x140] = 0x82;
    const auto wrong = ControllerTest::startup(owner, [&](StartupRecipe& recipe) { feed(recipe, chip); });
    check(wrong.matched() && owner.state() == A::Closed, "wrong loaded PDI despite host match");
}

void publication(const Part& p) {
    Chip chip(p.map);
    Controller owner(chip.port(), p.profile(), p.board());
    open(owner, chip);
    const auto expired = owner.probeHost(chip.bus.nowUs, 1);
    check(expired.status == P::Deadline && !expired.attempts && owner.state() == A::Ready &&
          chip.log.size() == 3, "deadline before CS preserves ready");
    const auto n = p.first.size();
    chip.fault(6).releaseAfter = n;
    unsigned samples{};
    chip.hooks.observing = [&] {
        if (++samples == 8) chip.bus.nowUs = 100;
    };
    const auto r = owner.probeHost(100, 1);
    const auto& d = r.detail;
    check(r.status == P::Deadline && !r.value && d.code == C::CleanupError &&
          d.cleanupError == -6 && onlyRelease(d.open, true) && d.attempt.deadlineAfterReturn &&
          !d.attempt.lateReturn() && d.sent == 3 * n && d.received == d.sent &&
          chip.bus.sessions == 6 && owner.state() == A::Uncertain,
          "publication timeout retains failed ID release and complete wire counts");
    chip.release();
}

void failuresAfterDiscovery(const Part& p) {
    for (unsigned fault = 0; fault < 8; ++fault) {
        Chip chip(p.map);
        Controller owner(chip.port(), p.profile(), p.board());
        open(owner, chip);
        auto& f = chip.fault(4);
        const auto n = p.first.size();
        switch (fault) {
        case 0: f.refuse = true; break;
        case 1: f.stopAfter = n - 1; break;
        case 2: f.loseAfter = 0; break;
        case 3: f.lateAfter = n; break;
        case 4: f.resetAfter = n; break;
        case 5: f.report = SpiTransfer{0, 0, -3, 0}; break;
        case 6: f.report = SpiTransfer{n, n, 0, 0, ClockActivity::NotStarted}; break;
        case 7: chip.fault(5).refuse = true; break;
        }
        const auto r = owner.probeHost(100, 2);
        const auto& d = r.detail;
        check(!r.matched() && !r.value && chip.log.size() == (fault == 7 ? 5u : 4u) &&
              chip.bus.sessions == (fault ? 4u : 3u) && onlyRelease(d.open, false) &&
              d.deviceEffectPossible == (fault != 0) && d.attempt.clockConflict == (fault == 6) &&
              owner.state() == (fault == 0 ? A::Ready : fault == 4 ? A::Closed : A::Uncertain),
              "only an entirely pre-CS refusal preserves readiness");
        if (fault == 2) {
            check(owner.probeHost(100, 1).matched() && owner.state() == A::Uncertain &&
                  chip.bus.sessions == 7, "host match after lost reply cannot restore readiness");
            open(owner, chip);
        }
    }
}

void shared(const Part& p) {
    Bus bus;
    Chip chip(p.map, bus), other(p.map, bus);
    Controller first(chip.port(), p.profile(), p.board()), second(other.port(), p.profile(), p.board());
    open(first, chip);
    open(second, other);
    auto& f = chip.fault(4);
    f.releaseAfter = f.resetAfter = f.lateAfter = p.first.size();
    f.report = SpiTransfer{p.first.size(), 0, -8, -6, ClockActivity::Possible};
    const auto r = first.probeHost(100, 1);
    const auto& d = r.detail;
    check(d.code == C::TransferError && d.nativeError == -8 && d.cleanupError == -6 &&
          d.attempt.lengthMismatch && d.attempt.generationChanged && d.attempt.lateReturn() &&
          onlyRelease(d.open, true) && bus.selected == &chip && first.state() == A::Uncertain,
          "release failure reaches owner alongside native error, lost RX, reset and timeout");
    if (!d.open.busNotReleased) (void)second.probeHost(200, 1);
    check(bus.sessions == 7 && other.log.size() == 3 && second.state() == A::Ready,
          "owner stops shared traffic without changing other state");
    chip.release();
    check(second.probeHost(200, 1).matched() && bus.sessions == 10 && second.state() == A::Ready &&
          first.state() == A::Uncertain, "only owner restores shared CS");
}
} // namespace

int main() {
    std::printf("sizeof(Controller) = %zu bytes\n", sizeof(Controller));
    for (const auto& part : {
        Part{Device::Lan9252, compat52, {11, 0, 0x64, 0, 0, 0, 0, 0}},
        Part{Device::Lan9253, compat53, {11, 0, 0x64, 4, 0, 0, 0, 0, 0}},
        Part{Device::Lan9254, compat54, {11, 0, 0x64, 4, 0, 0, 0, 0, 0}}
    }) {
        admission(part);
        exclusive(part);
        readyObservation(part);
        boundaries(part);
        publication(part);
        failuresAfterDiscovery(part);
        shared(part);
    }
    return failures ? 1 : 0;
}
