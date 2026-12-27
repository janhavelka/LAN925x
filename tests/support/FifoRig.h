#pragma once

#include <LAN925x/Controller.h>
#include "SpiVectors.h"

#include <cstdio>

namespace fifo_test {
using namespace fixture;
using namespace lan925x;
using C = OperationCode;
using P = OperationPhase;
using E = CoreEffect;
constexpr std::int64_t deadline = 100000;
constexpr Byte guard = 0xA7;
inline unsigned failures{};
inline void check(bool pass, const char* message) {
    if (!pass && ++failures <= 15) std::fprintf(stderr, "FAIL: %s\n", message);
}

struct Part {
    Device device;
    Map map;
    RateCase rate{};
    bool direct() const { return map.pdi == 0x82; }
    Word clock() const { return direct() ? 12000000u : 40000000u; }
    bool modern() const { return map.part != 0x9252; }
};

struct Rig {
    ChipModel chip;
    ParitySetup setup;
    Controller owner;
    explicit Rig(Part p, Word hz, std::size_t cap = 64) : chip(p.map),
        setup(chip,p.rate,testSpi(p.device,p.map,hz),
              p.modern() ? StartupBoard{0x5678,0,1,0} : StartupBoard{0x5678,0,1},cap),
        owner(setup.port,setup.spi,setup.board) {
        chip.elapsed = 0;
        check(owner.startup(deadline,{1,1,1}).detail.code == C::Success, "startup");
        chip.log.clear();
        chip.bus.sessions = 0;
        if (p.direct()) chip.hooks.observing = [this] { chip.bus.advance(1); };
    }
};

inline bool flags(const OpenConditions& o, bool engine, bool buffer, bool write = false, bool bus = false) {
    return o.fifoEngineActive == engine && o.bufferPossiblyOpened == buffer &&
           o.writePossiblyCommitted == write && o.busNotReleased == bus &&
           !o.csrCommandOutstanding && !o.transferNotRetired;
}

} // namespace fifo_test
