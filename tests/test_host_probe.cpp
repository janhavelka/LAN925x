#include <LAN925x/HostProbe.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <limits>

namespace {
using namespace lan925x;

unsigned failures{};
void check(bool ok, const char* label) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", label);
    }
}

using Bytes = std::array<std::uint8_t, 9>;
constexpr std::uint32_t pattern = 0x87654321;
constexpr std::uint32_t ready = 0x08000004;
constexpr SpiProfile baseline{Device::Lan9252, SpiPdi::Compatibility, 0x1234, 0,
                              40'000'000, 40'000'000, true};
static_assert(SpiTransfer{0, 0, -1, 0}.clocks == ClockActivity::Unknown);
static_assert(OperationCode::Pending != OperationCode::Success);

bool onlyReleaseOpen(const OpenConditions& open, bool releaseFailed) {
    return open.busNotReleased == releaseFailed && !open.transferNotRetired &&
           !open.csrCommandOutstanding && !open.fifoEngineActive &&
           !open.bufferPossiblyOpened && !open.writePossiblyCommitted;
}

struct Bus {
    SpiObservation sample{10, 4};
    std::array<std::uint32_t, 6> response{pattern, ready, 0x92521234};
    std::array<Bytes, 6> frames{};
    std::array<std::size_t, 6> lengths{};
    std::size_t calls{}, sessions{}, failAt{}, resetAt{};
    std::int64_t elapsed{3};
    SpiTransfer failure{};
    Bus* nested{};

    SpiPort port(std::size_t cap = 64) {
        return {this, cap, [](void* ctx) { return static_cast<Bus*>(ctx)->sample; }, exchange};
    }

    static SpiTransfer exchange(void* ctx, const std::uint8_t* tx, std::uint8_t* rx,
                                std::size_t count, std::int64_t until) {
        auto& self = *static_cast<Bus*>(ctx);
        if (count < 7 || count > 9 || self.calls >= self.frames.size()) {
            check(false, "unexpected call or length");
            return {};
        }
        check(until == 100, "absolute deadline stays unchanged");
        check(tx[0] == 3 || tx[0] == 11, "read opcodes only");
        const auto i = self.calls++;
        if (self.calls == self.failAt && self.failure.clocks == ClockActivity::NotStarted &&
            !self.failure.sent && !self.failure.received) return self.failure;
        ++self.sessions;
        if (self.nested && i == 0) {
            const auto inner = probeHost(baseline, self.nested->port(), 100, 1);
            check(inner.status == ProbeStatus::WrongRevision, "independent nested probe");
        }
        std::copy_n(tx, count, self.frames[i].data());
        self.lengths[i] = count;
        // Incoming header/status bytes must never enter the word.
        std::fill_n(rx, count, std::uint8_t{0xDE});
        for (unsigned j = 0; j < 4; ++j)
            rx[count - 4 + j] = static_cast<std::uint8_t>(self.response[i] >> (8 * j));
        self.sample.nowUs += self.elapsed;
        if (self.calls == self.resetAt) ++self.sample.generation;
        if (self.calls == self.failAt) return self.failure;
        return {count, count};
    }
};

void vectors() {
    struct Case {
        Device device;
        SpiPdi pdi;
        std::uint32_t frequency, id;
        std::size_t length;
        Bytes first;
    };
    constexpr auto compat = SpiPdi::Compatibility;
    constexpr auto direct = SpiPdi::Direct;
    for (const auto& test : {
        Case{Device::Lan9252, compat, 20'000'000, 0x92521234, 7, {3, 0, 0x64}},
        Case{Device::Lan9252, compat, 30'000'000, 0x92521234, 7, {3, 0, 0x64}},
        Case{Device::Lan9252, compat, 30'000'001, 0x92521234, 8, {11, 0, 0x64, 0}},
        Case{Device::Lan9252, compat, 40'000'000, 0x92521234, 8, {11, 0, 0x64, 0}},
        Case{Device::Lan9253, compat, 20'000'000, 0x92531234, 7, {3, 0, 0x64, 0, 0, 0, 255}},
        Case{Device::Lan9254, compat, 40'000'000, 0x92541234, 9, {11, 0, 0x64, 4, 0}},
        Case{Device::Lan9253, direct, 80'000'000, 0x92531234, 9, {11, 0x30, 0x64, 4, 0}},
        Case{Device::Lan9254, direct, 30'000'000, 0x92541234, 7, {3, 0x30, 0x64, 0, 0, 0, 255}}
    }) {
        Bus bus;
        bus.response[2] = test.id;
        SpiProfile profile{test.device, test.pdi, 0x1234, 3, test.frequency, 80'000'000, true};
        const auto result = probeHost(profile, bus.port(test.length), 100, 1);
        check(result.matched() && result.value == test.id && result.attempts == 3 &&
              result.phase == SystemRegister::IdRev && bus.calls == 3, "strict identity match");
        const auto& d = result.detail;
        check(d.operation == Operation::HostProbe && d.code == OperationCode::Success &&
              d.phase == OperationPhase::IdRev && d.space == RegisterPath::System &&
              d.offset == (test.pdi == direct ? 0x3050u : 0x50u) && d.attempts == 3 &&
              d.sent == 3 * test.length && d.received == d.sent && d.attempt.requested == test.length &&
              d.deviceEffectPossible && onlyReleaseOpen(d.open, false), "matched operation totals and route");
        auto expected = test.first;
        constexpr std::array<std::uint8_t, 3> offsets{0x64, 0x74, 0x50};
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            expected[2] = offsets[i];
            check(bus.frames[i] == expected && bus.lengths[i] == test.length,
                  "complete frame including SI termination, length and dummy");
        }
        Bus small;
        const auto rejected = probeHost(profile, small.port(test.length - 1), 100, 1);
        check(rejected.status == ProbeStatus::FrameTooLarge &&
              rejected.detail.code == OperationCode::FrameTooLarge && small.calls == 0,
              "preflight counts every byte");
        Bus wake;
        wake.response = {0, pattern, ready, test.id};
        check(probeHost(profile, wake.port(), 100, 2).matched() && wake.calls == 4 &&
              wake.frames[0] == test.first && wake.frames[1] == test.first,
              "ignored initial command on every host map");
    }
}

void invalid() {
    Bus bus;
    auto reject = [&](SpiProfile p) {
        const auto result = probeHost(p, bus.port(), 100, 1);
        const auto& d = result.detail;
        check(result.status == ProbeStatus::InvalidProfile && d.code == OperationCode::InvalidRequest &&
              d.operation == Operation::HostProbe && d.phase == OperationPhase::Preflight &&
              d.space == RegisterPath::Invalid && !d.attempts && !d.attempt.requested &&
              !d.deviceEffectPossible && onlyReleaseOpen(d.open, false), "profile rejected");
    };
    auto p = baseline;
    p.device = static_cast<Device>(0); reject(p);
    p = baseline; p.pdi = SpiPdi::Direct; reject(p);
    p = baseline; p.pdi = static_cast<SpiPdi>(5); reject(p);
    p = baseline; p.externalEepromDefaults = false; reject(p);
    p = baseline; p.revision.reset(); reject(p);
    p = baseline; p.revision = 0xFFFF; reject(p);
    p = baseline; p.clockHz = 0; reject(p);
    p = baseline; p.clockHz = 80'000'001; p.boardLimitHz = p.clockHz; reject(p);
    p = baseline; p.boardLimitHz = 39'999'999; reject(p);
    p = baseline; p.mode = 1; reject(p);
    p.mode = 2; reject(p);
    const auto missing = probeHost(baseline, {}, 100, 1);
    check(missing.status == ProbeStatus::InvalidPort && missing.detail.code == OperationCode::InvalidPort,
          "missing port");
    check(probeHost(baseline, bus.port(), 100, 0).status == ProbeStatus::InvalidProfile,
          "no poll allowance");
    check(probeHost(baseline, bus.port(), 12, 1).status == ProbeStatus::Deadline, "wire cannot fit");
    check(probeHost(baseline, bus.port(), 14, 1).status == ProbeStatus::Deadline,
          "all three mandatory reads must fit before the first assertion");
    bus.sample.nowUs = -1;
    const auto negative = probeHost(baseline, bus.port(), 100, 1);
    check(negative.status == ProbeStatus::ClockError && negative.detail.code == OperationCode::ClockError &&
          negative.detail.attempt.invalidTime && !negative.detail.attempt.lateReturn(), "negative time");
    bus.sample.nowUs = (std::numeric_limits<std::int64_t>::max)() - 1;
    check(probeHost(baseline, bus.port(), (std::numeric_limits<std::int64_t>::max)(), 1).status ==
          ProbeStatus::Deadline && bus.calls == 0, "preflight failures issue no traffic");
}

void polling() {
    Bus inner;
    inner.response[2] = 0x92520001;
    Bus outer;
    outer.nested = &inner;
    check(probeHost(baseline, outer.port(), 100, 1).matched() && outer.calls == 3 &&
          inner.calls == 3, "a second instance cannot overwrite the outer session");
    Bus slow;
    slow.sample.nowUs = 94;
    slow.elapsed = 0;
    slow.response[0] = 0;
    const auto stopped = probeHost(baseline, slow.port(), 100, 3);
    check(stopped.status == ProbeStatus::Deadline && stopped.detail.code == OperationCode::Deadline &&
          slow.calls == 1 && !stopped.value && !stopped.detail.attempt.requested &&
          !stopped.detail.attempt.deadlineReached && !stopped.detail.attempt.lateReturn() &&
          stopped.detail.sent == 8 && stopped.detail.received == 8 && stopped.detail.deviceEffectPossible,
          "failed polls still cost clocks if time stops");
    Bus cold;
    cold.response = {0xFFFFFFFF, pattern, 0, ready, 0x92521234};
    auto result = probeHost(baseline, cold.port(), 100, 2);
    check(result.matched() && cold.calls == 5 && result.detail.attempts == 5 &&
          result.detail.sent == 40 && result.detail.received == 40 && cold.frames[0] == cold.frames[1] &&
          cold.frames[2] == cold.frames[3], "cold start re-polls one register per CS");
    for (auto value : {0u, 0xFFFFFFFFu, 0x21436587u}) {
        Bus stuck;
        stuck.elapsed = 0;
        stuck.response.fill(value);
        result = probeHost(baseline, stuck.port(), 100, 4);
        check(result.status == ProbeStatus::ByteOrder && result.detail.code == OperationCode::ByteOrder &&
              result.value == value && result.detail.phase == OperationPhase::ByteTest &&
              stuck.calls == 4 && result.address == 0x64, "finite work even if time stalls");
    }
    Bus second;
    second.response[1] = 0xFFFFFFFF;
    result = probeHost(baseline, second.port(), 100, 3);
    check(result.status == ProbeStatus::FloatingBus && result.detail.code == OperationCode::FloatingBus &&
          second.calls == 2, "floating READY");
    second = {};
    second.response[1] = 0;
    result = probeHost(baseline, second.port(), 100, 1);
    check(result.status == ProbeStatus::NotReady && result.detail.code == OperationCode::NotReady &&
          second.calls == 2 &&
          result.phase == SystemRegister::HwCfg, "no early ID read");
    second = {};
    second.response[2] = 0x92531234;
    result = probeHost(baseline, second.port(), 100, 1);
    check(result.status == ProbeStatus::WrongDevice && result.detail.code == OperationCode::WrongDevice,
          "separate owner rejects different part");
    second = {};
    second.response[2] = 0x92521235;
    result = probeHost(baseline, second.port(), 100, 1);
    check(result.status == ProbeStatus::WrongRevision && result.detail.code == OperationCode::WrongRevision,
          "exact silicon revision required");
}

void faults() {
    for (std::size_t i = 1; i <= 3; ++i) {
        for (auto failure : {SpiTransfer{8, 7}, SpiTransfer{3, 8}, SpiTransfer{9, 8},
                             SpiTransfer{8, 8, -5, -6}, SpiTransfer{8, 8, 0, -6}}) {
            Bus bus;
            bus.failAt = i;
            bus.failure = failure;
            auto result = probeHost(baseline, bus.port(), 100, 3);
            auto expected = failure.nativeError ? ProbeStatus::TransferError :
                            failure.cleanupError ? ProbeStatus::CleanupError : ProbeStatus::LengthMismatch;
            check(!result.value && result.status == expected && bus.calls == i &&
                  result.lastTransfer.nativeError == failure.nativeError &&
                  result.lastTransfer.cleanupError == failure.cleanupError &&
                  result.lastTransfer.sent == failure.sent && result.lastTransfer.received == failure.received,
                  "preserve progress and cleanup without publishing failed RX");
        }
        Bus reset;
        reset.resetAt = i;
        auto out = probeHost(baseline, reset.port(), 100, 1);
        check(out.status == ProbeStatus::Invalidated && out.detail.code == OperationCode::Invalidated &&
              !out.value && reset.calls == i, "reset invalidation");
    }
    Bus late;
    late.elapsed = 30;
    late.failAt = 3;
    late.failure = {8, 8, -5, -6};
    auto out = probeHost(baseline, late.port(), 100, 2);
    check(out.status == ProbeStatus::Deadline && !out.value && out.lastTransfer.nativeError == -5 &&
          out.lastTransfer.cleanupError == -6, "late final return keeps diagnostics");
    Bus backwards;
    backwards.elapsed = -1;
    check(probeHost(baseline, backwards.port(), 100, 1).status == ProbeStatus::ClockError,
          "non-monotonic clock");
}

void simultaneousFaults() {
    for (const bool rollback : {false, true}) {
        Bus stopped;
        stopped.sample.nowUs = rollback ? 100 : 10;
        stopped.elapsed = rollback ? -1 : 90;
        auto port = stopped.port();
        port.observe = [](void* context) {
            auto& bus = *static_cast<Bus*>(context);
            const auto sample = bus.sample;
            bus.sample.nowUs += bus.elapsed;
            ++bus.sample.generation;
            return sample;
        };
        const auto blocked = probeHost(baseline, port, 100, 1);
        const auto& d = blocked.detail;
        check(blocked.status == ProbeStatus::Invalidated && d.code == OperationCode::Invalidated &&
              d.attempt.generationChanged && d.attempt.invalidTime == rollback &&
              d.attempt.deadlineReached && !d.attempt.lateReturn() && !d.attempt.requested &&
              !d.deviceEffectPossible && !stopped.calls && !d.attempts && !blocked.value,
              "reset preserves deadline on either admission sample without a late exchange");
    }

    for (const int native : {0, -5}) {
        Bus bus;
        bus.elapsed = 45; // 10 + 2 * 45 reaches the exclusive deadline.
        bus.failAt = bus.resetAt = 2;
        bus.failure = {6, 3, native, -6, ClockActivity::Possible};
        const auto result = probeHost(baseline, bus.port(), 100, 3);
        const auto& d = result.detail;
        const auto& a = d.attempt;
        check(result.status == ProbeStatus::Invalidated && !result.matched() && !result.value &&
              bus.calls == 2 && bus.sessions == 2 && bus.frames[1] == Bytes{11, 0, 0x74} &&
              bus.lengths[1] == 8, "reset rejects staged READY without retry");
        check(d.code == (native ? OperationCode::TransferError : OperationCode::LengthMismatch) &&
              d.phase == OperationPhase::HwCfg && d.space == RegisterPath::System && d.offset == 0x74 &&
              d.attempts == 2 && d.sent == 14 && d.received == 11 && d.nativeError == native &&
              d.cleanupError == -6 && onlyReleaseOpen(d.open, true), "first failure survives release");
        check(a.generationChanged && a.deadlineReached && a.lateReturn() && !a.invalidTime &&
              a.lengthMismatch && a.requested == 8 && a.sent == 6 && a.received == 3 &&
              a.clocks == ClockActivity::Possible && a.deviceEffectPossible && d.deviceEffectPossible,
              "coincident reset, deadline equality, effects and short prefixes");
    }

    Bus backwards;
    backwards.elapsed = -1;
    backwards.failAt = backwards.resetAt = 1;
    backwards.failure = {8, 8, 0, -7};
    const auto out = probeHost(baseline, backwards.port(), 100, 2);
    check(out.status == ProbeStatus::Invalidated && out.detail.code == OperationCode::CleanupError &&
          out.detail.attempt.invalidTime && out.detail.attempt.generationChanged &&
          !out.detail.attempt.lateReturn() && onlyReleaseOpen(out.detail.open, true) &&
          !out.value && backwards.calls == 1, "generation change cannot hide invalid time or release");

    Bus shortRead;
    shortRead.failAt = 1;
    shortRead.failure = {8, 0, 0, -6};
    const auto lost = probeHost(baseline, shortRead.port(), 100, 3);
    check(lost.status == ProbeStatus::CleanupError && lost.detail.code == OperationCode::LengthMismatch &&
          lost.detail.sent == 8 && lost.detail.received == 0 && lost.detail.deviceEffectPossible &&
          !lost.value && shortRead.calls == 1, "lost reply precedes release failure");
}

void clockEvidence() {
    for (const auto clocks : {ClockActivity::NotStarted, ClockActivity::Unknown, ClockActivity::Possible}) {
        Bus bus;
        bus.failAt = 1;
        bus.failure = {0, 0, -9, 0, clocks};
        const auto result = probeHost(baseline, bus.port(), 100, 3);
        const bool possible = clocks != ClockActivity::NotStarted;
        const auto& d = result.detail;
        check(!result.value && result.status == ProbeStatus::TransferError &&
              d.code == OperationCode::TransferError && d.attempts == 1 && bus.calls == 1 &&
              bus.sessions == (possible ? 1u : 0u) && !d.sent && !d.received &&
              d.deviceEffectPossible == possible && d.attempt.deviceEffectPossible == possible &&
              d.attempt.clocks == clocks && !d.attempt.clockConflict && onlyReleaseOpen(d.open, false),
              "zero progress alone cannot rule out clocks");
    }

    Bus bus;
    bus.failAt = 2;
    bus.failure = {0, 0, -9, 0, ClockActivity::NotStarted};
    auto result = probeHost(baseline, bus.port(), 100, 3);
    check(bus.sessions == 1 && result.detail.sent == 8 && result.detail.received == 8 &&
          result.detail.deviceEffectPossible && !result.detail.attempt.deviceEffectPossible,
          "new refusal cannot erase an earlier wake cycle");

    bus = {};
    bus.failAt = 2;
    bus.failure = {8, 8, 0, 0, ClockActivity::NotStarted};
    result = probeHost(baseline, bus.port(), 100, 3);
    check(bus.calls == 2 && !result.value && result.status == ProbeStatus::TransferError &&
          result.detail.attempt.clockConflict && result.detail.attempt.deviceEffectPossible &&
          result.detail.attempt.sent == 8 && result.detail.sent == 8 && result.detail.received == 8,
          "contradictory clock evidence cannot publish a word or add known progress");

    bus = {};
    bus.failAt = 3;
    bus.failure = {(std::numeric_limits<std::size_t>::max)(), 2};
    result = probeHost(baseline, bus.port(), 100, 2);
    check(!result.value && result.detail.code == OperationCode::LengthMismatch &&
          result.detail.sent == 16 && result.detail.received == 18 &&
          result.detail.attempt.sent == bus.failure.sent, "impossible count cannot wrap totals");
}
} // namespace

int main() {
    vectors();
    invalid();
    polling();
    faults();
    simultaneousFaults();
    clockEvidence();
    return failures ? 1 : 0;
}
