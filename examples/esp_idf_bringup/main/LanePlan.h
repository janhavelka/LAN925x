#pragma once

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
#include <LAN925x/StartupRecipe.h>
#include <initializer_list>

namespace bringup {

// One S3 half-duplex descriptor. The command always takes eight bits.
// The SDK selects one width for data and any multiline command/address.
struct LaneStep {
    std::uint8_t command{}, width{1};
    bool wideCommand{}, wideAddress{};
    std::uint32_t address{};
    std::size_t addressBytes{}, dataBytes{};
    bool read{};

    std::size_t slots() const { return 1 + addressBytes + dataBytes; }
};

struct LanePlan {
    LaneStep steps[2]{};
    unsigned count{};
};

// This adapter uses reset initial counts, including after 10 MHz SETCFG.
// Validate the shape before adding any untrusted lengths or reading a header.
inline LanePlan mapLanes(const lan925x::LaneFrame& f, const std::uint8_t* tx,
                         const lan925x::SpiProfile& profile, std::size_t capacity) {
    using lan925x::LanePhase;
    const auto empty = [](LanePhase p) { return !p.bytes && !p.lanes; };
    if (!tx || f.command.bytes != 1 || (f.command.lanes != 1 && f.command.lanes != 4)) return {};
    auto remaining = capacity;
    for (auto phase : {f.command,f.address,f.length,f.dummy,f.data}) {
        if (phase.bytes > remaining) return {};
        remaining -= phase.bytes;
    }
    const bool sqi = f.command.lanes == 4;
    const bool first = profile.device == lan925x::Device::Lan9252;
    LanePlan plan{};
    auto& head = plan.steps[plan.count++];
    head.command = tx[0];
    head.width = f.command.lanes;
    head.wideCommand = sqi;
    if (tx[0] == 0x38 || tx[0] == 0xFF || tx[0] == 0x01) {
        if (f.read || !empty(f.address) || !empty(f.length) || !empty(f.dummy)) return {};
        if (tx[0] == 0x01) {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
            if (first || !profile.setConfig || f.data.bytes != 39 ||
                f.data.lanes != head.width) return {};
            head.dataBytes = 39;
#else
            return {};
#endif
        } else if (!empty(f.data) || (sqi && tx[0] == 0x38)) return {};
        return plan;
    }

    // Tables 10-1/2 (LAN9252) and 9-1/2 (LAN9253/54).
    struct Pair { std::uint8_t read, write, address, data, dummy; };
    constexpr Pair pairs[]{
        {0x3B,0x32,1,2,1}, {0xBB,0xB2,2,2,2}, {0x6B,0x62,1,4,1},
        {0xEB,0xE2,4,4,4}, {0x0B,0x02,4,4,3}
    };
    for (const auto& pair : pairs) {
        if (tx[0] != (f.read ? pair.read : pair.write)) continue;
        if (sqi != (pair.read == 0x0B) || f.address.bytes != 2 || f.address.lanes != pair.address ||
            !f.data.bytes || f.data.lanes != pair.data) return {};
        const bool direct = profile.pdi == lan925x::SpiPdi::Direct;
        const bool system = direct && (tx[1] & 0x30) == 0x30;
        const auto offset = tx[2] & 3u;
        if (!direct && (offset || f.data.bytes % 4)) return {};
        // DS00003421B p. 166 and DS00003422B p. 187. A short write
        // to a direct system register can corrupt the addressed DWORD.
        if (system && offset) return {};
        if (f.read && !first) {
            // A 64-slot frame cannot carry a two-byte transfer length.
            if (f.length.bytes != 1 || f.length.lanes != pair.address || !tx[3]) return {};
            // At 10 MHz even configured reads have no inter-data gaps.
            if (f.data.bytes != tx[3] + offset || (system && tx[3] != 4)) return {};
        } else if (!empty(f.length)) return {};
        if (f.read) {
            if (f.dummy.bytes != pair.dummy || f.dummy.lanes != pair.address) return {};
        } else if (!empty(f.dummy)) return {};
        if (system && !f.read) {
            std::size_t slots = 4;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
            // At 10 MHz SETCFG inserts one zero between successive
            // bytes of a system write for every supported lane pair.
            if (profile.setConfig) slots = 7;
#endif
            if (f.data.bytes != slots) return {};
            if (slots == 7 && (tx[4] || tx[6] || tx[8])) return {};
        }

        head.width = pair.data;
        head.wideAddress = pair.address != 1;
        head.addressBytes = 2 + f.length.bytes;
        for (std::size_t i = 0; i < head.addressBytes; ++i)
            head.address = (head.address << 8) | tx[1+i];
        for (std::size_t i = 0; i < f.dummy.bytes; ++i)
            if (tx[1+head.addressBytes+i]) return {};

        // S3 DUMMY_OUT resets off. Drive zeros as address bits instead.
        // If they exceed the 32-bit register, pause BEFORE the dummies.
        // The last driven zero and RX always share one hardware launch.
        if (head.addressBytes + f.dummy.bytes <= 4) {
            head.address <<= 8 * f.dummy.bytes;
            head.addressBytes += f.dummy.bytes;
        } else {
            auto& zeros = plan.steps[plan.count++];
            zeros.width = pair.data;
            zeros.wideCommand = zeros.wideAddress = head.wideAddress;
            zeros.addressBytes = f.dummy.bytes - 1;
        }
        auto& tail = plan.steps[plan.count-1];
        tail.dataBytes = f.data.bytes;
        tail.read = f.read;
        return plan;
    }
    return {};
}

} // namespace bringup
#endif
