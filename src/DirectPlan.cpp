#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "LAN925x/DirectPlan.h"
#include "SystemTiming.h"

namespace lan925x {
namespace {
using Command = DirectCommand;
using Address = DirectAddress;
using Status = DirectStatus;

// DS00003421B pp. 166-172 and DS00003422B pp. 187-193. Never cross
// between core, process RAM and system registers in one command.
bool inWindow(const DirectRequest& r) noexcept {
    if (r.address >= 0x3000) return false;
    const std::size_t base = r.address < 0x1000 ? 0 : 0x1000;
    const std::size_t end = base ? 0x3000 : 0x1000;
    if (r.progression == Address::Increment) return r.length <= end - r.address;

    // Fixed and descending FASTREAD always visit whole aligned DWORDs.
    const bool word = r.command == Command::FastRead;
    if (word && ((r.address | r.length) & 3)) return false;
    return r.progression == Address::Fixed ||
           r.length - (word ? 4u : 1u) <= r.address - base;
}

// Preliminary section 9.3.2.3 and figures 9-19 through 9-21, pp. 168-175
// and 189-196. No credit for CS hold, output delay or host sampling delay.
void intervals(DirectPlan& plan, const DirectRequest& r, unsigned initial) noexcept {
    const auto firstRoom = 4 - (r.address & 3u);
    plan.idleNs = 50; // Table 9-4
    switch (r.command) {
    case Command::Read:
        plan.first = {1 + 8 * initial, 370};
        if (r.length > 1) plan.following = {8, 370};
        break;
    case Command::FastRead:
        plan.first = {1 + 8 * initial, 610};
        // Padding starts the next fetch. It cannot extend the initial wait.
        if (r.length > firstRoom) plan.following = {32, 610};
        break;
    case Command::ByteWrite:
        if (r.length > 1) plan.following = {8, 250};
        plan.idleNs = 250;
        break;
    case Command::DwordWrite: {
        auto last = r.length;
        if (r.length > firstRoom) {
            const auto remaining = r.length - firstRoom;
            if (remaining >= 4) plan.following = {32, 490};
            last = 1 + (remaining - 1) % 4;
            if (last < 4) plan.finalPartial = {8 * std::uint32_t(last), 490};
        }
        plan.idleNs = 250 + 80 * std::uint32_t(last - 1);
        break;
    }
    }
}
} // namespace

bool DirectInterval::fits(std::uint32_t clockHz) const noexcept {
    return detail::intervalFits(requiredNs, 0, clocks, clockHz);
}

DirectPlan planDirect(const SpiProfile& profile, DirectRequest r, std::size_t maxWireBytes) noexcept {
    // Share declaration checks only. The probe's system READ has no core waits.
    if (profile.directWait != DirectWait::Continuous) return {Status::UnsupportedWait};
    if (profile.pdi != SpiPdi::Direct || !hostReadBytes(profile)) return {};
    if (r.command > Command::DwordWrite || r.progression > Address::Decrement ||
        (r.command == Command::DwordWrite && r.progression != Address::Increment))
        return {Status::InvalidCommand};
    std::size_t maxLength = 127;
    bool higherClock = false;
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (profile.longFrames) maxLength = 0x3FFF;
    higherClock = profile.higherDirectClock;
#endif
    if (!r.length || r.length > maxLength) return {Status::InvalidLength};
    if (!inWindow(r)) return {Status::InvalidWindow};
    if (r.wait != DirectWait::Continuous) return {Status::UnsupportedWait};

    // SPI reset values in table 9-3, not the SQI row.
    const bool fast = r.command == Command::FastRead;
    const unsigned initial = fast ? 1u : 0u;
    if (r.dummies && (r.dummies->initial != initial || r.dummies->withinDword ||
                      r.dummies->betweenDwords)) return {Status::UnsupportedDummies};

    DirectPlan plan{};
    intervals(plan, r, initial);
    const auto hz = profile.clockHz;
    if (!plan.first.fits(hz) || !plan.following.fits(hz) || !plan.finalPartial.fits(hz)) {
        plan.status = Status::InsufficientClocks;
    } else if (r.command == Command::Read || hz < 10'000'000 || (!higherClock && hz > 12'000'000)) {
        plan.status = Status::OutsideStaticProfile;
    } else {
        const auto pad = fast ? r.address & 3u : 0u;
        const auto header = fast ? 4u : 3u;
        const auto total = header + unsigned(fast && r.length > 127) + initial + pad + r.length;
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        if (r.length > 127 && profile.longFrames->capacity < maxWireBytes)
            maxWireBytes = profile.longFrames->capacity;
#endif
        if (total > maxWireBytes) {
            plan.status = Status::FrameTooLarge;
            return plan;
        }
        const unsigned mode = r.command == Command::DwordWrite ? 3u : unsigned(r.progression);
        plan.header[0] = fast ? 0x0B : 0x02;
        plan.header[1] = std::uint8_t((mode << 6) | (r.address >> 8));
        plan.header[2] = std::uint8_t(r.address);
        if (fast) {
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
            const auto length = encodeDirectLength(r.length);
            if (!length) return {Status::InvalidLength};
            plan.header[3] = length->first;
            plan.lengthHigh = length->second;
#else
            plan.header[3] = std::uint8_t(r.length);
#endif
        }
        plan.headerBytes = header;
        plan.dummyBytes = initial;
        plan.padBytes = pad;
        plan.wireBytes = total;
        plan.status = Status::Ready;
    }
    return plan;
}

} // namespace lan925x
#endif
