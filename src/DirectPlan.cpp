#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "SystemAccess.h"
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
void intervals(DirectPlan& plan, const DirectRequest& r, DirectDummies counts,
               detail::LaneInstruction op) noexcept {
    const auto address = 8u / op.address, data = 8u / op.data;
    const unsigned initial = counts.initial;
    const unsigned within = counts.withinDword, between = counts.betweenDwords;
    const auto firstRoom = 4 - (r.address & 3u);
    plan.idleNs = 50; // Table 9-4
    switch (r.command) {
    case Command::Read:
        plan.first = {1 + 8 * initial, 370};
        if (r.length > 1) plan.following = {8 + 8*within, 370};
        break;
    case Command::FastRead:
        plan.first = {1 + address * initial, 610};
        // Padding starts the next fetch. It cannot extend the initial wait.
        if (r.length > firstRoom) plan.following = {data*(4 + 3*within + between), 610};
        break;
    case Command::ByteWrite:
        // The selected boundary count is never less than the within-word count.
        if (r.length > 1) plan.following = {data*(1 + within), 250};
        plan.idleNs = 250;
        break;
    case Command::DwordWrite: {
        auto last = r.length;
        if (r.length > firstRoom) {
            const auto remaining = r.length - firstRoom;
            if (remaining >= 4) plan.following = {data*(4 + 3*within + between), 490};
            last = 1 + (remaining - 1) % 4;
            if (last < 4) plan.finalPartial = {
                data * (std::uint32_t(last) + between + (std::uint32_t(last)-1)*within), 490};
        }
        plan.idleNs = 250 + 80 * std::uint32_t(last - 1);
        break;
    }
    }
}

// Count the gaps following lane 3, excluding the last data byte.
// FASTREAD shifts the leading pads as part of the first aligned DWORD.
std::uint32_t gaps(const DirectRequest& r, DirectDummies counts, std::size_t pads) noexcept {
    // A fixed lane-3 byte write can exceed 65535 wire bytes. Both
    // the 14-bit length and the address have already been checked.
    const auto spaces = static_cast<std::uint32_t>(r.length + pads - 1);
    const auto lane = static_cast<std::uint32_t>(r.address & 3u);
    std::uint32_t boundaries{};
    if (r.command == Command::FastRead) boundaries = spaces / 4;
    else if (r.progression == Address::Increment) boundaries = (lane + spaces) / 4;
    else if (r.progression == Address::Fixed) boundaries = lane == 3 ? spaces : 0;
    else boundaries = (3 - ((lane + 1) & 3u) + spaces) / 4;
    return boundaries * counts.betweenDwords + (spaces - boundaries) * counts.withinDword;
}
} // namespace

bool DirectInterval::fits(std::uint32_t clockHz) const noexcept {
    return detail::intervalFits(requiredNs, 0, clocks, clockHz);
}

DirectPlan planDirect(const SpiProfile& profile, DirectRequest r, std::size_t maxWireBytes) noexcept {
    // Share declaration checks only. The probe's system READ has no core waits.
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (!detail::validDirectWait(profile)) return {Status::UnsupportedWait};
#else
    if (profile.directWait != DirectWait::Continuous) return {Status::UnsupportedWait};
#endif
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
    if (r.wait != DirectWait::Continuous && r.wait != profile.directWait)
        return {Status::UnsupportedWait};

    // Tables 9-1 to 9-3. READ has no dual, quad or SQI encoding.
    const auto op = detail::directInstruction(profile);
    if (op.data != 1 && r.command == Command::Read) return {Status::InvalidCommand};
    const bool fast = r.command == Command::FastRead;
    DirectDummies counts{static_cast<std::uint8_t>(fast ? op.dummy : 0),0,0};
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (profile.setConfig) {
        const auto c = detail::directCounts(profile);
        counts = fast ? c.fastRead : r.command == Command::Read ? c.read : c.write;
    }
#endif
    if (r.dummies && (r.dummies->initial != counts.initial ||
                      r.dummies->withinDword != counts.withinDword ||
                      r.dummies->betweenDwords != counts.betweenDwords)) return {Status::UnsupportedDummies};

    DirectPlan plan{};
    intervals(plan, r, counts, op);
    const auto hz = profile.clockHz;
    const bool segmented = profile.directWait != DirectWait::Continuous && r.command != Command::Read;
    if (!segmented && (!plan.first.fits(hz) || !plan.following.fits(hz) || !plan.finalPartial.fits(hz))) {
        plan.status = Status::InsufficientClocks;
    } else if (r.command == Command::Read || hz < 10'000'000 || (!higherClock && hz > 12'000'000)) {
        plan.status = Status::OutsideStaticProfile;
    } else {
        const auto pad = fast ? r.address & 3u : 0u;
        const auto header = fast ? 4u : 3u;
        const auto total = header + unsigned(fast && r.length > 127) + counts.initial + pad +
                           r.length + gaps(r, counts, pad);
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        if (profile.longFrames && (r.length > 127 || total > 135) &&
            profile.longFrames->capacity < maxWireBytes)
            maxWireBytes = profile.longFrames->capacity;
#endif
        if (total > maxWireBytes) {
            plan.status = Status::FrameTooLarge;
            return plan;
        }
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        plan.counts = counts;
        if (segmented) {
            plan.wait = profile.directWait;
            const auto group = r.command == Command::ByteWrite ? 1u : 4u;
            const auto first = group == 1 ? 1u : 4u - (r.address & 3u);
            const auto stops = unsigned(fast) + (r.length > first ? 1+(r.length-first-1)/group : 0);
            plan.waitUs = static_cast<std::uint32_t>(2*stops);
        }
#endif
        const unsigned mode = r.command == Command::DwordWrite ? 3u : unsigned(r.progression);
        plan.header[0] = fast ? op.read : op.write;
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
        plan.dummyBytes = counts.initial;
        plan.padBytes = pad;
        plan.wireBytes = static_cast<std::size_t>(total);
        plan.status = Status::Ready;
    }
    return plan;
}

} // namespace lan925x
#endif
