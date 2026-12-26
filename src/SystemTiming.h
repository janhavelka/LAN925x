#pragma once

#include "LAN925x/Registers.h"

namespace lan925x::detail {

inline constexpr std::uint32_t readLimitHz = 30'000'000;
inline constexpr std::uint32_t spiLimitHz = 80'000'000;

// Tables 5-2 and 5-3, DS00001909A pp. 35-36, DS00003421B and DS00003422B
// pp. 43-44. Select by register, independent of FIFO alias or map relocation.
enum class AccessKind { Read, Write };

struct ReadDelay {
    AccessKind after;
    SystemRegister previous;
    SystemRegister next;
    std::uint32_t ns;
};

inline constexpr std::uint32_t defaultWriteDelayNs = 45;
inline constexpr ReadDelay readDelays[]{
    {AccessKind::Write, SystemRegister::IrqCfg, SystemRegister::IrqCfg, 60},
    {AccessKind::Write, SystemRegister::IntEn, SystemRegister::IrqCfg, 90},
    {AccessKind::Write, SystemRegister::IntEn, SystemRegister::IntSts, 60},
    {AccessKind::Write, SystemRegister::IntSts, SystemRegister::IrqCfg, 180},
    {AccessKind::Write, SystemRegister::IntSts, SystemRegister::IntSts, 170},
    {AccessKind::Write, SystemRegister::PmtCtrl, SystemRegister::PmtCtrl, 165},
    {AccessKind::Write, SystemRegister::PmtCtrl, SystemRegister::IrqCfg, 170},
    {AccessKind::Write, SystemRegister::PmtCtrl, SystemRegister::IntSts, 160},
    {AccessKind::Write, SystemRegister::GptCfg, SystemRegister::GptCfg, 55},
    {AccessKind::Write, SystemRegister::GptCfg, SystemRegister::GptCnt, 170},
    {AccessKind::Write, SystemRegister::PramWriteData, SystemRegister::PramWriteCmd, 50},
    {AccessKind::Read, SystemRegister::PramReadData, SystemRegister::PramReadCmd, 50}
};

// Conservatively treat every subsequent read as affected by a write.
constexpr std::uint32_t readDelayNs(AccessKind after, SystemRegister previous,
                                    SystemRegister next) noexcept {
    for (const auto& rule : readDelays) {
        if (rule.after == after && rule.previous == previous && rule.next == next)
            return rule.ns;
    }
    return after == AccessKind::Write ? defaultWriteDelayNs : 0u;
}

// Count only guaranteed idle time and complete clocks before the next access.
// Flooring cannot grant a fractional ns. Even UINT32_MAX clocks fit the product.
constexpr bool intervalFits(std::uint32_t requiredNs, std::uint32_t idleNs,
                            std::uint32_t clocks, std::uint32_t hz) noexcept {
    return hz && idleNs + std::uint64_t{clocks} * 1'000'000'000 / hz >= requiredNs;
}

// Tables 10-3 (52) and 9-4 (53/54). After one command (including a
// FIFO burst), count 50 ns inactive then the next opcode and address.
// No credit for setup, hold, length or dummy.
static_assert([] {
    if (!intervalFits(defaultWriteDelayNs, 50, 24, spiLimitHz)) return false;
    for (const auto& rule : readDelays)
        if (!intervalFits(rule.ns, 50, 24, spiLimitHz)) return false;
    return true;
}());

} // namespace lan925x::detail
