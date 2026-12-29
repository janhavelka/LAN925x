#pragma once

#include <LAN925x/Controller.h>
#include <array>

namespace lan925x::examples {

// Record the DATA reply once, in the original exchange. Calling readField
// afterwards would lose the observed order and could hide a changed image.
struct StartupCapture {
    struct Field {
        std::uint16_t address{};
        std::uint8_t width{};
        std::uint32_t raw{};
    };
    std::array<Field, 5> host{}; // Two BYTE_TEST, two READY, one ID_REV at most.
    std::array<Field, 13> fields{};
    std::array<std::int64_t, 57> durations{};
    unsigned hostCount{}, count{}, calls{};
    CompatibilityResult result{};
    bool invalid{};

    void run(SpiPort port, SpiProfile profile, StartupBoard board, bool stepped, std::int64_t until) {
        *this = {};
        if (!port.observe || !port.exchange || profile.pdi != SpiPdi::Compatibility) {
            invalid = true;
            return;
        }
        original = port;
        const SpiPort tap{this, port.maxBytes, observe, exchange};
        Controller chip(tap, profile, board);
        Controller::Startup work(chip);
        const auto start = observe(this);
        auto before = start;
        do {
            if (calls == durations.size()) {
                invalid = true;
                return;
            }
            if (!stepped) result = chip.startup(until, {2,1,1});
            else if (!calls) result = work.start(until, {2,1,1});
            else result = work.check();
            const auto after = observe(this);
            if (before.nowUs < 0 || after.nowUs < before.nowUs || after.generation != start.generation) {
                invalid = true;
                return;
            }
            durations[calls++] = after.nowUs - before.nowUs;
            before = after;
        } while (result.detail.code == OperationCode::Pending && !invalid);
    }

private:
    SpiPort original{};
    Field pending{};

    static SpiObservation observe(void* context) {
        const auto& port = static_cast<StartupCapture*>(context)->original;
        return port.observe(port.context);
    }

    static SpiTransfer exchange(void* context, const std::uint8_t* tx, std::uint8_t* rx,
                                std::size_t n, std::int64_t until) {
        auto& self = *static_cast<StartupCapture*>(context);
        const auto& port = self.original;
        const auto wire = port.exchange(port.context, tx, rx, n, until);
        if (wire.sent != n || wire.received != n || wire.nativeError || wire.cleanupError || n < 7)
            return wire;
        if (tx[0] == 2) {
            if (n != 7 || tx[1] != 3 || tx[2] != 4 || tx[6] != 192 ||
                (tx[5] != 1 && tx[5] != 2) || self.pending.width) self.invalid = true;
            self.pending = {static_cast<std::uint16_t>(tx[3] | (tx[4] << 8)), tx[5], 0};
        } else if (tx[1] == 0 && (tx[2] == 0x64 || tx[2] == 0x74 || tx[2] == 0x50)) {
            if (self.hostCount == self.host.size()) {
                self.invalid = true;
                return wire;
            }
            const auto value = std::uint32_t{rx[n-4]} | (std::uint32_t{rx[n-3]} << 8) |
                               (std::uint32_t{rx[n-2]} << 16) | (std::uint32_t{rx[n-1]} << 24);
            self.host[self.hostCount++] = {tx[2], 4, value};
        } else if (tx[1] == 3 && tx[2] == 0) {
            if (!self.pending.width || self.count == self.fields.size()) {
                self.invalid = true;
                return wire;
            }
            self.pending.raw = rx[n-4];
            if (self.pending.width == 2) self.pending.raw |= std::uint32_t{rx[n-3]} << 8;
            self.fields[self.count++] = self.pending;
            self.pending = {};
        }
        return wire;
    }
};

} // namespace lan925x::examples
