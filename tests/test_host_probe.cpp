#include "support/ChipModel.h"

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

using namespace fixture;

struct Profile {
    Map map;
    SpiProfile baseline;
    std::size_t length;
    std::uint16_t byteAddress;
    Bytes hwFrame;
};

static_assert(SpiTransfer{0, 0, -1, 0}.clocks == ClockActivity::Unknown);
static_assert(OperationCode::Pending != OperationCode::Success);

bool onlyReleaseOpen(const OpenConditions& open, bool releaseFailed) {
    return open.busNotReleased == releaseFailed && !open.transferNotRetired &&
           !open.csrCommandOutstanding && !open.fifoEngineActive &&
           !open.bufferPossiblyOpened && !open.writePossiblyCommitted;
}

// Every existing probe case also checks the physical CS history. A port
// diagnostic alone must never mask a malformed request from the driver.
struct ProbeChip : ChipModel {
    explicit ProbeChip(Map wiring) : ChipModel(wiring) {}
    ~ProbeChip() {
        for (const auto& s : log) {
            check(s.deadline == 100, "absolute deadline stays unchanged");
            check(s.requested.size() >= 7 && s.requested.size() <= 9 &&
                  (s.requested[0] == 3 || s.requested[0] == 11), "read opcodes only");
            check(s.error == Error::None || s.error == Error::Refused, "valid probe frame");
        }
    }
};

void vectors() {
    struct Case {
        Map map;
        Device device;
        SpiPdi pdi;
        std::uint32_t frequency, id;
        std::size_t length;
        Bytes first;
    };
    constexpr auto compat = SpiPdi::Compatibility;
    constexpr auto direct = SpiPdi::Direct;
    const auto replay = [](const Case& test) {
        ProbeChip chip(test.map);
        SpiProfile profile{test.device, test.pdi, 0x1234, 3, test.frequency, 80'000'000, true};
        const auto result = probeHost(profile, chip.port(test.length), 100, 1);
        check(result.matched() && result.value == test.id && result.attempts == 3 &&
              result.phase == SystemRegister::IdRev && chip.log.size() == 3, "strict identity match");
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
            check(i < chip.log.size() && chip.log[i].requested == expected &&
                  chip.log[i].miso.size() == test.length &&
                  chip.log[i].reported.received == test.length,
                  "complete frame including SI termination, length and dummy");
            for (std::size_t k = 0; k < test.length; ++k) {
                ChipModel cut(test.map);
                cut.fault(i + 1).stopAfter = k;
                const auto shortRead = probeHost(profile, cut.port(), 100, 2);
                check(shortRead.status == ProbeStatus::LengthMismatch && !shortRead.value &&
                      shortRead.detail.sent == i * test.length + k &&
                      shortRead.detail.received == shortRead.detail.sent &&
                      cut.log.size() == i + 1 && cut.bus.sessions == i + 1 &&
                      cut.log.back().requested == expected && cut.log.back().clocked == k &&
                      cut.log.back().released && onlyReleaseOpen(shortRead.detail.open, false),
                      "early CS stops the probe at the exact wire prefix");
                if (!i && k > test.length - 4 && !cut.log.empty()) {
                    constexpr std::array<Byte, 4> payload{0x21, 0x43, 0x65, 0x87};
                    const auto& rx = cut.log.back().miso;
                    check(rx.size() == k &&
                          std::equal(rx.data() + (test.length - 4), rx.data() + k, payload.data()),
                          "partial BYTE_TEST preserves bytes already clocked");
                }
            }
        }
        ProbeChip small(test.map);
        const auto rejected = probeHost(profile, small.port(test.length - 1), 100, 1);
        check(rejected.status == ProbeStatus::FrameTooLarge &&
              rejected.detail.code == OperationCode::FrameTooLarge && small.log.empty(),
              "preflight counts every byte");
        ProbeChip wake(test.map);
        wake.asleep = true;
        check(probeHost(profile, wake.port(), 100, 2).matched() && wake.log.size() == 4 &&
              wake.log[0].wake && wake.log[0].requested == test.first && wake.log[1].requested == test.first,
              "ignored initial command on every host map");
    };
    for (const auto hz : {20'000'000u, 30'000'000u}) {
        const Bytes read{3, 0, 0x64, 0, 0, 0, 255};
        const Bytes mapped{3, 0x30, 0x64, 0, 0, 0, 255};
        replay({compat52, Device::Lan9252, compat, hz, 0x92521234, 7, {3, 0, 0x64, 0, 0, 0, 0}});
        replay({compat53, Device::Lan9253, compat, hz, 0x92531234, 7, read});
        replay({compat54, Device::Lan9254, compat, hz, 0x92541234, 7, read});
        replay({direct53, Device::Lan9253, direct, hz, 0x92531234, 7, mapped});
        replay({direct54, Device::Lan9254, direct, hz, 0x92541234, 7, mapped});
    }
    for (const auto hz : {30'000'001u, 40'000'000u, 80'000'000u}) {
        const Bytes fast{11, 0, 0x64, 4, 0, 0, 0, 0, 0};
        const Bytes mapped{11, 0x30, 0x64, 4, 0, 0, 0, 0, 0};
        replay({compat52, Device::Lan9252, compat, hz, 0x92521234, 8, {11, 0, 0x64, 0, 0, 0, 0, 0}});
        replay({compat53, Device::Lan9253, compat, hz, 0x92531234, 9, fast});
        replay({compat54, Device::Lan9254, compat, hz, 0x92541234, 9, fast});
        replay({direct53, Device::Lan9253, direct, hz, 0x92531234, 9, mapped});
        replay({direct54, Device::Lan9254, direct, hz, 0x92541234, 9, mapped});
    }
}

void invalid(const Profile& test) {
    const auto& baseline = test.baseline;
    ProbeChip chip(test.map);
    auto reject = [&](SpiProfile p) {
        const auto result = probeHost(p, chip.port(), 100, 1);
        const auto& d = result.detail;
        check(result.status == ProbeStatus::InvalidProfile && d.code == OperationCode::InvalidRequest &&
              d.operation == Operation::HostProbe && d.phase == OperationPhase::Preflight &&
              d.space == RegisterPath::Invalid && !d.attempts && !d.attempt.requested &&
              !d.deviceEffectPossible && onlyReleaseOpen(d.open, false), "profile rejected");
    };
    auto p = baseline;
    p.device = static_cast<Device>(0); reject(p);
    p = baseline; p.device = Device::Lan9252; p.pdi = SpiPdi::Direct; reject(p);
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
    check(probeHost(baseline, chip.port(), 100, 0).status == ProbeStatus::InvalidProfile,
          "no poll allowance");
    check(probeHost(baseline, chip.port(), 12, 1).status == ProbeStatus::Deadline, "wire cannot fit");
    check(probeHost(baseline, chip.port(), 14, 1).status == ProbeStatus::Deadline,
          "all three mandatory reads must fit before the first assertion");
    chip.bus.nowUs = -1;
    const auto negative = probeHost(baseline, chip.port(), 100, 1);
    check(negative.status == ProbeStatus::ClockError && negative.detail.code == OperationCode::ClockError &&
          negative.detail.attempt.invalidTime && !negative.detail.attempt.lateReturn(), "negative time");
    chip.bus.nowUs = (std::numeric_limits<std::int64_t>::max)() - 1;
    check(probeHost(baseline, chip.port(), (std::numeric_limits<std::int64_t>::max)(), 1).status ==
          ProbeStatus::Deadline && chip.log.empty(), "preflight failures issue no traffic");
}

void polling(const Profile& test) {
    const auto& baseline = test.baseline;
    const auto n = test.length;
    ProbeChip inner(test.map);
    inner.revision = 1;
    ProbeChip outer(test.map);
    outer.hooks.selected = [&] {
        if (outer.log.size() == 1) {
            const auto nested = probeHost(baseline, inner.port(), 100, 1);
            check(nested.status == ProbeStatus::WrongRevision, "independent nested probe");
        }
    };
    check(probeHost(baseline, outer.port(), 100, 1).matched() && outer.log.size() == 3 &&
          inner.log.size() == 3, "a second instance cannot overwrite the outer session");
    ProbeChip slow(test.map);
    slow.bus.nowUs = n == 8 ? 94 : 93;
    slow.elapsed = 0;
    slow.asleep = true;
    const auto stopped = probeHost(baseline, slow.port(), 100, 3);
    check(stopped.status == ProbeStatus::Deadline && stopped.detail.code == OperationCode::Deadline &&
          slow.log.size() == 1 && !stopped.value && !stopped.detail.attempt.requested &&
          !stopped.detail.attempt.deadlineReached && !stopped.detail.attempt.lateReturn() &&
          stopped.detail.sent == n && stopped.detail.received == n && stopped.detail.deviceEffectPossible,
          "failed polls still cost clocks if time stops");
    ProbeChip cold(test.map);
    cold.fault(1).corruptReply = 0xFFFFFFFF;
    cold.readyLowReads = 1;
    auto result = probeHost(baseline, cold.port(), 100, 2);
    check(result.matched() && cold.log.size() == 5 && result.detail.attempts == 5 &&
          result.detail.sent == 5 * n && result.detail.received == 5 * n &&
          cold.log[0].requested == cold.log[1].requested &&
          cold.log[2].requested == cold.log[3].requested, "cold start re-polls one register per CS");
    for (auto value : {0u, 0xFFFFFFFFu, 0x21436587u}) {
        ProbeChip stuck(test.map);
        stuck.elapsed = 0;
        for (unsigned call = 1; call <= 4; ++call) stuck.fault(call).corruptReply = value;
        result = probeHost(baseline, stuck.port(), 100, 4);
        check(result.status == ProbeStatus::ByteOrder && result.detail.code == OperationCode::ByteOrder &&
              result.value == value && result.detail.phase == OperationPhase::ByteTest &&
              stuck.log.size() == 4 && result.address == test.byteAddress, "finite work even if time stalls");
    }
    ProbeChip second(test.map);
    second.fault(2).corruptReply = 0xFFFFFFFF;
    result = probeHost(baseline, second.port(), 100, 3);
    check(result.status == ProbeStatus::FloatingBus && result.detail.code == OperationCode::FloatingBus &&
          second.log.size() == 2, "floating READY");
    ProbeChip notReady(test.map);
    notReady.readyLowReads = 1;
    result = probeHost(baseline, notReady.port(), 100, 1);
    check(result.status == ProbeStatus::NotReady && result.detail.code == OperationCode::NotReady &&
          notReady.log.size() == 2 &&
          result.phase == SystemRegister::HwCfg, "no early ID read");
    ProbeChip different(test.map);
    different.fault(3).corruptReply = test.map.part == 0x9253 ? 0x92521234 : 0x92531234;
    result = probeHost(baseline, different.port(), 100, 1);
    check(result.status == ProbeStatus::WrongDevice && result.detail.code == OperationCode::WrongDevice,
          "separate owner rejects different part");
    ProbeChip revision(test.map);
    revision.revision = 0x1235;
    result = probeHost(baseline, revision.port(), 100, 1);
    check(result.status == ProbeStatus::WrongRevision && result.detail.code == OperationCode::WrongRevision,
          "exact ID_REV design revision required");
}

void faults(const Profile& test) {
    const auto& baseline = test.baseline;
    const auto n = test.length;
    for (std::size_t i = 1; i <= 3; ++i) {
        for (auto failure : {SpiTransfer{n, n - 1}, SpiTransfer{3, n}, SpiTransfer{n + 1, n},
                             SpiTransfer{3, 1, -5, -6}, // positional caller in test_probe_compat.cpp
                             SpiTransfer{n, n, -5, -6}, SpiTransfer{n, n, 0, -6}}) {
            ProbeChip chip(test.map);
            chip.fault(i).report = failure;
            auto result = probeHost(baseline, chip.port(), 100, 3);
            auto expected = failure.nativeError ? ProbeStatus::TransferError :
                            failure.cleanupError ? ProbeStatus::CleanupError : ProbeStatus::LengthMismatch;
            check(!result.value && result.status == expected && chip.log.size() == i &&
                  result.lastTransfer.nativeError == failure.nativeError &&
                  result.lastTransfer.cleanupError == failure.cleanupError &&
                  result.lastTransfer.sent == failure.sent && result.lastTransfer.received == failure.received,
                  "preserve progress and cleanup without publishing failed RX");
        }
        ProbeChip reset(test.map);
        reset.fault(i).resetAfter = n;
        auto out = probeHost(baseline, reset.port(), 100, 1);
        check(out.status == ProbeStatus::Invalidated && out.detail.code == OperationCode::Invalidated &&
              !out.value && reset.log.size() == i, "reset invalidation");
    }
    ProbeChip late(test.map);
    late.elapsed = 30;
    late.fault(3).report = SpiTransfer{n, n, -5, -6};
    auto out = probeHost(baseline, late.port(), 100, 2);
    check(out.status == ProbeStatus::Deadline && !out.value && out.lastTransfer.nativeError == -5 &&
          out.lastTransfer.cleanupError == -6, "late final return keeps diagnostics");
    ProbeChip backwards(test.map);
    backwards.elapsed = -1;
    check(probeHost(baseline, backwards.port(), 100, 1).status == ProbeStatus::ClockError,
          "non-monotonic clock");
}

void simultaneousFaults(const Profile& test) {
    const auto& baseline = test.baseline;
    const auto n = test.length;
    for (const bool rollback : {false, true}) {
        ProbeChip stopped(test.map);
        stopped.bus.nowUs = rollback ? 100 : 10;
        stopped.elapsed = rollback ? -1 : 90;
        auto port = stopped.port();
        port.observe = [](void* context) {
            auto& chip = *static_cast<ChipModel*>(context);
            const SpiObservation sample{chip.bus.nowUs, chip.generation};
            chip.bus.advance(chip.elapsed);
            ++chip.generation;
            return sample;
        };
        const auto blocked = probeHost(baseline, port, 100, 1);
        const auto& d = blocked.detail;
        check(blocked.status == ProbeStatus::Invalidated && d.code == OperationCode::Invalidated &&
              d.attempt.generationChanged && d.attempt.invalidTime == rollback &&
              d.attempt.deadlineReached && !d.attempt.lateReturn() && !d.attempt.requested &&
              !d.deviceEffectPossible && stopped.log.empty() && !d.attempts && !blocked.value,
              "reset preserves deadline on either admission sample without a late exchange");
    }

    for (const int native : {0, -5}) {
        ProbeChip chip(test.map);
        chip.elapsed = 45; // 10 + 2 * 45 reaches the exclusive deadline.
        chip.fault(2).resetAfter = n;
        chip.fault(2).report = SpiTransfer{6, 3, native, -6, ClockActivity::Possible};
        const auto result = probeHost(baseline, chip.port(), 100, 3);
        const auto& d = result.detail;
        const auto& a = d.attempt;
        check(result.status == ProbeStatus::Invalidated && !result.matched() && !result.value &&
              chip.log.size() == 2 && chip.bus.sessions == 2 && chip.log[1].requested == test.hwFrame &&
              chip.log[1].miso.size() == n, "reset rejects staged READY without retry");
        check(d.code == (native ? OperationCode::TransferError : OperationCode::LengthMismatch) &&
              d.phase == OperationPhase::HwCfg && d.space == RegisterPath::System &&
              d.offset == test.byteAddress + 16u &&
              d.attempts == 2 && d.sent == n + 6 && d.received == n + 3 && d.nativeError == native &&
              d.cleanupError == -6 && onlyReleaseOpen(d.open, true), "first failure survives release");
        check(a.generationChanged && a.deadlineReached && a.lateReturn() && !a.invalidTime &&
              a.lengthMismatch && a.requested == n && a.sent == 6 && a.received == 3 &&
              a.clocks == ClockActivity::Possible && a.deviceEffectPossible && d.deviceEffectPossible,
              "coincident reset, deadline equality, effects and short prefixes");
    }

    ProbeChip backwards(test.map);
    backwards.elapsed = -1;
    backwards.fault(1).resetAfter = n;
    backwards.fault(1).report = SpiTransfer{n, n, 0, -7};
    const auto out = probeHost(baseline, backwards.port(), 100, 2);
    check(out.status == ProbeStatus::Invalidated && out.detail.code == OperationCode::CleanupError &&
          out.detail.attempt.invalidTime && out.detail.attempt.generationChanged &&
          !out.detail.attempt.lateReturn() && onlyReleaseOpen(out.detail.open, true) &&
          !out.value && backwards.log.size() == 1, "generation change cannot hide invalid time or release");

    ProbeChip shortRead(test.map);
    shortRead.fault(1).loseAfter = 0;
    shortRead.fault(1).releaseAfter = n;
    const auto lost = probeHost(baseline, shortRead.port(), 100, 3);
    check(lost.status == ProbeStatus::CleanupError && lost.detail.code == OperationCode::LengthMismatch &&
          lost.detail.sent == n && lost.detail.received == 0 && lost.detail.deviceEffectPossible &&
          !lost.value && shortRead.log.size() == 1, "lost reply precedes release failure");
}

void clockEvidence(const Profile& test) {
    const auto& baseline = test.baseline;
    const auto n = test.length;
    for (const auto clocks : {ClockActivity::NotStarted, ClockActivity::Unknown, ClockActivity::Possible}) {
        ProbeChip chip(test.map);
        if (clocks == ClockActivity::NotStarted) chip.fault(1).refuse = true;
        else chip.fault(1).report = SpiTransfer{0, 0, -9, 0, clocks};
        const auto result = probeHost(baseline, chip.port(), 100, 3);
        const bool possible = clocks != ClockActivity::NotStarted;
        const auto& d = result.detail;
        check(!result.value && result.status == ProbeStatus::TransferError &&
              d.code == OperationCode::TransferError && d.attempts == 1 && chip.log.size() == 1 &&
              chip.bus.sessions == (possible ? 1u : 0u) && !d.sent && !d.received &&
              d.deviceEffectPossible == possible && d.attempt.deviceEffectPossible == possible &&
              d.attempt.clocks == clocks && !d.attempt.clockConflict && onlyReleaseOpen(d.open, false),
              "zero progress alone cannot rule out clocks");
    }

    ProbeChip chip(test.map);
    chip.fault(2).refuse = true;
    auto result = probeHost(baseline, chip.port(), 100, 3);
    check(chip.bus.sessions == 1 && result.detail.sent == n && result.detail.received == n &&
          result.detail.deviceEffectPossible && !result.detail.attempt.deviceEffectPossible,
          "new refusal cannot erase an earlier wake cycle");

    ProbeChip conflict(test.map);
    conflict.fault(2).report = SpiTransfer{n, n, 0, 0, ClockActivity::NotStarted};
    result = probeHost(baseline, conflict.port(), 100, 3);
    check(conflict.log.size() == 2 && !result.value && result.status == ProbeStatus::TransferError &&
          result.detail.attempt.clockConflict && result.detail.attempt.deviceEffectPossible &&
          result.detail.attempt.sent == n && result.detail.sent == n && result.detail.received == n,
          "contradictory clock evidence cannot publish a word or add known progress");

    ProbeChip overflow(test.map);
    overflow.fault(3).report = SpiTransfer{(std::numeric_limits<std::size_t>::max)(), 2};
    result = probeHost(baseline, overflow.port(), 100, 2);
    check(!result.value && result.detail.code == OperationCode::LengthMismatch &&
          result.detail.sent == 2 * n && result.detail.received == 2 * n + 2 &&
          result.detail.attempt.sent == (std::numeric_limits<std::size_t>::max)(), "impossible count cannot wrap totals");
}
} // namespace

int main() {
    vectors();
    constexpr auto c = SpiPdi::Compatibility;
    constexpr auto d = SpiPdi::Direct;
    for (const auto& test : {
        Profile{compat52, {Device::Lan9252, c, 0x1234, 0, 40'000'000, 40'000'000, true},
                8, 0x64, {11, 0, 0x74, 0, 0, 0, 0, 0}},
        Profile{compat53, {Device::Lan9253, c, 0x1234, 0, 40'000'000, 40'000'000, true},
                9, 0x64, {11, 0, 0x74, 4, 0, 0, 0, 0, 0}},
        Profile{compat54, {Device::Lan9254, c, 0x1234, 0, 40'000'000, 40'000'000, true},
                9, 0x64, {11, 0, 0x74, 4, 0, 0, 0, 0, 0}},
        Profile{direct53, {Device::Lan9253, d, 0x1234, 0, 40'000'000, 40'000'000, true},
                9, 0x3064, {11, 0x30, 0x74, 4, 0, 0, 0, 0, 0}},
        Profile{direct54, {Device::Lan9254, d, 0x1234, 0, 40'000'000, 40'000'000, true},
                9, 0x3064, {11, 0x30, 0x74, 4, 0, 0, 0, 0, 0}}
    }) {
        invalid(test);
        polling(test);
        faults(test);
        simultaneousFaults(test);
        clockEvidence(test);
    }
    return failures ? 1 : 0;
}
