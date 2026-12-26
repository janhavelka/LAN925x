#pragma once

#include "ChipModel.h"

namespace fixture {

// DS00001909A ch. 8, DS00003421B and DS00003422B ch. 7.
// Script PHY levels and power events independently of the host mask.
struct IrqModel : ChipModel {
    Word config{}, enabled{}, latched{1u << 30}, phy{}, power{};
    unsigned edges{}, restarts{};
    std::optional<std::int64_t> start;
    Word delay{};

    // DS00001909A ch. 15, DS00003421B/3422B ch. 14. Drive the host
    // oscillators explicitly, independent of SPI time and distributed clocks.
    Word freeRun{}, preload{65535}, count{65535}, divider{};
    bool running{};

    void advanceTimers(std::uint64_t clocks) {
        freeRun += static_cast<Word>(clocks);
        if (!running) return;
        // Simulate a full first tick after enable. Live loads preserve phase.
        divider += static_cast<Word>(clocks % 2500);
        const auto ticks = clocks / 2500 + divider / 2500;
        divider %= 2500;
        if (ticks > count) latched |= 1u << 19;
        count = (count - static_cast<Word>(ticks)) & 65535u;
    }

    bool accessTimer(std::uint16_t address, bool write, Word& data) {
        if (address == 0x8C) {
            if (!write) data = preload | (running ? 0x20000000u : 0u);
            else {
                if (data & 0xDFFF0000u) return false;
                const bool enable = (data & 0x20000000u) != 0;
                preload = running && !enable ? 65535u : data & 65535u;
                count = preload;
                if (!enable) divider = 0;
                running = enable;
            }
        } else if (!write && address == 0x90) data = count;
        else if (!write && address == 0x9C) data = freeRun;
        else return false;
        return true;
    }

    explicit IrqModel(Map wiring) : ChipModel(wiring) {
        hooks.system = [this](std::uint16_t a, std::size_t n, bool write, Word& data) {
            return n == 4 && (accessTimer(a, write, data) || accessIrq(a, write, data));
        };
        hooks.reset = [this](bool chip) {
            // Table 6-1 includes both timers in digital and chip reset.
            running = false;
            freeRun = divider = 0;
            preload = count = 65535;
            // IRQ_CFG note 1. Digital reset retains the two NASR fields.
            config &= chip ? 0u : 0x11u;
            // 53/54 pp. 58-59. PME map, driver and polarity are NASR too.
            power &= chip || map.part == 0x9252 ? 0u : 0x3C4u;
            enabled = 0;
            if (chip) phy = 0; // DIGITAL_RST excludes both PHYs.
            latched = 1u << 30;
            start.reset();
        };
        hooks.moduleReset = [this](Word request) {
            // The core reload raises READY again without resetting INT_EN
            // or other system events (52 pp. 42,49 and 53/54 pp. 50,59).
            if (request == 0x40) latched |= 1u << 30;
            else setPhy(phy & ~(request == 2 ? 0x04000000u : 0x08000000u));
        };
        hooks.alDeasserted = [this] { checkFall(asserted(status() | 1u)); };
    }

    bool active() const {
        return start && bus.nowUs >= *start &&
               static_cast<std::uint64_t>(bus.nowUs) - static_cast<std::uint64_t>(*start) < delay;
    }
    Word status() const {
        return latched | phy | (alInterrupt() ? 1u : 0u);
    }
    bool asserted(Word events) const {
        const Word pending = enabled & events;
        return (config & 256) && !(config & 2) && pending && (!active() || (pending & (1u << 17)));
    }
    bool asserted() const { return asserted(status()); }
    void setPhy(Word levels) {
        const bool prior = asserted();
        phy = levels;
        checkFall(prior);
    }
    void checkFall(bool prior) {
        // 52 p. 54 and 53/54 p. 60 start the interval on any IRQ
        // deassertion. PME assertion bypasses the running timer.
        if (prior && !asserted()) restart();
    }
    void restart() {
        delay = (config >> 24) * 10;
        start = bus.nowUs;
    }
    bool powerSource() const {
        return (power & 0x14000) == 0x14000 || (power & 0x28000) == 0x28000;
    }
    bool accessIrq(std::uint16_t a, bool write, Word& data) {
        if (powerSource()) latched |= 1u << 17;
        const bool prior = asserted();
        if (a == 0x54) {
            if (!write) data = config | (active() ? 8192u : 0u) | ((enabled & status()) ? 4096u : 0u);
            else {
                if (data & 0x00FFBEECu) return false;
                config = data & ~Word{16384};
                if (!(config >> 24)) start.reset();
                if (data & 16384) {
                    ++restarts;
                    restart();
                }
            }
        } else if (a == 0x58) {
            if (!write) data = status();
            else {
                if (data & ~0xC00A0000u) return false;
                latched &= ~data;
                if (powerSource()) latched |= 1u << 17;
            }
        } else if (a == 0x5C) {
            if (!write) data = enabled;
            else {
                if (data & ~0xCC0A0001u) return false;
                if ((data >> 31) && !(enabled >> 31)) {
                    latched |= 1u << 31;
                    ++edges;
                }
                enabled = data;
            }
        } else if (a == 0x84) {
            if (!write) data = power | 1;
            else {
                // PMT_CTRL: preserve configuration, never request sleep or ECAT_DIS.
                const Word fields = map.part == 0x9252 ? 0xEC00C000u : 0xEC00C3CEu;
                if (data & ~(fields | 0x30000u)) return false;
                power = (data & fields) | (power & 0x30000u & ~data);
            }
        }
        else return false;
        checkFall(prior);
        return true;
    }
};

} // namespace fixture
