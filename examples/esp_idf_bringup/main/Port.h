#pragma once

#include <LAN925x/HostProbe.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bringup {

struct Board {
    lan925x::SpiProfile profile;
    int sck, mosi, miso, cs;

    constexpr Board(lan925x::SpiProfile settings, int clock, int out, int in, int select)
        : profile(settings), sck(clock), mosi(out), miso(in), cs(select) {}
};

// ESP32-S3 SOC_GPIO_VALID_GPIO_MASK and SOC_GPIO_VALID_OUTPUT_GPIO_MASK.
inline constexpr bool validPin(int pin) {
    return pin >= 0 && pin <= 48 && (pin < 22 || pin > 25);
}

inline bool valid(const Board& board) {
    const auto& p = board.profile;
    const int pins[]{board.sck, board.mosi, board.miso, board.cs};
    for (unsigned i = 0; i < 4; ++i) {
        if (!validPin(pins[i])) return false;
        for (unsigned j = 0; j < i; ++j)
            if (pins[i] == pins[j]) return false;
    }
    if (p.mode != 0 || !lan925x::hostReadBytes(p)) return false;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (p.pdi == lan925x::SpiPdi::Direct && p.clockHz == 10'000'000) return true;
#endif
    // Existing host-only probes on either map. The exerciser also
    // requires an admitted startup recipe before touching any GPIO.
    return p.clockHz == 20'000'000 || p.clockHz == 40'000'000;
}

inline constexpr std::size_t capacity = 64;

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
        if (opened || !valid(board)) return refused;
        opened = true;
        if (const int error = sdk.begin(board)) return error;
        if (const int error = sdk.frequencyKHz(actual)) return error;
        if (actual != static_cast<int>(board.profile.clockHz / 1000)) return wrongClock;
        hz = board.profile.clockHz;
        generation = sdk.observe().generation;
        ready = true;
        return 0;
    }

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
        return {this, capacity, [](void* p) { return static_cast<Port*>(p)->sdk.observe(); },
                [](void* p, const std::uint8_t* tx, std::uint8_t* rx, std::size_t n,
                   std::int64_t deadline) {
                    return static_cast<Port*>(p)->exchange(tx, rx, n, deadline);
                }};
    }

    static constexpr int refused = -1001, wrongClock = -1002;

private:
    Backend& sdk;
    bool opened{}, ready{};
    int actual{};
    std::int64_t firstCs{-1};
    std::uint32_t hz{}, generation{};
    alignas(4) std::uint8_t outgoing[capacity]{};
    alignas(4) std::uint8_t incoming[capacity]{};

    lan925x::SpiTransfer exchange(const std::uint8_t* tx, std::uint8_t* rx, std::size_t n,
                                 std::int64_t deadline) {
        using lan925x::ClockActivity;
        lan925x::SpiTransfer result{0, 0, refused, 0, ClockActivity::NotStarted};
        if (!ready || !tx || !rx || !n || n > capacity) return result;
        ready = false;
        const auto wire = (static_cast<std::int64_t>(n) * 8'000'000 + hz - 1) / hz;
        std::int64_t admission{};
        const auto fits = [&](int delays) {
            const auto sample = sdk.observe();
            admission = sample.nowUs;
            return sample.generation == generation && sample.nowUs >= 0 &&
                   sample.nowUs < deadline && deadline - sample.nowUs > wire + delays;
        };
        if (!fits(3)) return result;
        std::memcpy(outgoing, tx, n);
        if (const int error = sdk.acquire()) {
            result.nativeError = error;
            return result;
        }
        if (fits(3)) {
            result.clocks = ClockActivity::Possible; // Even a CS edge may wake the ESC.
            result.nativeError = sdk.select(true);
            if (!result.nativeError && firstCs < 0) firstCs = admission;
            if (!result.nativeError) {
                sdk.delayUs(1);
                if (fits(2)) {
                    result.nativeError = sdk.start(outgoing, incoming, n);
                    if (!result.nativeError) {
                        // Even a late start needs retirement before CS rises.
                        const auto transfer = sdk.finish();
                        result.sent = transfer.sent;
                        result.received = transfer.received;
                        result.nativeError = transfer.nativeError;
                        result.cleanupError = transfer.cleanupError;
                        // CS was asserted, even if the backend reports no progress.
                        // Preserve contradictory counts for the caller's clockConflict check.
                        if (transfer.clocks == ClockActivity::NotStarted &&
                            (transfer.sent || transfer.received))
                            result.clocks = ClockActivity::NotStarted;
                    }
                } else {
                    result.nativeError = refused;
                }
            }
            sdk.delayUs(1);
            const int deselect = sdk.select(false);
            if (!result.cleanupError) result.cleanupError = deselect;
            sdk.delayUs(1);
        }
        const int unlock = sdk.release();
        if (!result.cleanupError) result.cleanupError = unlock;
        if (result.received <= n) std::memcpy(rx, incoming, result.received);
        if (result.clocks == ClockActivity::NotStarted) return result;
        const auto end = sdk.observe();
        ready = !result.nativeError && !result.cleanupError && result.sent == n &&
                result.received == n && end.generation == generation &&
                end.nowUs >= 0 && end.nowUs < deadline;
        return result;
    }
};

} // namespace bringup
