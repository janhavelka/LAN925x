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

    explicit IrqModel(Map wiring) : ChipModel(wiring) {
        hooks.system = [this](std::uint16_t a, std::size_t n, bool write, Word& data) {
            return n == 4 && accessIrq(a, write, data);
        };
        hooks.reset = [this](bool chip) {
            // IRQ_CFG note 1. Digital reset retains the two NASR fields.
            config &= chip ? 0u : 0x11u;
            enabled = power = phy = 0;
            latched = 1u << 30;
            start.reset();
        };
    }

    bool active() const {
        return start && bus.nowUs >= *start &&
               static_cast<std::uint64_t>(bus.nowUs) - static_cast<std::uint64_t>(*start) < delay;
    }
    Word status() const {
        const auto al = (core[0x220] & core[0x204]) | (core[0x221] & core[0x205]);
        return latched | phy | (al ? 1u : 0u);
    }
    bool asserted() const {
        const Word pending = enabled & status();
        return (config & 256) && !(config & 2) && pending && (!active() || (pending & (1u << 17)));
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
        } else if (a == 0x84 && !write) data = power | 1;
        else return false;
        if (prior && !asserted() && !active()) restart();
        return true;
    }
};

} // namespace fixture
