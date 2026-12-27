#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES && \
    defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "ControllerSession.h"
#include "SystemTiming.h"

namespace lan925x {

// DS00003421B pp. 142, 153 and DS00003422B pp. 163, 174. The
// explicit bit assignments put the low seven bits in the first byte.
std::optional<DirectLength> encodeDirectLength(std::size_t bytes) noexcept {
    if (!bytes || bytes > 0x3FFF) return std::nullopt;
    const auto high = static_cast<std::uint8_t>(bytes >> 7);
    return DirectLength{static_cast<std::uint8_t>((bytes & 127u) | (high ? 128u : 0u)), high};
}

namespace {
// Preliminary section 9.3.2.3, DS00003421B pp. 172-175 and
// DS00003422B pp. 193-196. Round up, crediting only clocks
// inside this interval. At 80 MHz even the first fetch needs at
// most six extra bytes.
std::uint8_t extra(DirectInterval wait, std::uint32_t hz) noexcept {
    const auto required = (std::uint64_t{wait.requiredNs} * hz + 999'999'999) / 1'000'000'000;
    if (required <= wait.clocks) return 0;
    return static_cast<std::uint8_t>((required - wait.clocks + 7) / 8);
}

} // namespace

DirectCounts detail::directCounts(std::uint32_t hz) noexcept {
    DirectCounts counts{};
    if (hz <= detail::readLimitHz) {
        const auto gaps = extra({8,370}, hz);
        counts.read = {extra({1,370}, hz), gaps, gaps};
    }
    counts.fastRead = {extra({1,610}, hz), 0, extra({32,610}, hz)};
    // Both write modes share a triple. Allow a one-byte final DWORD
    // forced by CS rising. Its gap also covers a byte at a boundary.
    auto& w = counts.write;
    w.betweenDwords = extra({8,490}, hz);
    w.withinDword = extra({8,250}, hz);
    if (w.betweenDwords && !w.withinDword) w.withinDword = 1;
    return counts;
}

namespace {
bool valid(const DirectCounts& c, std::uint32_t hz) noexcept {
    // Application notes pp. 151-152,160 and 172-173,181. The third
    // count replaces the second at the boundary. READ and byte WRITE
    // forbid a nonzero third count with a zero second count.
    const auto legal = [](DirectDummies d) { return d.withinDword || !d.betweenDwords; };
    const auto& r = c.read;
    const auto& f = c.fastRead;
    const auto& w = c.write;
    if (!legal(r) || !legal(w) || !f.initial) return false;
    if (hz <= detail::readLimitHz &&
        (!DirectInterval{1u+8u*r.initial,370}.fits(hz) ||
         !DirectInterval{8u+8u*r.withinDword,370}.fits(hz) ||
         !DirectInterval{8u+8u*r.betweenDwords,370}.fits(hz))) return false;
    // Padding fills the first word. The shortest following write
    // includes just the boundary gap and one data byte.
    return DirectInterval{1u+8u*f.initial,610}.fits(hz) &&
           DirectInterval{32u+24u*f.withinDword+8u*f.betweenDwords,610}.fits(hz) &&
           DirectInterval{8u+8u*w.withinDword,250}.fits(hz) &&
           DirectInterval{8u+8u*w.betweenDwords,490}.fits(hz);
}
} // namespace

std::optional<DirectConfig> planDirectConfig(const SpiProfile& profile, std::size_t maxWireBytes,
                                             std::optional<DirectCounts> proposed) noexcept {
    DirectConfig plan{};
    if (profile.pdi != SpiPdi::Direct || !hostReadBytes(profile) || profile.clockHz < 10'000'000 ||
        (!profile.higherDirectClock && profile.clockHz > 12'000'000) ||
        maxWireBytes < plan.frame.size()) return std::nullopt;
    plan.counts = proposed ? *proposed : detail::directCounts(profile.clockHz);
    if (!valid(plan.counts, profile.clockHz)) return std::nullopt;
    // Tables 9-1 to 9-3, pp. 142-147 and 163-168. Preserve the dual,
    // quad and SQI reset counts. Table indices exclude the opcode.
    plan.frame[0] = 0x01;
    const auto put = [&](unsigned index, DirectDummies d) {
        plan.frame[index+1] = d.initial;
        plan.frame[index+2] = d.withinDword;
        plan.frame[index+3] = d.betweenDwords;
    };
    put(0,plan.counts.read);
    put(3,plan.counts.fastRead);
    put(6,{1,0,0});
    put(9,{2,0,0});
    put(12,{1,0,0});
    put(15,{4,0,0});
    put(18,plan.counts.write);
    put(33,{3,0,0});
    return plan;
}

detail::SystemReply detail::SpiSystem::setConfig() noexcept {
    const auto plan = planDirectConfig(profile_,port_.maxBytes);
    if (!plan || !profile_.setConfig || configured_) return fail(OperationCode::InvalidRequest);
    std::array<std::uint8_t,40> rx{};
    // SETCFG has no address. Use the Invalid path and a dedicated phase.
    auto reply = runFrame(RegisterPath::Invalid,0,plan->frame.data(),rx.data(),rx.size(),true);
    reply.detail.phase = OperationPhase::SetConfig;
    publish(reply.detail);
    return reply;
}

CompatibilityResult Controller::Session::advanceConfig(std::uint16_t remaining) noexcept {
    CompatibilityResult result{};
    result.validation = recipe_.result();
    auto& d = result.detail;
    if (!owner_.configGeneration_) {
        const auto generation = system_.last().generation;
        remaining += static_cast<std::uint16_t>(detail::hostLayout(owner_.profile_,true).read);
        system_.reserve(0,0,0,remaining);
        d = system_.setConfig().detail;
        // The completion observation can already belong to a new generation.
        if (d.attempt.deviceEffectPossible) owner_.configGeneration_ = generation;
        if (d.code == OperationCode::Success) system_.configured(true);
    } else {
        system_.reserve(0,0,0,remaining);
        const auto reply = system_.read(SystemRegister::ByteTest);
        d = reply.detail;
        d.phase = OperationPhase::ByteTest;
        system_.publish(d);
        if (d.code == OperationCode::Success) {
            result.hostValue = reply.value;
            d.code = detail::checkHostSample(owner_.profile_,SystemRegister::ByteTest,*reply.value);
            validating_ = d.code == OperationCode::Success;
        }
    }
    d.operation = Operation::DirectStartup;
    d.open.writePossiblyCommitted = owner_.configGeneration_.has_value();
    if (d.code == OperationCode::Success) d.code = OperationCode::Pending;
    else releaseDiscovery(d);
    return result;
}

bool detail::validDirectBuffers(const DirectBuffers& buffers, const std::uint8_t* payload,
                                std::size_t length) noexcept {
    // Compare distances without forming an unchecked end pointer. The
    // caller guarantees the backing objects and their actual extents.
    const auto separate = [](const std::uint8_t* a, std::size_t n,
                             const std::uint8_t* b, std::size_t m) {
        const auto x = reinterpret_cast<std::uintptr_t>(a);
        const auto y = reinterpret_cast<std::uintptr_t>(b);
        return x < y ? y - x >= n : x - y >= m;
    };
    const auto& b = buffers;
    return b.tx && b.rx && b.capacity && separate(b.tx, b.capacity, b.rx, b.capacity) &&
           (!length || (payload && separate(b.tx, b.capacity, payload, length) &&
                        separate(b.rx, b.capacity, payload, length)));
}

} // namespace lan925x
#endif
