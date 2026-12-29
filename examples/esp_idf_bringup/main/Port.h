#pragma once

#include <LAN925x/HostProbe.h>
#include "LanePlan.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bringup {

struct Board {
    lan925x::SpiProfile profile;
    int sck, mosi, miso, cs;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<lan925x::BeckhoffPortSettings> beckhoff{};
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    int waitAck{-1};
#endif

    constexpr Board(lan925x::SpiProfile settings, int clock, int out, int in, int select)
        : profile(settings), sck(clock), mosi(out), miso(in), cs(select) {}
};

// ESP32-S3 SOC_GPIO_VALID_GPIO_MASK and SOC_GPIO_VALID_OUTPUT_GPIO_MASK.
inline constexpr bool validPin(int pin) {
    return pin >= 0 && pin <= 48 && (pin < 22 || pin > 25);
}

inline bool valid(const Board& board) {
    const auto& p = board.profile;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (p.lanes != lan925x::LaneFormat::Serial) return false;
#endif
    const int pins[]{board.sck, board.mosi, board.miso, board.cs};
    for (unsigned i = 0; i < 4; ++i) {
        if (!validPin(pins[i])) return false;
        for (unsigned j = 0; j < i; ++j)
            if (pins[i] == pins[j]) return false;
    }
    if (!lan925x::hostReadBytes(p)) return false;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (board.beckhoff) {
        const auto& declared = *board.beckhoff;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        if (board.waitAck != -1) return false;
#endif
        // ESP32-S3 uses the 80 MHz APB clock. The SDK reports truncated
        // kHz, so require an exact divider as well as a matching readback.
        return p.pdi == lan925x::SpiPdi::Beckhoff && declared.mode == p.mode &&
               !declared.lateSample && declared.inactiveNs <= 1000 &&
               p.clockHz % 1000 == 0 && 80'000'000 % p.clockHz == 0;
    }
    if (p.pdi == lan925x::SpiPdi::Beckhoff) return false;
#endif
    if (p.mode != 0) return false;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (p.directWait == lan925x::DirectWait::WaitAck) {
        if (!validPin(board.waitAck)) return false;
        for (auto pin : pins) if (pin == board.waitAck) return false;
    } else if (board.waitAck != -1) return false;
#endif
    if (p.pdi == lan925x::SpiPdi::Direct && p.clockHz == 10'000'000) return true;
#if LAN925X_OPTION_CAMPAIGN && LAN925X_ENABLE_DIRECT_RATES
    if (p.pdi == lan925x::SpiPdi::Direct && p.higherDirectClock && p.clockHz == 80'000'000 / 6) return true;
#endif
#endif
    // Existing host-only probes on either map. The exerciser also
    // requires an admitted startup recipe before touching any GPIO.
    return p.clockHz == 20'000'000 || p.clockHz == 40'000'000;
}

inline constexpr std::size_t capacity = 64;

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
struct LaneBoard {
    Board spi;
    int sio2{-1}, sio3{-1};
    lan925x::LaneFormat format{};
    lan925x::StartupBoard startup{};
};

inline bool valid(const LaneBoard& board) {
    using namespace lan925x;
    const auto& pins = board.spi;
    if (!valid(pins) || !validPin(board.sio2) || !validPin(board.sio3) ||
        board.sio2 == board.sio3) return false;
    if (pins.profile.pdi == lan925x::SpiPdi::Beckhoff) return false;
    for (int pin : {pins.sck,pins.mosi,pins.miso,pins.cs})
        if (pin == board.sio2 || pin == board.sio3) return false;
    auto p = pins.profile;
    if (p.pdi == SpiPdi::Direct && p.clockHz != 10'000'000) return false;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (p.longFrames || p.segments || p.directWait != DirectWait::Continuous) return false;
#endif
    // Half duplex discards early SIO1 samples. Never synthesize events.
    if (board.startup.spiConfiguration.value_or(0) & 4) return false;
    if (board.format == LaneFormat::Serial || board.format == LaneFormat::Sqi) return false;
    p.lanes = board.format;
    return StartupRecipe(p,board.startup,1).next().has_value();
}
#endif

// start either refuses or borrows the staging buffers until finish retires
// the transaction. Only an independent supervisor can bound a stuck SDK.
template<class Backend>
class Port {
public:
    explicit Port(Backend& backend) : sdk(backend) {}
    Port(const Port&) = delete;
    Port& operator=(const Port&) = delete;

    // One owner and device for the lifetime of the app, no retry after failure.
    int open(const Board& board) {
        if (const int error = initialize(board,board.profile)) return error;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        beckhoff = board.beckhoff;
        if (beckhoff) beckhoff->inactiveNs = 1000;
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        if (board.profile.longFrames) limit = 32'768; // Includes gaps for an entire 8 KiB span.
        usePin = board.profile.directWait == lan925x::DirectWait::WaitAck;
#endif
        return 0;
    }

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    int open(const LaneBoard& board) {
        if (const int error = initialize(board,board.spi.profile)) return error;
        laneProfile = board.spi.profile;
        return 0;
    }

    lan925x::LanePort lanePort() {
        if (!laneProfile) return {};
        return {this,capacity,4,1000,[](void* p) { return static_cast<Port*>(p)->sdk.observe(); },
            [](void* p, const lan925x::LaneFrame& frame, const std::uint8_t* tx,
               std::uint8_t* rx, std::int64_t deadline) {
                auto& owner = *static_cast<Port*>(p);
                const auto plan = mapLanes(frame,tx,*owner.laneProfile,capacity);
                if (!plan.count) return lan925x::SpiTransfer{0,0,refused,0,lan925x::ClockActivity::NotStarted};
                unsigned index{};
                return owner.run(tx,rx,frame.wireBytes(),deadline,true,[&] {
                    const auto& step = plan.steps[index++];
                    return owner.shiftLane(step,deadline);
                });
            }};
    }
#endif

    int actualKHz() const { return actual; }

    // Same owner, only after a completed commanded reset. Never reopen
    // a failed port or hide an unexpected change during an exchange.
    bool afterReset(std::uint32_t next) {
        if (!ready || next != generation + 1u || sdk.observe().generation != next) return false;
        generation = next;
        return true;
    }

    // Last admission sample before the first successful select. A scope
    // must establish physical CS timing and any scheduling gap.
    void beginTiming() { firstCs = -1; }
    std::int64_t firstCsUs() const { return firstCs; }

    lan925x::SpiPort port() {
        lan925x::SpiPort result{this, limit, [](void* p) { return static_cast<Port*>(p)->sdk.observe(); },
                [](void* p, const std::uint8_t* tx, std::uint8_t* rx, std::size_t n,
                   std::int64_t deadline) {
                    return static_cast<Port*>(p)->exchange(tx, rx, n, deadline);
                }};
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        result.beckhoff = beckhoff;
#endif
        return result;
    }

    static constexpr int refused = -1001, wrongClock = -1002, invalidCount = -1003;

#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    static constexpr lan925x::DirectPort segments(lan925x::WaitPin pin, unsigned polls) {
        return {pin,polls,
            [](void* p, const std::uint8_t* tx, std::uint8_t* rx, std::size_t n, std::int64_t deadline) {
                return static_cast<Port*>(p)->beginFrame(tx,rx,n,deadline);
            },
            [](void* p, std::size_t offset, std::size_t n, std::int64_t deadline) {
                return static_cast<Port*>(p)->shift(offset,n,deadline);
            },
            [](void* p, bool& high) -> std::int32_t {
                auto& port = *static_cast<Port*>(p);
                if (!port.active || !port.usePin || port.failed) return refused;
                high = port.sdk.waitLevel();
                return 0;
            },
            [](void* p, std::int64_t deadline) -> std::int32_t {
                return static_cast<Port*>(p)->endFrame(deadline);
            }};
    }
#endif

private:
    Backend& sdk;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    std::optional<lan925x::BeckhoffPortSettings> beckhoff{};
#endif
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    std::optional<lan925x::SpiProfile> laneProfile{};
#endif
    bool opened{}, ready{};
    int actual{};
    std::int64_t firstCs{-1};
    std::uint32_t hz{}, generation{};
    alignas(4) std::uint8_t outgoing[capacity]{};
    alignas(4) std::uint8_t incoming[capacity]{};
    std::size_t limit{capacity}, size{}, pos{};
    const std::uint8_t* source{};
    std::uint8_t* destination{};
    bool active{}, failed{}, usePin{};
    std::int64_t last{};

    template<class Wiring>
    int initialize(const Wiring& board, const lan925x::SpiProfile& profile) {
        if (opened || !valid(board)) return refused;
        opened = true;
        if (const int error = sdk.begin(board)) return error;
        if (const int error = sdk.frequencyKHz(actual)) return error;
        if (actual != static_cast<int>(profile.clockHz / 1000)) return wrongClock;
        hz = profile.clockHz;
        generation = sdk.observe().generation;
        ready = true;
        return 0;
    }

    bool fits(std::int64_t deadline, unsigned delays) {
        const auto now = sdk.observe();
        const auto wire = (static_cast<std::int64_t>(size-pos) * 8'000'000 + hz-1) / hz;
        if (now.generation != generation || now.nowUs < last || now.nowUs >= deadline ||
            deadline-now.nowUs <= wire+delays) return false;
        last = now.nowUs;
        return true;
    }

    lan925x::SpiTransfer beginFrame(const std::uint8_t* tx, std::uint8_t* rx, std::size_t n,
                                    std::int64_t deadline, bool lanes = false) {
        using lan925x::ClockActivity;
        lan925x::SpiTransfer result{0,0,refused,0,ClockActivity::NotStarted};
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (lanes != laneProfile.has_value()) return result;
#else
        (void)lanes;
#endif
        if (!ready || !tx || !rx || !n || n > limit) return result;
        ready = false;
        size = n;
        pos = 0;
        if (!fits(deadline,3)) return result;
        if (const int error = sdk.acquire()) {
            result.nativeError = error;
            return result;
        }
        if (!fits(deadline,3)) {
            result.cleanupError = sdk.release();
            return result;
        }
        source = tx;
        destination = rx;
        active = true;
        result.clocks = ClockActivity::Possible;
        result.nativeError = sdk.select(true);
        failed = result.nativeError != 0;
        if (!failed) {
            if (firstCs < 0) firstCs = last;
            sdk.delayUs(1);
        }
        return result;
    }

    lan925x::SpiTransfer shift(std::size_t offset, std::size_t n, std::int64_t deadline) {
        return transfer(offset,n,deadline,0,[&] { return sdk.start(outgoing,incoming,n); });
    }

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    lan925x::SpiTransfer shiftLane(const LaneStep& step, std::int64_t deadline) {
        const auto prefix = 1 + step.addressBytes;
        return transfer(pos,step.slots(),deadline,prefix,[&] {
            return sdk.startLane(step,step.dataBytes && !step.read ? outgoing : nullptr,
                                 step.read ? incoming : nullptr);
        });
    }
#endif

    template<class Start>
    lan925x::SpiTransfer transfer(std::size_t offset, std::size_t n, std::int64_t deadline,
                                 std::size_t prefix, Start start) {
        using lan925x::ClockActivity;
        lan925x::SpiTransfer r{0,0,refused,0,ClockActivity::Possible};
        if (!active || failed || offset != pos || !n || n > capacity || n > size-pos) return r;
        failed = true;
        std::memcpy(outgoing,source+pos+prefix,n-prefix);
        if (prefix) std::memset(incoming,0,n);
        if (!fits(deadline,2)) return r;
        r.nativeError = start();
        if (r.nativeError) return r;
        // Even a late start needs retirement before CS rises.
        r = sdk.finish();
        if (r.received <= n) {
            const auto unused = r.received < prefix ? r.received : prefix;
            std::memset(destination+pos,0,unused);
            std::memcpy(destination+pos+unused,incoming,r.received-unused);
        }
        // Only a prefix of this FIFO transaction can contribute to
        // the command totals. Keep valid progress in the other direction.
        if (r.sent > n || r.received > n) {
            if (!r.nativeError) r.nativeError = invalidCount;
            if (r.sent > n) r.sent = 0;
            if (r.received > n) r.received = 0;
        }
        if (r.clocks == ClockActivity::NotStarted && (r.sent || r.received)) return r;
        r.clocks = ClockActivity::Possible;
        if (!r.nativeError && !r.cleanupError && r.sent == n && r.received == n) {
            pos += n;
            failed = false;
            if (usePin && pos < size) sdk.delayUs(1); // Cover tSCK_WAIT before GPIO sampling.
        }
        return r;
    }

    int endFrame(std::int64_t deadline) {
        if (!active) return refused;
        sdk.delayUs(1);
        const auto deselect = sdk.select(false);
        sdk.delayUs(1);
        const auto unlock = sdk.release();
        source = destination = nullptr;
        active = false;
        ready = !failed && pos == size && !deselect && !unlock && fits(deadline,0);
        return deselect ? deselect : unlock;
    }

    lan925x::SpiTransfer exchange(const std::uint8_t* tx, std::uint8_t* rx, std::size_t n,
                                 std::int64_t deadline) {
        return run(tx,rx,n,deadline,false,[&] {
            return shift(pos,size-pos > capacity ? capacity : size-pos,deadline);
        });
    }

    template<class Next>
    lan925x::SpiTransfer run(const std::uint8_t* tx, std::uint8_t* rx, std::size_t n,
                            std::int64_t deadline, bool lanes, Next next) {
        using lan925x::ClockActivity;
        auto result = beginFrame(tx,rx,n,deadline,lanes);
        if (result.clocks == ClockActivity::NotStarted) return result;
        while (!result.nativeError && !failed && pos < size) {
            const auto part = next();
            result.nativeError = part.nativeError;
            result.cleanupError = part.cleanupError;
            result.clocks = part.clocks;
            result.sent += part.sent;
            result.received += part.received;
        }
        const auto cleanup = endFrame(deadline);
        if (!result.cleanupError) result.cleanupError = cleanup;
        return result;
    }
};

} // namespace bringup
