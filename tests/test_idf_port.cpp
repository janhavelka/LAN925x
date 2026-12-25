#include "Port.h"
#include "support/ChipModel.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace {
using namespace fixture;
using namespace lan925x;

unsigned failures{};
void check(bool ok, const char* message) {
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", message);
    }
}

constexpr bringup::Board declaration{
    {Device::Lan9252, SpiPdi::Compatibility, 0x1234, 0, 20'000'000, 40'000'000, true},
    12, 11, 13, 10};

// Model the SDK borrow explicitly. A successful start leaves the entire
// transfer pending, even when it takes the clock past the deadline.
struct Fake {
    explicit Fake(Map map = compat52) : chip(map) {}
    ChipModel chip;
    int khz{20000}, freqError{}, acquireError{}, assertError{}, startError{}, csError{}, unlockError{};
    bool lateAcquire{}, resetAcquire{}, lateStart{}, lateSetup{}, echo{};
    std::string trace;
    const Byte* pendingTx{};
    Byte* pendingRx{};
    std::size_t count{};
    std::uintptr_t callerTx{}, callerRx{};

    SpiObservation observe() const { return {chip.bus.nowUs, chip.generation}; }
    int begin(const bringup::Board&) { trace += 'B'; return 0; }
    int frequencyKHz(int& actual) { trace += 'F'; actual = khz; return freqError; }
    int acquire() {
        trace += 'A';
        if (lateAcquire) chip.bus.nowUs = 1000;
        if (resetAcquire) chip.reset();
        return acquireError;
    }
    int select(bool active) {
        trace += active ? 'L' : 'H';
        check(!pendingRx && !pendingTx, "CS never changes while borrowing");
        return active ? assertError : csError;
    }
    void delayUs(unsigned us) {
        check(us == 1, "one microsecond per delay");
        if (lateSetup && trace.back() == 'L') chip.bus.nowUs = 1000;
        trace += '.';
        chip.bus.advance(us);
    }
    int start(const Byte* tx, Byte* rx, std::size_t size) {
        trace += 'S';
        check(!pendingTx && !pendingRx && reinterpret_cast<std::uintptr_t>(tx) != callerTx &&
              reinterpret_cast<std::uintptr_t>(rx) != callerRx &&
              reinterpret_cast<std::uintptr_t>(tx) % 4 == 0 &&
              reinterpret_cast<std::uintptr_t>(rx) % 4 == 0, "private aligned staging only");
        if (startError) return startError;
        pendingTx = tx;
        pendingRx = rx;
        count = size;
        if (lateStart) chip.bus.nowUs = 1000;
        return 0;
    }
    SpiTransfer finish() {
        trace += 'E';
        if (!pendingTx || !pendingRx) {
            check(false, "end only after successful start");
            return {};
        }
        SpiTransfer result{count, count};
        if (echo) std::copy_n(pendingTx, count, pendingRx);
        else result = chip.port().exchange(&chip, pendingTx, pendingRx, count, 1000);
        pendingTx = nullptr;
        pendingRx = nullptr;
        return result;
    }
    int release() {
        trace += 'U';
        check(!pendingTx && !pendingRx, "retired before unlock");
        return unlockError;
    }
};

using Owner = bringup::Port<Fake>;

void profiles() {
    for (auto map : {compat52, compat53, compat54, direct53, direct54}) {
        for (bool fast : {false, true}) {
            Fake sdk(map);
            Owner owner(sdk);
            auto settings = declaration;
            auto& p = settings.profile;
            p.device = map.part == 0x9252 ? Device::Lan9252 :
                       map.part == 0x9253 ? Device::Lan9253 : Device::Lan9254;
            p.pdi = map.pdi == 0x82 ? SpiPdi::Direct : SpiPdi::Compatibility;
            p.clockHz = fast ? 40'000'000 : 20'000'000;
            sdk.khz = fast ? 40000 : 20000;
            check(!owner.open(settings) && owner.actualKHz() == sdk.khz, "actual divider matches");
            const auto probe = probeHost(p, owner.port(), 1000, 3);
            check(probe.matched() && probe.attempts == 3 && sdk.chip.log.size() == 3 &&
                  sdk.trace == "BFAL.SE.H.UAL.SE.H.UAL.SE.H.U", "one CS per complete read");
            std::size_t total{};
            for (std::size_t i = 0; i < sdk.chip.log.size(); ++i) {
                const auto& s = sdk.chip.log[i];
                const Byte high = map.pdi == 0x82 ? 0x30 : 0;
                const Byte low = i == 0 ? 0x64 : i == 1 ? 0x74 : 0x50;
                Bytes expected{3, high, low, 0, 0, 0, 0};
                if (fast) {
                    expected = {11, high, low, 0, 0, 0, 0, 0};
                    if (map.part != 0x9252) expected.insert(expected.begin() + 3, 4);
                } else if (map.part != 0x9252) expected.back() = 0xFF;
                total += expected.size();
                check(s.requested == expected && s.miso.size() == expected.size() && s.released &&
                      !s.coreWrite && !s.launched && !s.staged, "exact read-only full-duplex frame");
            }
            check(probe.detail.sent == total && probe.detail.received == total, "wire totals");
        }
    }
}

void refusals() {
    for (int i = 0; i < 10; ++i) {
        auto b = declaration;
        switch (i) {
        case 0: b.cs = -1; break;
        case 1: b.mosi = b.miso; break;
        case 2: b.sck = 22; break;
        case 3: b.miso = 49; break;
        case 4: b.profile.revision.reset(); break;
        case 5: b.profile.externalEepromDefaults = false; break;
        case 6: b.profile.boardLimitHz = 19'999'999; break;
        case 7: b.profile.mode = 3; break;
        case 8: b.profile.pdi = SpiPdi::Direct; break;
        case 9: b.profile.clockHz = 30'000'000; break;
        }
        Fake sdk;
        Owner owner(sdk);
        check(owner.open(b) == Owner::refused && sdk.trace.empty(), "bad board silent");
    }
    for (int error : {0, 17}) {
        Fake sdk;
        Owner owner(sdk);
        sdk.khz = 20001;
        sdk.freqError = error;
        check(owner.open(declaration) == (error ? error : Owner::wrongClock), "frequency check");
        const auto probe = probeHost(declaration.profile, owner.port(), 1000, 3);
        check(!probe.matched() && !probe.detail.deviceEffectPossible && sdk.trace == "BF",
              "no CS on clock mismatch or query error");
    }
}

ProbeResult run(Fake& sdk, const char* trace) {
    Owner owner(sdk);
    check(!owner.open(declaration), "open");
    const auto probe = probeHost(declaration.profile, owner.port(), 1000, 3);
    const auto& d = probe.detail;
    check(probe.attempts == 1 && !probe.value && sdk.trace == trace &&
          !sdk.pendingRx && !sdk.pendingTx, "failure stops after one retired attempt");
    check(!d.open.transferNotRetired && !d.open.writePossiblyCommitted &&
          !d.open.csrCommandOutstanding && !d.open.fifoEngineActive &&
          !d.open.bufferPossiblyOpened && d.open.busNotReleased == (d.cleanupError != 0),
          "only release can remain open");
    check(!probeHost(declaration.profile, owner.port(), 2000, 3).matched() && sdk.trace == trace,
          "failed port stays closed");
    return probe;
}

void faults() {
    Fake denied;
    denied.acquireError = 21;
    const auto a = run(denied, "BFA");
    check(a.detail.nativeError == 21 && !a.detail.deviceEffectPossible, "refused before CS");

    Fake late;
    late.lateAcquire = true;
    check(run(late, "BFAU").status == ProbeStatus::Deadline, "expiry during acquisition");
    Fake reset;
    reset.resetAcquire = true;
    check(run(reset, "BFAU").status == ProbeStatus::Invalidated, "reset before CS");
    Fake setup;
    setup.lateSetup = true;
    check(run(setup, "BFAL..H.U").detail.deviceEffectPossible, "CS alone can wake");

    Fake low;
    low.assertError = 22;
    check(run(low, "BFAL.H.U").detail.nativeError == 22, "failed low still restores high");
    Fake start;
    start.startError = 23;
    start.csError = 24;
    const auto s = run(start, "BFAL.S.H.U");
    check(s.detail.nativeError == 23 && s.detail.cleanupError == 24 &&
          s.detail.deviceEffectPossible && !s.detail.sent, "start and CS failure");

    Fake end;
    end.lateStart = true;
    end.chip.fault(1).resetAfter = 7;
    end.chip.fault(1).report = SpiTransfer{7, 7, 25};
    end.unlockError = 26;
    const auto e = run(end, "BFAL.SE.H.U");
    check(e.status == ProbeStatus::Invalidated && e.detail.attempt.lateReturn() &&
          e.detail.nativeError == 25 && e.detail.cleanupError == 26 && e.detail.received == 7,
          "late start retired despite concurrent reset, transfer and unlock faults");

    Fake cleanup;
    cleanup.csError = 27;
    check(run(cleanup, "BFAL.SE.H.U").status == ProbeStatus::CleanupError, "failed CS release");
    Fake held;
    held.chip.fault(1).releaseAfter = 7;
    const auto h = run(held, "BFAL.SE.H.U");
    check(h.status == ProbeStatus::CleanupError && h.detail.cleanupError == -6 &&
          h.detail.open.busNotReleased && held.chip.bus.selected == &held.chip,
          "model reports an unreleased bus even after the GPIO call");
    Fake slow;
    slow.chip.fault(1).lateAfter = 7;
    check(run(slow, "BFAL.SE.H.U").status == ProbeStatus::Deadline, "late end discards word");
    Fake noClocks;
    noClocks.chip.fault(1).refuse = true;
    const auto refused = run(noClocks, "BFAL.SE.H.U");
    check(refused.detail.attempt.clocks == ClockActivity::Possible &&
          refused.detail.deviceEffectPossible && !refused.detail.attempt.clockConflict,
          "zero progress after manual CS cannot rule out wake");

    for (const auto counts : {SpiTransfer{7, 7}, SpiTransfer{7, 0}, SpiTransfer{0, 7}}) {
        Fake conflict;
        conflict.chip.fault(2).report = SpiTransfer{counts.sent, counts.received, 0, 0,
                                                  ClockActivity::NotStarted};
        Owner owner(conflict);
        check(!owner.open(declaration), "open for conflicting completion");
        const auto probe = probeHost(declaration.profile, owner.port(), 1000, 3);
        const auto& d = probe.detail;
        check(probe.status == ProbeStatus::TransferError && !probe.value && probe.attempts == 2 &&
              d.attempt.clockConflict && d.attempt.deviceEffectPossible &&
              d.attempt.sent == counts.sent && d.attempt.received == counts.received &&
              d.sent == 7 && d.received == 7 && !conflict.pendingTx && !conflict.pendingRx,
              "contradictory completion cannot publish or add known progress");
        check(!probeHost(declaration.profile, owner.port(), 2000, 3).matched() &&
              conflict.trace == "BFAL.SE.H.UAL.SE.H.U", "conflict retires and closes the port");
    }

    for (std::size_t cut = 0; cut < 7; ++cut) {
        Fake lost;
        lost.chip.asleep = true;
        lost.chip.fault(1).loseAfter = cut;
        const auto l = run(lost, "BFAL.SE.H.U");
        check(l.status == ProbeStatus::LengthMismatch && l.detail.received == cut &&
              l.detail.sent == 7 && lost.chip.log.front().wake, "lost RX after wake, no replay");
        Fake shortFrame;
        shortFrame.chip.fault(1).stopAfter = cut;
        const auto t = run(shortFrame, "BFAL.SE.H.U");
        check(t.detail.sent == cut && t.detail.received == cut, "short wire prefix");
    }
}

void budgets() {
    // At 20 MHz seven bytes take 2.8 us, plus three 1 us delays.
    for (int extra : {0, 1}) {
        Fake sdk;
        Owner owner(sdk);
        check(!owner.open(declaration), "open for deadline test");
        const auto port = owner.port();
        const Bytes tx{3, 0, 0x64, 0, 0, 0, 0};
        Bytes rx(7);
        const auto t = port.exchange(port.context, tx.data(), rx.data(), 7, sdk.chip.bus.nowUs + 6 + extra);
        check(extra ? t.sent == 7 && sdk.trace == "BFAL.SE.H.U"
                    : t.clocks == ClockActivity::NotStarted && sdk.trace == "BF",
              "reserve setup, hold and idle against exclusive deadline");
    }
    Fake idle;
    idle.chip.elapsed = 987; // Start at 10 and reach 1000 on the idle delay.
    check(run(idle, "BFAL.SE.H.U").status == ProbeStatus::Deadline, "late only at idle");
}

void storage() {
    Fake sdk, other;
    Owner owner(sdk), second(other);
    check(!owner.open(declaration) && !second.open(declaration), "independent owners");
    auto port = owner.port();
    alignas(4) std::array<Byte, 67> tx{}, rx{};
    sdk.callerTx = reinterpret_cast<std::uintptr_t>(tx.data() + 1);
    sdk.callerRx = reinterpret_cast<std::uintptr_t>(rx.data() + 1);
    sdk.echo = true;
    tx.fill(0x54);
    for (std::size_t n = 0; n <= 65; ++n) {
        rx.fill(0xA5);
        const auto before = sdk.trace;
        const auto t = port.exchange(port.context, tx.data() + 1, rx.data() + 1, n, 1000);
        const bool ok = n > 0 && n <= 64;
        check(port.maxBytes == 64 && (t.nativeError == 0) == ok &&
              sdk.trace == before + (ok ? "AL.SE.H.U" : ""), "complete frame or silent refusal");
        const auto after = rx;
        if (sdk.pendingRx) sdk.finish(); // Simulate any remaining completion after return.
        check(!sdk.pendingTx && !sdk.pendingRx && rx == after, "no retained buffers or late RX");
        for (std::size_t i = 0; i < rx.size(); ++i)
            check(rx[i] == (ok && i > 0 && i <= n ? 0x54 : 0xA5), "exact RX extent");
    }
    sdk.chip.reset();
    check(!probeHost(declaration.profile, port, 1000, 3).matched() &&
          probeHost(declaration.profile, second.port(), 1000, 3).matched(), "isolated invalidation");
}
} // namespace

int main() {
    profiles();
    refusals();
    faults();
    budgets();
    storage();
    return failures ? 1 : 0;
}
