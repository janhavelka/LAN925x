#pragma once

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS

#include <LAN925x/Controller.h>
#include <LAN925x/StartupRecipe.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <tuple>

namespace bringup {

struct ParallelPins {
    std::array<int, 16> ad{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};
    int cs{-1}, rd{-1}, wr{-1}, aleLow{-1}, aleHigh{-1};
    std::array<int, 2> be{-1,-1};
    int wait{-1};
};

struct ParallelBoard {
    ParallelPins pins;
    lan925x::ParallelProfile profile;
    std::uint16_t designRevision;
    lan925x::StartupBoard startup;
};

constexpr bool parallelPin(int pin) {
    // ESP32-S3 pad holes, straps, USB, all flash/PSRAM candidates and UART0.
    return pin >= 0 && pin <= 48 && pin != 0 && pin != 3 && pin != 45 && pin != 46 &&
           (pin < 19 || pin > 20) && (pin < 22 || pin > 37) && pin != 43 && pin != 44;
}

inline std::uint64_t parallelPinMask(const ParallelBoard& board) {
    const auto& p = board.profile;
    const auto& pins = board.pins;
    if (p.addressing != lan925x::ParallelAddressing::DualLatch ||
        (p.dataBits != 8 && p.dataBits != 16) ||
        !lan925x::StartupRecipe(p, board.designRevision, board.startup, 1).next()) return 0;

    std::uint64_t mask{};
    const auto add = [&](int pin, bool required) {
        if (!required) return pin == -1;
        if (!parallelPin(pin)) return false;
        const auto bit = std::uint64_t{1} << pin;
        if (mask & bit) return false;
        mask |= bit;
        return true;
    };
    for (unsigned i = 0; i < pins.ad.size(); ++i)
        if (!add(pins.ad[i], i < p.dataBits)) return 0;
    for (int pin : {pins.cs, pins.rd, pins.wr, pins.aleLow, pins.aleHigh})
        if (!add(pin, true)) return 0;
    for (int pin : pins.be)
        if (!add(pin, p.byteEnablesConnected)) return 0;
    if (!add(pins.wait, p.wait != lan925x::ParallelWait::Fixed)) return 0;
    return mask;
}

inline bool valid(const ParallelBoard& board) { return parallelPinMask(board) != 0; }

// One serialized task owns the pins. Backend supplies bounded pin access,
// a local interrupt mask, monotonic observations and minimum delays.
template<class Backend>
class ParallelGpioPort final {
    using Cycle = lan925x::ParallelCycle;
    using Profile = lan925x::ParallelProfile;
    using Result = lan925x::OperationResult;
    using Code = lan925x::OperationCode;
    using Clock = lan925x::ClockActivity;
    using Direction = lan925x::ParallelDirection;
    using AddressPin = lan925x::ParallelAddressPin;

public:
    explicit ParallelGpioPort(Backend& backend) : io_(backend) {}
    ParallelGpioPort(const ParallelGpioPort&) = delete;
    ParallelGpioPort& operator=(const ParallelGpioPort&) = delete;

    int open(const ParallelBoard& board) {
        const auto mask = parallelPinMask(board);
        if (!mask || opened_) return -1;
        if (const int error = io_.configureInputs(mask)) return error;
        pins_ = board.pins;
        profile_ = board.profile;
        idleLevels();
        for (int pin : {pins_.cs, pins_.rd, pins_.wr, pins_.aleLow, pins_.aleHigh, pins_.be[0], pins_.be[1]})
            if (pin >= 0) io_.output(pin, true);
        opened_ = true;
        const auto now = io_.observe();
        generation_ = now.generation;
        lastUs_ = now.nowUs;
        return 0;
    }

    lan925x::ParallelPort port() {
        return {this,
            [](void* p, const Profile& profile, const Cycle& c, std::int64_t end) {
                auto& owner = *static_cast<ParallelGpioPort*>(p);
                if (fields(profile) != fields(owner.profile_)) return result(Code::InvalidRequest);
                return owner.latch(c,end);
            },
            [](void* p, const Profile&, const Cycle&, std::uint16_t& sample, std::int64_t end) {
                return static_cast<ParallelGpioPort*>(p)->data(Direction::Read,&sample,end);
            },
            [](void* p, const Profile&, const Cycle&, std::int64_t end) {
                return static_cast<ParallelGpioPort*>(p)->data(Direction::Write,nullptr,end);
            },
            [](void* p, const Profile&, const Cycle&, std::int64_t end) {
                return static_cast<ParallelGpioPort*>(p)->release(end);
            },
            [](void* p) { return static_cast<ParallelGpioPort*>(p)->io_.observe(); },
            200};
    }

private:
    enum class Phase { Idle, Addressed, DataEnded };
    struct Section {
        Backend& io;
        decltype(io.maskInterrupts()) previous;
        explicit Section(Backend& backend) : io(backend), previous(io.maskInterrupts()) {}
        ~Section() { io.restoreInterrupts(previous); }
    };

    static Result result(Code code, bool pinsChanged = false) {
        Result r{code};
        r.attempt.clocks = pinsChanged ? Clock::Possible : Clock::NotStarted;
        return r;
    }

    static auto fields(const Profile& p) {
        return std::tie(p.device, p.pdi, p.chipMode, p.dataBits, p.addressing, p.strobes, p.order,
                        p.selectHigh, p.readHigh, p.writeHigh, p.aleHigh, p.qualifyAle, p.wait,
                        p.waitHigh, p.delayReadAck, p.nonPostedWrite, p.byteEnableHigh,
                        p.byteEnablesConnected);
    }

    void idleLevels() {
        io_.level(pins_.wr, !profile_.writeHigh);
        io_.level(pins_.rd, !profile_.readHigh);
        io_.level(pins_.cs, !profile_.selectHigh);
        io_.level(pins_.aleLow, !profile_.aleHigh);
        io_.level(pins_.aleHigh, !profile_.aleHigh);
        if (profile_.byteEnablesConnected)
            for (int pin : pins_.be) io_.level(pin, !profile_.byteEnableHigh);
    }

    void inputs() {
        for (unsigned i = 0; i < profile_.dataBits; ++i) io_.output(pins_.ad[i], false);
    }

    void drive(unsigned value, unsigned mask) {
        inputs();
        for (unsigned i = 0; i < profile_.dataBits; ++i) {
            if (!(mask & (1u << i))) continue;
            io_.level(pins_.ad[i], (value & (1u << i)) != 0);
            io_.output(pins_.ad[i], true);
        }
    }

    unsigned busMask() const { return (1u << profile_.dataBits) - 1; }

    bool validCycle(const Cycle& c) const {
        const bool read = c.direction == Direction::Read;
        const bool enable = profile_.strobes == lan925x::ParallelStrobes::DirectionEnable;
        const auto& t = c.timing;
        // Allow a low-only ALE phase for subsequent cycles of a compatible FIFO burst.
        return (read || c.direction == Direction::Write) &&
               (c.addressCount == 2 ? c.address[0].pin == AddressPin::AleHigh :
                c.addressCount == 1 && highLatched_) &&
               c.address[c.addressCount - 1].pin == AddressPin::AleLow &&
               ((c.address[0].mask | c.address[c.addressCount - 1].mask) & ~busMask()) == 0 &&
               c.dataBytes == profile_.dataBits / 8 && c.selectHigh == profile_.selectHigh &&
               c.selectDuringAddress == profile_.qualifyAle &&
               c.rdLevel == (read == profile_.readHigh) &&
               c.wrLevel == (enable || !read ? profile_.writeHigh : !profile_.writeHigh) &&
               (c.beMask == 0 || (c.beMask == 3 && profile_.byteEnablesConnected)) &&
               (!c.waitForAck || (pins_.wait >= 0 && c.waitHigh == profile_.waitHigh)) &&
               std::max({t.alePulseNs, t.addressSetupNs, t.addressHoldNs, t.aleToStrobeNs,
                         t.directionSetupHoldNs, t.dataSetupNs, t.strobeMinNs, t.fixedActiveNs,
                         t.recoveryNs, t.cycleMinNs, t.dataReleaseNs, t.ackSampleAfterNs,
                         t.ackToDataNs, t.waitReleaseNs}) <= 1000;
    }

    void observe(Result& r, lan925x::SpiObservation observed, std::int64_t end) {
        auto& a = r.attempt;
        a.generationChanged |= observed.generation != generation_;
        a.invalidTime |= observed.nowUs < 0 || observed.nowUs < lastUs_;
        a.deadlineReached |= observed.nowUs >= end;
        lastUs_ = std::max(lastUs_, observed.nowUs);
        if (a.generationChanged) r.code = Code::Invalidated;
        else if (a.invalidTime) r.code = Code::ClockError;
        else if (a.deadlineReached && r.code == Code::Success) r.code = Code::Deadline;
    }

    std::int64_t observe(Result& r, std::int64_t end) {
        const auto now = io_.observe();
        observe(r, now, end);
        return now.nowUs;
    }

    Result latch(const Cycle& c, std::int64_t end) {
        if (!opened_ || phase_ != Phase::Idle) return result(Code::InvalidRequest);
        const Section section(io_);
        const auto now = io_.observe();
        if (now.generation != generation_) {
            generation_ = now.generation;
            readCompleted_ = highLatched_ = false;
        }
        auto r = result(Code::Success);
        observe(r, now, end);
        if (r.code != Code::Success) return r;
        if (!validCycle(c) || (c.direction == Direction::Write && !readCompleted_))
            return result(Code::InvalidRequest);

        cycle_ = c;
        phase_ = Phase::Addressed;
        r.attempt.clocks = Clock::Possible;
        if (c.selectDuringAddress) io_.level(pins_.cs, c.selectHigh);
        for (unsigned i = 0; i < c.addressCount; ++i) {
            const auto& a = c.address[i];
            const int ale = a.pin == AddressPin::AleHigh ? pins_.aleHigh : pins_.aleLow;
            drive(a.value, a.mask);
            io_.waitNs(c.timing.addressSetupNs);
            observe(r, end);
            if (r.code != Code::Success) break;
            io_.level(ale, profile_.aleHigh);
            io_.waitNs(c.timing.alePulseNs);
            io_.level(ale, !profile_.aleHigh);
            io_.waitNs(c.timing.addressHoldNs);
            observe(r, end);
            if (r.code != Code::Success) break;
        }
        if (r.code == Code::Success) {
            inputs();
            io_.waitNs(c.timing.aleToStrobeNs);
            observe(r, end);
        }
        highLatched_ = r.code == Code::Success;
        if (!highLatched_) retire();
        return r;
    }

    bool acknowledged(Result& r, std::int64_t end, std::int64_t waitEnd) {
        const auto& c = cycle_;
        const auto& t = c.timing;
        if (!c.waitForAck) {
            io_.waitNs(std::max(t.strobeMinNs, t.fixedActiveNs));
            return true;
        }
        // Posted writes may have no WAIT pulse. Keep the fixed safe
        // width for the preceding write even if the input reads idle.
        bool sawWait = false;
        io_.waitNs(std::max({t.strobeMinNs, t.ackSampleAfterNs,
                           c.requireWait ? std::uint16_t{} : t.fixedActiveNs}));
        for (unsigned i = 0; i < 32; ++i) {
            const auto now = observe(r, end);
            if (r.code != Code::Success || now >= waitEnd) break;
            const bool waiting = io_.sample(pins_.wait) == c.waitHigh;
            sawWait |= waiting;
            if (!waiting && (!c.requireWait || sawWait)) {
                if (observe(r, end) >= waitEnd || r.code != Code::Success) break;
                if (c.direction == Direction::Read) io_.waitNs(t.ackToDataNs);
                return true;
            }
            io_.waitNs(10);
        }
        return false;
    }

    Result data(Direction direction, std::uint16_t* sample, std::int64_t end) {
        if (phase_ != Phase::Addressed || direction != cycle_.direction)
            return result(Code::InvalidRequest);
        const Section section(io_);
        auto r = result(Code::Success);
        observe(r, end);
        if (r.code != Code::Success) {
            retire();
            return r;
        }

        const auto& c = cycle_;
        const auto& t = c.timing;
        const bool read = direction == Direction::Read;
        const bool enable = profile_.strobes == lan925x::ParallelStrobes::DirectionEnable;
        if (!read) drive(c.output, busMask());
        if (c.beMask)
            for (unsigned i = 0; i < pins_.be.size(); ++i)
                io_.level(pins_.be[i], (c.beLevels & (1u << i)) != 0);
        if (enable) io_.level(pins_.rd, c.rdLevel);
        io_.waitNs(std::max(t.directionSetupHoldNs, t.dataSetupNs));
        const auto start = observe(r, end);
        if (r.code != Code::Success) {
            retire();
            r.attempt.clocks = Clock::Possible;
            return r;
        }

        io_.level(pins_.cs, c.selectHigh);
        const int strobe = read && !enable ? pins_.rd : pins_.wr;
        const bool active = read && !enable ? c.rdLevel : c.wrLevel;
        io_.level(strobe, active);
        const auto waitEnd = start + std::min<std::int64_t>(end - start, 8);
        const bool ack = acknowledged(r, end, waitEnd);
        if (!ack && r.code == Code::Success) {
            r.code = Code::Deadline;
            r.nativeError = -2; // The bounded WAIT window expired.
        }
        observe(r, end);
        std::uint16_t captured{};
        const bool sampled = read && r.code == Code::Success;
        if (sampled)
            for (unsigned i = 0; i < profile_.dataBits; ++i)
                if (io_.sample(pins_.ad[i])) captured |= static_cast<std::uint16_t>(1u << i);
        io_.level(strobe, !active);
        io_.waitNs(t.directionSetupHoldNs);
        retire();

        r.attempt.clocks = Clock::Possible;
        r.attempt.deviceEffectPossible = r.deviceEffectPossible = true;
        r.attempt.requested = c.dataBytes;
        r.attempt.sent = r.sent = read ? 0u : c.dataBytes;
        r.attempt.received = r.received = sampled ? c.dataBytes : 0u;
        observe(r, end);
        r.open.writePossiblyCommitted = !read && r.code != Code::Success;
        confirmedRead_ = read && r.code == Code::Success;
        if (confirmedRead_) *sample = captured;
        return r;
    }

    void park() {
        idleLevels();
        inputs();
        const auto& t = cycle_.timing;
        io_.waitNs(std::max({t.recoveryNs, t.dataReleaseNs, t.waitReleaseNs, t.cycleMinNs}));
    }

    void retire() {
        park();
        phase_ = Phase::DataEnded;
    }

    Result release(std::int64_t end) {
        if (!opened_ || phase_ == Phase::Idle) return result(Code::InvalidRequest);
        const Section section(io_);
        const bool unstrobed = phase_ == Phase::Addressed;
        if (unstrobed) park();
        phase_ = Phase::Idle;
        auto r = result(Code::Success, unstrobed);
        observe(r, end);
        readCompleted_ |= confirmedRead_ && r.code == Code::Success;
        confirmedRead_ = false;
        // Pin retirement succeeded even when the enclosing cycle was late
        // or a reset was observed. Return those facts independently.
        r.code = Code::Success;
        return r;
    }

    Backend& io_;
    ParallelPins pins_{};
    Profile profile_{};
    Cycle cycle_{};
    std::int64_t lastUs_{};
    std::uint32_t generation_{};
    Phase phase_{};
    bool opened_{}, readCompleted_{}, highLatched_{}, confirmedRead_{};
};

} // namespace bringup

#endif
