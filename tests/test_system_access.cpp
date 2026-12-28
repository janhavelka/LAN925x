#include "support/ChipModel.h"
#include "SystemAccess.h"
#include "SystemTiming.h"

#include <algorithm>
#include <cstdio>

namespace {
using namespace fixture;
using namespace lan925x;
using namespace lan925x::detail;
using S = SystemRegister;
using C = OperationCode;

unsigned failures{};
void check(bool ok, const char* label) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", label);
    }
}

// Independent vectors from tables 5-2/3. Test elapsed time on either
// side, including clocks that fall short by a fraction of a nanosecond.
void timing() {
    struct Case { S afterWrite, beforeRead; unsigned ns; };
    constexpr Case cases[]{
        {S::IntEn, S::IntEn, 45}, {S::IntEn, S::IntSts, 60},
        {S::IntEn, S::IrqCfg, 90}, {S::IrqCfg, S::IrqCfg, 60},
        {S::IntSts, S::IntSts, 170}, {S::IntSts, S::IrqCfg, 180},
        {S::PmtCtrl, S::IntSts, 160}, {S::PmtCtrl, S::PmtCtrl, 165},
        {S::PmtCtrl, S::IrqCfg, 170}, {S::GptCfg, S::GptCnt, 170},
        {S::GptCfg, S::GptCfg, 55}, {S::PramWriteData, S::PramWriteCmd, 50}
    };
    const auto boundary = [](unsigned actual, unsigned expected) {
        check(actual == expected && !intervalFits(actual, expected - 1, 0, 1) &&
              intervalFits(actual, expected, 0, 1) && intervalFits(actual, expected + 1, 0, 1),
              "dependent read limit in ns");
        check(!intervalFits(actual, expected - 25, 2, 80'000'001) &&
              intervalFits(actual, expected - 25, 2, 80'000'000), "never round clocks up");
    };
    for (const auto& test : cases)
        boundary(readDelayNs(AccessKind::Write, test.afterWrite, test.beforeRead), test.ns);
    boundary(readDelayNs(AccessKind::Read, S::PramReadData, S::PramReadCmd), 50);
    check(readDelayNs(AccessKind::Read, S::IntSts, S::IrqCfg) == 0 &&
          readDelayNs(AccessKind::Write, S::PramReadData, S::PramReadCmd) == 45,
          "direction matters");
    check(intervalFits(350, 50, 24, 80'000'000) && !intervalFits(351, 50, 24, 80'000'000) &&
          !intervalFits(180, 50, 6, 80'000'000) && !intervalFits(0, 0, 0, 0) &&
          intervalFits(UINT32_MAX, UINT32_MAX, UINT32_MAX, 1) &&
          !intervalFits(1'000'000'001, 0, UINT32_MAX, UINT32_MAX), "clock arithmetic");
}

struct Target {
    Map map;
    Device device;
    SpiPdi pdi;
    Byte high;
    bool modern;
};

// Only the mask storage under test. INT_EN, 52 p. 61, 53/54 p. 67.
// No software interrupt, reserved bits or IRQ service.
struct MaskChip : ChipModel {
    Word mask{};
    unsigned writes{}, reads{};

    explicit MaskChip(Map wiring) : ChipModel(wiring) {
        hooks.system = [this](std::uint16_t address, std::size_t n, bool write, Word& word) {
            if (address != (map.pdi == 0x82 ? 0x305C : 0x005C) || n != 4) return false;
            if (write) {
                if (word & ~0x4C0A0001u) return false;
                ++writes;
                mask = word;
            } else {
                ++reads;
                word = mask;
            }
            return true;
        };
        hooks.reset = [this](bool) { mask = 0; };
        interruptOutput = map.part != 0x9252;
        core[0x220] = 0x53;
        core[0x221] = 0x59;
        dummyStatus = 0x4B;
    }
};

bool clean(const OpenConditions& o, bool release = false, bool uncertain = false) {
    return o.busNotReleased == release && o.writePossiblyCommitted == uncertain &&
           !o.transferNotRetired && !o.csrCommandOutstanding && !o.fifoEngineActive &&
           !o.bufferPossiblyOpened;
}

void frames(Target t, SpiProfile p) {
    const bool fast = p.clockHz > 30'000'000;
    const Byte hi = t.high;
    const Byte poison = 0xDE;
    const Bytes write{2, hi, 0x5C, 1, 0, 0x0A, 0x4C};
    const Bytes read = fast
        ? (t.modern ? Bytes{11, hi, 0x5C, 4, 0, 0, 0, 0, 0}
                    : Bytes{11, 0, 0x5C, 0, 0, 0, 0, 0})
        : (t.modern ? Bytes{3, hi, 0x5C, 0, 0, 0, 255}
                    : Bytes{3, 0, 0x5C, 0, 0, 0, 0});
    Bytes prefix = t.modern ? Bytes{poison, 0x53, 0x59} : Bytes(3, poison);
    Bytes writeRx = prefix;
    writeRx.resize(7, poison);
    if (fast) {
        prefix.push_back(poison);
        if (t.modern) prefix.push_back(0x4B);
    }
    prefix.insert(prefix.end(), {1, 0, 0x0A, 0x4C});

    MaskChip chip(t.map);
    const auto spiPort = chip.port(read.size());
    SpiSystem spi(p, spiPort, 100, t.modern);
    SystemAccess& system = spi;
    const auto w = system.write(S::IntEn, 0x4C0A0001);
    const auto r = system.read(S::IntEn);
    const auto address = t.modern ? std::optional<unsigned>{0x5953} : std::nullopt;
    const auto status = t.modern && fast ? std::optional<unsigned>{0x4B} : std::nullopt;
    check(w.detail.code == C::Success && !w.value && w.addressSample == address &&
          !w.dummySample && clean(w.detail.open) && w.detail.attempts == 1 &&
          w.detail.sent == 7 && w.detail.received == 7 && w.detail.space == RegisterPath::System &&
          w.detail.offset == (hi ? 0x305Cu : 0x5Cu), "aligned system write");
    check(r.detail.code == C::Success && r.value == 0x4C0A0001 && r.addressSample == address &&
          r.dummySample == status && clean(r.detail.open) && r.detail.attempts == 2 &&
          r.detail.sent == 7 + read.size() && r.detail.received == r.detail.sent &&
          r.detail.offset == w.detail.offset, "payload and earlier samples are separate");
    check(chip.writes == 1 && chip.reads == 1 && chip.bus.sessions == 2 && !chip.bus.selected &&
          chip.log.size() == 2 && chip.log[0].requested == write && chip.log[0].miso == writeRx &&
          chip.log[1].requested == read && chip.log[1].miso == prefix, "exact full duplex");
    for (const auto& s : chip.log)
        check(s.deadline == 100 && s.released && s.error == Error::None &&
              s.clocked == s.requested.size() && s.reported.received == s.clocked, "one CS per frame");
    for (bool writing : {false, true}) {
        const auto& tx = writing ? write : read;
        const auto& rx = writing ? writeRx : prefix;
        for (std::size_t n = 0; n < tx.size(); ++n) {
            MaskChip cut(t.map);
            cut.mask = 0x4C0A0001;
            cut.fault(1).stopAfter = n;
            const auto interruptedPort = cut.port();
            SpiSystem interrupted(p, interruptedPort, 100, t.modern);
            const auto part = writing ? interrupted.write(S::IntEn, 0x4C0A0001)
                                      : interrupted.read(S::IntEn);
            check(part.detail.code == C::LengthMismatch && part.detail.sent == n &&
                  part.detail.received == n && clean(part.detail.open, false, writing) &&
                  !part.addressSample && !part.dummySample && !part.value && !cut.writes &&
                  cut.bus.sessions == 1 && cut.log.size() == 1 && cut.log[0].requested == tx &&
                  cut.log[0].miso.size() == n &&
                  std::equal(cut.log[0].miso.begin(), cut.log[0].miso.end(), rx.begin()),
                  "early CS preserves physical prefix only");
        }
    }
    if (fast) {
        // Elapsed idle time cannot make a shortened FASTREAD valid.
        chip.bus.advance(1'000);
        auto missing = read;
        missing.erase(missing.end() - 5);
        Bytes rx(missing.size());
        const auto port = chip.port();
        const auto op = port.exchange(port.context, missing.data(), rx.data(), missing.size(), 2000);
        check(op.nativeError && chip.log.back().error == Error::Short, "dummy clocks mandatory");
    }
    MaskChip disabled(t.map);
    disabled.interruptOutput = false;
    const auto plainPort = disabled.port();
    SpiSystem plain(p, plainPort, 100);
    const auto zero = plain.write(S::IntEn, 0);
    const auto empty = plain.read(S::IntEn);
    check(zero.detail.code == C::Success && !zero.addressSample && !empty.addressSample &&
          !empty.dummySample && empty.value == 0 && disabled.writes == 1, "disabled output and zero data");
}

void refusals(Target t, SpiProfile p) {
    MaskChip chip(t.map);
    auto port = chip.port();
    port.observe = [](void*) {
        check(false, "bad request sampled time");
        return SpiObservation{};
    };
    const auto reject = [](SystemReply r, C code = C::InvalidRequest) {
        check(r.detail.code == code && !r.detail.attempts && !r.detail.deviceEffectPossible &&
              !r.value && clean(r.detail.open), "silent refusal");
    };
    reject(SpiSystem(p, port, 100).write(S::IdRev, 1));
    reject(SpiSystem(p, port, 100).read(S::PramWriteData));
    reject(SpiSystem(p, port, 100).write(S::PramReadData, 1));
    reject(SpiSystem(p, port, 100).read(S::IntEn, 1));
    reject(SpiSystem(p, port, 100).write(S::PramWriteData, 1, 8));
    reject(SpiSystem(p, port, 100).read(static_cast<S>(255)));
    if (t.high) reject(SpiSystem(p, port, 100).write(S::CsrCmd, 0));
    if (!t.modern) reject(SpiSystem(p, port, 100, true).read(S::IntEn));
    const SpiPort missing{};
    reject(SpiSystem(p, missing, 100).write(S::IntEn, 0), C::InvalidPort);
    const auto tooSmall = chip.port(6);
    reject(SpiSystem(p, tooSmall, 100).write(S::IntEn, 0), C::FrameTooLarge);
    const auto normal = chip.port();
    reject(SpiSystem(p, normal, 12).write(S::IntEn, 0), C::Deadline);
    p.externalEepromDefaults = false;
    reject(SpiSystem(p, port, 100).write(S::IntEn, 1));
    p.externalEepromDefaults = true;
    --p.boardLimitHz;
    reject(SpiSystem(p, port, 100).write(S::IntEn, 1));
    p.clockHz = p.boardLimitHz = 80'000'001;
    reject(SpiSystem(p, port, 100).write(S::IntEn, 1));
    check(!hostReadBytes(p) && chip.log.empty() && !chip.bus.sessions, "no CS on refusal");
}

void reservations(Target t, SpiProfile p) {
    // Frozen clock. Reserve the prior seven-byte write plus 65,536 reads.
    // Round the combined wire time up once, then apply the exclusive deadline.
    struct Case { std::uint32_t hz; std::int64_t wireUs; };
    for (auto test : {Case{20'000'000, 183'504}, Case{40'000'000, t.modern ? 117'967 : 104'859}}) {
        p.clockHz = p.boardLimitHz = test.hz;
        for (bool fits : {false, true}) {
            MaskChip chip(t.map);
            chip.bus.nowUs = chip.elapsed = 0;
            const auto systemPort = chip.port();
            SpiSystem system(p, systemPort, test.wireUs + (fits ? 1 : 0));
            check(system.write(S::IntEn, 1).detail.code == C::Success, "reservation setup");
            const auto r = system.read(S::IntEn, 0, UINT16_MAX);
            check(r.detail.code == (fits ? C::Success : C::Deadline) &&
                  r.value == (fits ? std::optional<Word>{1} : std::nullopt) &&
                  r.detail.attempts == (fits ? 2u : 1u) && chip.bus.sessions == r.detail.attempts &&
                  chip.writes == 1 && chip.reads == (fits ? 1u : 0u),
                  "maximum reservation includes prior clocks without wrapping");
        }
    }
}

void faults(Target t, SpiProfile p) {
    enum FaultCase { Refusal, Short, Lost, Late, Reset, Held, Combined, Unknown };
    for (auto scenario : {Refusal, Short, Lost, Late, Reset, Held, Combined, Unknown}) {
        MaskChip chip(t.map);
        auto& f = chip.fault(1);
        C expected{};
        switch (scenario) {
        case Refusal: f.refuse = true; expected = C::TransferError; break;
        case Short: f.stopAfter = 6; expected = C::LengthMismatch; break;
        case Lost: f.loseAfter = 0; expected = C::LengthMismatch; break;
        case Late: f.lateAfter = 7; expected = C::Deadline; break;
        case Reset: f.resetAfter = 7; expected = C::Invalidated; break;
        case Held: f.releaseAfter = 7; expected = C::CleanupError; break;
        case Combined:
            f.lateAfter = f.resetAfter = f.releaseAfter = 7;
            f.report = SpiTransfer{7, 0, -4, -6};
            expected = C::TransferError;
            break;
        case Unknown: f.report = SpiTransfer{0, 0, -4, 0}; expected = C::TransferError; break;
        }
        const auto systemPort = chip.port(7);
        SpiSystem system(p, systemPort, 100, t.modern);
        const auto reply = system.write(S::IntEn, 0x4C0A0001);
        const auto& d = reply.detail;
        const bool held = scenario == Held || scenario == Combined;
        const bool started = scenario != Refusal;
        const auto sent = !started || scenario == Unknown ? 0u : scenario == Short ? 6u : 7u;
        const auto received = scenario == Lost || scenario == Combined ? 0u : sent;
        const auto native = !started ? -9 : scenario == Combined || scenario == Unknown ? -4 : 0;
        check(!reply.value && !reply.addressSample && !reply.dummySample &&
              d.code == expected && d.attempts == 1 && d.attempt.requested == 7 &&
              d.sent == sent && d.received == received && d.nativeError == native &&
              clean(d.open, held, started) && d.deviceEffectPossible == started &&
              d.attempt.lateReturn() == (scenario == Late || scenario == Combined) &&
              d.attempt.generationChanged == (scenario == Reset || scenario == Combined) &&
              d.cleanupError == (held ? -6 : 0), "write failures retain concurrent evidence");
        check(system.write(S::IntEn, 1).detail.code == expected &&
              chip.log.size() == 1 && chip.writes == (started && scenario != Short ? 1u : 0u) &&
              chip.bus.sessions == (started ? 1u : 0u) &&
              chip.log.front().systemWriteUncertain == (scenario == Short && t.high),
              "failed operation cannot replay the write");
    }
    MaskChip chip(t.map);
    chip.fault(2).loseAfter = 5;
    const auto spiPort = chip.port();
    SpiSystem spi(p, spiPort, 100, t.modern);
    check(spi.write(S::IntEn, 1).detail.code == C::Success, "setup write");
    const auto lost = spi.read(S::IntEn);
    check(lost.detail.code == C::LengthMismatch && !lost.value && !lost.addressSample &&
          !lost.dummySample && clean(lost.detail.open) && lost.detail.received == 12 &&
          chip.writes == 1 && chip.reads == 1 && chip.bus.sessions == 2, "discard incomplete samples");
}

} // namespace

int main() {
    timing();
    constexpr auto compat = SpiPdi::Compatibility;
    constexpr auto direct = SpiPdi::Direct;
    constexpr Target targets[]{
        {compat52, Device::Lan9252, compat, 0, false},
        {compat53, Device::Lan9253, compat, 0, true},
        {compat54, Device::Lan9254, compat, 0, true},
        {direct53, Device::Lan9253, direct, 0x30, true},
        {direct54, Device::Lan9254, direct, 0x30, true}
    };
    for (const auto& t : targets) {
        SpiProfile p{t.device, t.pdi, 0x1234, 0, 40'000'000, 40'000'000, true};
        refusals(t, p);
        reservations(t, p);
        faults(t, p);
        for (auto hz : {10'000'000u, 12'000'000u, 20'000'000u, 30'000'000u,
                        30'000'001u, 40'000'000u, 80'000'000u}) {
            p.clockHz = p.boardLimitHz = hz;
            frames(t, p);
        }
    }
    return failures ? 1 : 0;
}
