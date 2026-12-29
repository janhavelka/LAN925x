#pragma once

#include "Lan925xCli.h"
#include "Port.h"
#include <cstdio>

namespace bringup {

inline void report(const lan925x::OperationResult& r) {
    const auto& o = r.open;
    std::printf("op=%u phase=%u code=%u offset=%lu tx=%lu rx=%lu native=%ld cleanup=%ld late=%u effect=%u "
                "generationChanged=%u invalidTime=%u deadlineReached=%u "
                "open=%u%u%u%u%u%u%u%u%u%u\n",
                unsigned(r.operation), unsigned(r.phase), unsigned(r.code),
                static_cast<unsigned long>(r.offset), static_cast<unsigned long>(r.sent),
                static_cast<unsigned long>(r.received),
                static_cast<long>(r.nativeError), static_cast<long>(r.cleanupError),
                unsigned(r.attempt.lateReturn()), unsigned(r.deviceEffectPossible),
                unsigned(r.attempt.generationChanged), unsigned(r.attempt.invalidTime),
                unsigned(r.attempt.deadlineReached),
                unsigned(o.transferNotRetired), unsigned(o.busNotReleased), unsigned(o.csrCommandOutstanding),
                unsigned(o.fifoEngineActive), unsigned(o.bufferPossiblyOpened), unsigned(o.writePossiblyCommitted),
                unsigned(o.eepromClaimUnresolved), unsigned(o.eepromCommandOutstanding),
                unsigned(o.miiClaimUnresolved), unsigned(o.miiCommandOutstanding));
}

struct Input {
    int pin;
    bool activeHigh;
};

struct Fixture {
    Board board;
    lan925x::StartupBoard startup;
    std::uint32_t firmware, words;
    Input irq, sync;
    bool verified, isolatedPeer, resetIsolated, miiAssigned, eepromAssigned, clearTimer;

    // A board must opt into changing the ESC's IRQ output separately.
    lan925x::IrqPin drive{lan925x::IrqPin::Disabled};
    std::uint8_t interval10Us{};
#if LAN925X_CAMPAIGN
    std::optional<std::uint16_t> campaignStraps{};

    static lan925x::OperationResult validate(const lan925x::CompatibilityResult& result,
                                             std::optional<std::uint16_t> straps) {
        auto detail = result.detail;
        // The generic startup recipe reports these fields. The campaign
        // additionally depends on exact pad routing and PDI-owned AL Control.
        if (straps && detail.code == lan925x::OperationCode::Success &&
            (result.validation.straps != straps || result.validation.deviceEmulation != false))
            detail.code = lan925x::OperationCode::ConfigurationMismatch;
        return detail;
    }
#endif

    lan925x::examples::Setup setup() const {
        return {board.profile, startup, verified, false, isolatedPeer, resetIsolated,
                miiAssigned, eepromAssigned, words};
    }
};

// No callbacks. Reject a partial declaration before even preloading CS.
inline bool admitted(const Fixture* f) {
    if (!f || !f->verified || !f->firmware || !valid(f->board)) return false;
    const auto& b = f->board;
    // The existing fixture cases and raw measurement frames are for
    // Microchip SPI. The separate read-only probe supports PDI 05h.
    if (b.profile.pdi == lan925x::SpiPdi::Beckhoff) return false;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    // The existing fixture procedures assume static framing and no WAIT_ACK GPIO.
    if (b.profile.segments || b.profile.setConfig || b.profile.longFrames) return false;
#endif
    for (int pin : {f->irq.pin, f->sync.pin}) {
        if (!validPin(pin) ||
            pin == b.sck || pin == b.mosi || pin == b.miso || pin == b.cs) return false;
    }
    const auto width = f->startup.addressBytes;
    return f->irq.pin != f->sync.pin &&
           ((width == 1 && f->words >= 64 && f->words <= 1024) ||
            (width == 2 && f->words >= 2048 && f->words <= 262144)) &&
           lan925x::StartupRecipe(b.profile, f->startup, 1).next().has_value();
}

inline bool canArm(const Fixture& f) {
    using Pin = lan925x::IrqPin;
    return f.irq.activeHigh ? f.drive == Pin::PushPullHigh :
           (f.drive == Pin::OpenDrainLow || f.drive == Pin::PushPullLow);
}

enum class Mode {
    Offline, Console, Monitor, Arm,
#if LAN925X_CAMPAIGN
    Campaign,
#endif
#if LAN925X_BENCH_FRAME
    Bench,
#endif
};

inline Mode selectMode(const Fixture* f, std::string_view line) {
    if (!admitted(f)) return Mode::Offline;
#if LAN925X_CAMPAIGN
    if (line == "campaign" && f->board.profile.pdi == lan925x::SpiPdi::Compatibility)
        return Mode::Campaign;
#endif
    if (line == "console") return Mode::Console;
    if (line == "monitor") return Mode::Monitor;
    if (line == "monitor ARM" && canArm(*f)) return Mode::Arm;
#if LAN925X_BENCH_FRAME
    if (line == "bench CONFIRM") return Mode::Bench;
#endif
    return Mode::Offline;
}

// The critical section protects this batch independently of the notification.
// Keep the first time for each input through coalescing.
struct Edges {
    std::int64_t irqUs{-1}, syncUs{-1};
    std::uint32_t count{};

    void signal(bool sync, std::int64_t now) {
        auto& first = sync ? syncUs : irqUs;
        if (first < 0) first = now;
        if (count < UINT32_MAX) ++count;
    }

    Edges take() {
        const auto batch = *this;
        *this = {};
        return batch;
    }
};

inline std::int64_t deadline(std::int64_t now, int us) {
    return now >= 0 && now <= INT64_MAX - us ? now + us : 0;
}

// Pending notifications can bypass every timed wait. Give the idle task
// a chance to run even when edges arrive faster than console output.
struct WakeBurst {
    unsigned consecutive{};

    bool pause(bool notified) {
        if (notified && ++consecutive < 4) return false;
        consecutive = 0;
        return notified;
    }
};

struct Observation {
    bool generationChanged{}, invalidTime{}, deadlineReached{};

    void check(lan925x::SpiObservation start, lan925x::SpiObservation end, std::int64_t until) {
        generationChanged = end.generation != start.generation;
        invalidTime = start.nowUs < 0 || end.nowUs < start.nowUs;
        deadlineReached = end.nowUs >= until;
    }

    bool valid() const { return !generationChanged && !invalidTime && !deadlineReached; }
};

struct Dispatch {
    Edges edges;
    std::int64_t ownerUs{}, firstCsUs{-1};
    unsigned passes{}, calls{};
    std::uint32_t initialIrq{}, residualIrq{}, initialAl{}, residualAl{};
    bool irqLevel{}, syncLevel{}, exhausted{}, timerCleared{};
    lan925x::OperationResult last{};
    Observation inputs{};
#if LAN925X_CAMPAIGN
    std::optional<std::uint16_t> control{};
#endif

    bool complete() const {
        return last.code == lan925x::OperationCode::Success && inputs.valid();
    }
};

// One binding for the selected mode. Never share controller state with a
// console or allow a raw transfer between steps of a controller operation.
template<class Backend>
class Monitor {
public:
    Monitor(Port<Backend>& port, const Fixture& f)
        : owner(port), chip(port.port(), f.board.profile, f.startup), clearTimer(f.clearTimer),
          drive(canArm(f) ? f.drive : lan925x::IrqPin::Disabled), interval(f.interval10Us) {
#if LAN925X_CAMPAIGN
        straps = f.campaignStraps;
#endif
    }

    lan925x::OperationResult startup() {
        const auto spi = owner.port();
        const auto result = chip.startup(deadline(spi.observe(spi.context).nowUs, 2000), {2,1,1});
#if LAN925X_CAMPAIGN
        return Fixture::validate(result, straps);
#else
        return result.detail;
#endif
    }

    // Only the explicit ARM mode on an isolated, declared IRQ net.
    // Replace ordinary sources before enabling the output, preserving SW_INT_EN.
    struct Arming {
        lan925x::OperationResult sources{}, gate{};
    };

    Arming arm(std::uint32_t mask = lan925x::irq::etherCat | lan925x::irq::timer) {
        using namespace lan925x;
        if (drive == IrqPin::Disabled) return {};
        const auto spi = owner.port();
        const auto until = deadline(spi.observe(spi.context).nowUs, 2000);
        const auto sources = chip.setIrqSources(mask, until);
        if (sources.code != OperationCode::Success) return {sources};
        return {sources, chip.configureIrq(drive, true, interval, false, until)};
    }

#if LAN925X_CAMPAIGN
    // Only the isolated campaign owner may request this one AL Control
    // acknowledgement. Spend it before the first potentially consuming CS.
    lan925x::OperationResult armControl(void (*afterTimer)() = nullptr) {
        using namespace lan925x;
        const auto spi = owner.port();
        Controller::EventRegisters regs(chip);
        auto r = regs.startMask(1, deadline(spi.observe(spi.context).nowUs, 2000), 1);
        while (r.detail.code == OperationCode::Pending) r = regs.check();
        consume = r.detail.code == OperationCode::Success;
        afterClear = afterTimer;
        return r.detail;
    }

    lan925x::OperationResult stimulus(bool start) {
        const auto spi = owner.port();
        const auto until = deadline(spi.observe(spi.context).nowUs, 2000);
        if (!start) return chip.stopTimer(until);
        const auto load = chip.loadTimer(9, until);
        if (load.code != lan925x::OperationCode::Success) return load;
        return chip.enableTimer(until);
    }
#endif

    template<class Levels>
    Dispatch service(Edges batch, std::int64_t now, Levels levels) {
        using namespace lan925x;
        Dispatch d{batch, now};
        owner.beginTiming();
        const auto until = deadline(now, 4000);
        const auto spi = owner.port();
        const auto start = spi.observe(spi.context);
        d.inputs.check({now, start.generation}, start, until);
        if (!d.inputs.valid()) return d;
        const auto record = [&](OperationResult result) {
            d.last = result;
            d.calls += result.attempts;
            d.firstCsUs = owner.firstCsUs();
            return result.code == OperationCode::Success;
        };
        // One absolute budget, two passes, at most 23 exchanges each.
        // A campaign AL owner may add four exchanges once in this dispatch.
        // Poll even if neither input rose.
        for (unsigned i = 0; i < 2; ++i) {
            ++d.passes;
            const auto before = chip.readIrq(until);
            if (!record(before.detail)) return d;
            if (!i) d.initialIrq = before.snapshot->status;
            if (clearTimer && (before.snapshot->pending() & irq::timer)) {
                if (!record(chip.clearIrq(irq::timer, until))) return d;
                d.timerCleared = true;
#if LAN925X_CAMPAIGN
                if (afterClear) afterClear();
#endif
            }
            Controller::EventPass pass(chip);
            auto step = pass.poll(until, 1);
            while (step.code == OperationCode::Pending) step = pass.check();
            if (!record(step)) return d;
            if (!i) d.initialAl = pass.initial()->request;
#if LAN925X_CAMPAIGN
            if (consume && (pass.initial()->causes & 1u)) {
                consume = false;
                step = pass.consumeControl();
                while (step.code == OperationCode::Pending) step = pass.check();
                if (!record(step)) return d;
                d.control = pass.control().control;
            }
#endif
            step = pass.recheck();
            while (step.code == OperationCode::Pending) step = pass.check();
            if (!record(step)) return d;
            d.residualAl = pass.residual()->request;
            const auto after = chip.readIrq(until);
            if (!record(after.detail)) return d;
            d.residualIrq = after.snapshot->status;
            const auto sample = spi.observe(spi.context);
            d.inputs.check(start, sample, until);
            if (!d.inputs.valid()) return d;
            levels(d.irqLevel, d.syncLevel);
            d.inputs.check(sample, spi.observe(spi.context), until);
            if (!d.inputs.valid()) return d;
            if (!after.snapshot->pending() && !pass.residual()->causes &&
                !d.irqLevel && !d.syncLevel) return d;
        }
        d.exhausted = true;
        return d;
    }

#if LAN925X_BENCH_FRAME
    struct Measurement {
        lan925x::SpiTransfer wire{0,0,Port<Backend>::refused,0,lan925x::ClockActivity::NotStarted};
        std::uint8_t rx[capacity]{};
        bool attempted{}, complete{};
        Observation timing{};
        lan925x::OperationResult validation{};
    };

    // The private declaration supplies the entire command, including all
    // dummy clocks. Only use frames for which startup is safe on completion.
    template<std::size_t N>
    Measurement benchFrame(const std::uint8_t (&tx)[N]) {
        static_assert(N > 0 && N <= capacity);
        return benchFrame(tx, N, nullptr);
    }

#if LAN925X_CAMPAIGN
    // The staging write and launch must retire in order, before startup.
    Measurement benchLaunch(bool fifo) {
        constexpr std::uint8_t span[]{2,3,8,0,16,4,0};
        constexpr std::uint8_t read[]{2,3,12,0,0,0,128};
        constexpr std::uint8_t low[]{2,3,0,232,3,0,0};
        constexpr std::uint8_t write[]{2,3,4,144,9,4,128};
        return fifo ? benchFrame(span, 7, read) : benchFrame(low, 7, write);
    }
#endif

private:
    Measurement benchFrame(const std::uint8_t* tx, std::size_t bytes, const std::uint8_t* launch) {
        Measurement m;
        if (spent || chip.state() != lan925x::AccessState::Closed) return m;
        spent = true;
        const auto spi = owner.port();
        const auto start = spi.observe(spi.context);
        const auto until = deadline(start.nowUs, 2000);
        if (!until) {
            m.timing.invalidTime = true;
            return m;
        }
        m.attempted = true;
        auto prior = start;
        for (auto frame : {tx, launch}) {
            if (!frame) break;
            m.wire = spi.exchange(spi.context, frame, m.rx, bytes, until);
            const auto end = spi.observe(spi.context);
            m.timing.check(prior, end, until);
            prior = end;
            const auto& w = m.wire;
            if (w.clocks == lan925x::ClockActivity::NotStarted || w.nativeError || w.cleanupError ||
                w.sent != bytes || w.received != bytes || !m.timing.valid()) return m;
        }
        m.complete = true;
        m.validation = startup();
        return m;
    }
#endif

private:
    Port<Backend>& owner;
    lan925x::Controller chip;
    bool clearTimer;
    lan925x::IrqPin drive;
    std::uint8_t interval;
#if LAN925X_CAMPAIGN
    std::optional<std::uint16_t> straps{};
    bool consume{};
    void (*afterClear)(){};
#endif
#if LAN925X_BENCH_FRAME
    bool spent{};
#endif
};

} // namespace bringup
