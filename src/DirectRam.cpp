#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "PramEngine.h"

#include <algorithm>

namespace lan925x {
namespace {

// Fill the port up to the one-byte length limit. A new FASTREAD needs
// its own dummy and pads even if the previous frame ended mid-DWORD.
std::size_t chunk(const SpiProfile& profile, std::size_t capacity, std::size_t address,
                  std::size_t left, bool write) noexcept {
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    // The owner selected one CS per span. Never silently split a long command.
    if (profile.longFrames) return left;
    if (profile.setConfig) {
        // The size grows monotonically, including the boundary gaps.
        // At most seven probes for the largest short frame that fits.
        const auto limit = (std::min)(capacity,std::size_t{135});
        std::size_t lo = 0, hi = (std::min)(left,std::size_t{127});
        while (lo < hi) {
            const auto n = (lo + hi + 1) / 2;
            if (planDirect(profile,detail::directRequest(address,n,write),limit).ready()) lo = n;
            else hi = n - 1;
        }
        return lo;
    }
#else
    (void)profile;
#endif
    const auto overhead = write ? 3 : 5 + (address & 3);
    return capacity <= overhead ? 0 : (std::min)({left, capacity - overhead, std::size_t{127}});
}
} // namespace

detail::DirectSpan detail::planDirectSpan(const SpiProfile& profile, std::size_t capacity,
                                          RamSpan span) noexcept {
    if (span.address < 0x1000 || span.address >= 0x3000 || span.length > 0x3000 - span.address)
        return {};
    const bool write = span.storage.source != nullptr;
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    const auto* payload = write ? span.storage.source : span.storage.destination;
    if (profile.longFrames && !validDirectBuffers(*profile.longFrames, payload, span.length)) return {};
#endif
    DirectSpan total{};
    while (span.length) {
        const auto n = chunk(profile, capacity, span.address, span.length, write);
        const auto frame = planDirect(profile, directRequest(span.address, n, write), capacity);
        if (!frame.ready() || frame.wireBytes > 0xFFFFu - total.wireBytes) return {};
        total.wireBytes += static_cast<std::uint16_t>(frame.wireBytes);
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        // At most one stop per payload byte in the 8 KiB window.
        total.waitUs += static_cast<std::uint16_t>(frame.waitUs);
#endif
        ++total.commands;
        span.address += n;
        span.length -= n;
    }
    return total;
}

detail::PramReply Controller::PramEngine::moveDirect() noexcept {
    auto& r = result_;
    auto& system = session_.system_;
    const auto& owner = session_.owner_;
    const auto phase = write_ ? OperationPhase::DirectWrite : OperationPhase::DirectRead;
    const auto address = r.address + r.hostBytes;
    const auto capacity = owner.port_.maxBytes;
    const auto n = chunk(owner.profile_, capacity, address, r.length - r.hostBytes, write_);
    const auto frame = planDirect(owner.profile_, detail::directRequest(address, n, write_), capacity);
    if (!frame.ready() || !direct_.commands || frame.wireBytes > direct_.wireBytes) {
        r.detail.code = OperationCode::Invalidated;
        return publish(phase, false);
    }
    direct_.wireBytes -= static_cast<std::uint16_t>(frame.wireBytes);
    auto hold = write_ ? detail::directHoldUs * direct_.commands : 0;
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    direct_.waitUs -= static_cast<std::uint16_t>(frame.waitUs);
    hold += direct_.waitUs;
#endif
    system.reserve(0, 0, hold, direct_.wireBytes);
    --direct_.commands;
    r.detail = system.transferDirect(address, n, write_ ? storage_.source + r.hostBytes : nullptr,
                                     write_ ? nullptr : storage_.destination + r.hostBytes).detail;
    if (r.detail.code == OperationCode::Success) {
        r.hostBytes += n;
        r.coreBytes = r.possibleBytes = r.hostBytes;
        if (direct_.commands) r.detail.code = OperationCode::Pending;
    } else if (r.detail.attempt.deviceEffectPossible) {
        // The adapter's known prefix need not bound clocks. FASTREAD may
        // prefetch on length, and a later CS rise may flush a write tail.
        r.possibleBytes += n;
    }
    return publish(phase, false);
}

} // namespace lan925x
#endif
