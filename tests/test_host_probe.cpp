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

struct Bus {
    SpiObservation sample{10, 4};
    std::array<std::uint32_t, 6> response{pattern, ready, 0x92521234};
    std::array<Bytes, 6> frames{};
    std::array<std::size_t, 6> lengths{};
    std::size_t calls{}, failAt{}, resetAt{};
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
        auto expected = test.first;
        constexpr std::array<std::uint8_t, 3> offsets{0x64, 0x74, 0x50};
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            expected[2] = offsets[i];
            check(bus.frames[i] == expected && bus.lengths[i] == test.length,
                  "complete frame including SI termination, length and dummy");
        }
        Bus small;
        check(probeHost(profile, small.port(test.length - 1), 100, 1).status ==
              ProbeStatus::FrameTooLarge && small.calls == 0, "preflight counts every byte");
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
        check(probeHost(p, bus.port(), 100, 1).status == ProbeStatus::InvalidProfile,
              "profile rejected");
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
    check(probeHost(baseline, {}, 100, 1).status == ProbeStatus::InvalidPort, "missing port");
    check(probeHost(baseline, bus.port(), 100, 0).status == ProbeStatus::InvalidProfile,
          "no poll allowance");
    check(probeHost(baseline, bus.port(), 12, 1).status == ProbeStatus::Deadline, "wire cannot fit");
    check(probeHost(baseline, bus.port(), 14, 1).status == ProbeStatus::Deadline,
          "all three mandatory reads must fit before the first assertion");
    bus.sample.nowUs = -1;
    check(probeHost(baseline, bus.port(), 100, 1).status == ProbeStatus::ClockError, "negative time");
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
    check(probeHost(baseline, slow.port(), 100, 3).status == ProbeStatus::Deadline &&
          slow.calls == 1, "failed polls still cost clocks if time stops");
    Bus cold;
    cold.response = {0xFFFFFFFF, pattern, 0, ready, 0x92521234};
    auto result = probeHost(baseline, cold.port(), 100, 2);
    check(result.matched() && cold.calls == 5 && cold.frames[0] == cold.frames[1] &&
          cold.frames[2] == cold.frames[3], "cold start re-polls one register per CS");
    for (auto value : {0u, 0xFFFFFFFFu, 0x21436587u}) {
        Bus stuck;
        stuck.elapsed = 0;
        stuck.response.fill(value);
        result = probeHost(baseline, stuck.port(), 100, 4);
        check(result.status == ProbeStatus::ByteOrder && result.value == value &&
              stuck.calls == 4 && result.address == 0x64, "finite work even if time stalls");
    }
    Bus second;
    second.response[1] = 0xFFFFFFFF;
    result = probeHost(baseline, second.port(), 100, 3);
    check(result.status == ProbeStatus::FloatingBus && second.calls == 2, "floating READY");
    second = {};
    second.response[1] = 0;
    result = probeHost(baseline, second.port(), 100, 1);
    check(result.status == ProbeStatus::NotReady && second.calls == 2 &&
          result.phase == SystemRegister::HwCfg, "no early ID read");
    second = {};
    second.response[2] = 0x92531234;
    check(probeHost(baseline, second.port(), 100, 1).status == ProbeStatus::WrongDevice,
          "separate owner rejects different part");
    second = {};
    second.response[2] = 0x92521235;
    check(probeHost(baseline, second.port(), 100, 1).status == ProbeStatus::WrongRevision,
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
        check(out.status == ProbeStatus::Invalidated && !out.value && reset.calls == i, "reset invalidation");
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
} // namespace

int main() {
    vectors();
    invalid();
    polling();
    faults();
    return failures ? 1 : 0;
}
