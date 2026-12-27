#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES && \
    defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "ControllerSession.h"
#include "SystemTiming.h"

namespace lan925x {

bool detail::validDirectWait(const SpiProfile& p) noexcept {
    if (p.directWait == DirectWait::Continuous) return !p.segments;
    if (!p.segments) return false;
    const auto& s = *p.segments;
    if (!s.shift || !s.end) return false;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (p.lanes != LaneFormat::Serial ? !s.beginLanes : !s.begin) return false;
#else
    if (!s.begin) return false;
#endif
    if (p.directWait == DirectWait::Pause) return s.pin == WaitPin::None;
    return p.directWait == DirectWait::WaitAck && s.level && s.polls && s.polls <= 64 &&
           (s.pin == WaitPin::LowOpenDrain || s.pin == WaitPin::HighPushPull);
}

// Figures 9-20/21. FASTREAD stops before the first pad. WRITE sends
// the first group immediately. Charge gaps to the preceding group.
std::size_t DirectPlan::segmentBytes(std::size_t index) const noexcept {
    const auto last = waitUs / 2;
    if (!ready() || index > last) return 0;
    if (!last) return wireBytes;
    const auto prefix = headerBytes + unsigned(lengthHigh != 0) + dummyBytes;
    const bool fast = headerBytes == 4;
    const auto mode = header[1] >> 6;
    const auto lane = header[2] & 3u;
    if (!fast && mode != 3) {
        const auto step = index & 3u;
        const auto current = mode == 1 ? lane+step : mode == 2 ? lane+4-step : lane;
        const auto gap = (current & 3) == 3 ? counts.betweenDwords : counts.withinDword;
        return (index ? 0u : prefix) + 1u + (index == last ? 0u : gap);
    }
    const auto first = fast ? prefix :
        prefix + 4-lane + (3-lane)*counts.withinDword + counts.betweenDwords;
    const auto stride = 4u + 3u*counts.withinDword + counts.betweenDwords;
    if (!index) return first;
    return index == last ? wireBytes-first-(index-1)*stride : stride;
}

// DS00003421B pp. 173-178 and DS00003422B pp. 194-199. Keep ownership
// through the final release, including a failed wait or late segment.
SpiTransfer detail::SpiSystem::exchangeSegments(const DirectPlan& plan, std::int64_t pending,
                                                const std::uint8_t* tx,
                                                std::uint8_t* rx, OperationCode& status) noexcept {
    using Code = OperationCode;
    const auto& io = *profile_.segments;
    auto* context = port_.context;
    SpiTransfer result{};
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    LaneFrame frame{};
    if (profile_.lanes != LaneFormat::Serial) {
        frame = laneFrame(profile_,tx,plan.wireBytes);
        context = static_cast<Controller*>(context)->laneContext_;
        result = io.beginLanes(context,frame,tx,rx,deadline_);
    } else
#endif
    result = io.begin(context,tx,rx,plan.wireBytes,deadline_);
    auto& attempt = progress_.attempt;
    status = checkpoint(attempt);
    if (result.clocks == ClockActivity::NotStarted && !result.sent && !result.received) {
        status = Code::TransferError;
        return result;
    }
    if (result.sent || result.received) status = Code::TransferError;
    const bool pin = pinVerified_ && profile_.directWait == DirectWait::WaitAck;
    const auto ready = [&](bool initial) {
        if (!pin) return initial ? Code::Success : waitDirect(attempt);
        bool sawWait = false;
        for (unsigned i = 0; i < io.polls; ++i) {
            bool high{};
            result.nativeError = io.level(context,high);
            const auto code = checkpoint(attempt);
            if (result.nativeError) return Code::TransferError;
            if (code != Code::Success) return code;
            if (high == (io.pin == WaitPin::HighPushPull)) {
                sawWait = true;
                continue;
            }
            // A missed pulse and stuck ACK look alike. Cover the full
            // interval independently unless WAIT was actually observed.
            return initial || sawWait ? Code::Success : waitDirect(attempt);
        }
        return Code::NotReady;
    };
    std::size_t index{};
    auto remaining = plan.waitUs;
    while (status == Code::Success && !result.nativeError && !result.cleanupError &&
           result.sent < plan.wireBytes) {
        const bool initial = result.sent == 0;
        status = ready(initial);
        if (status != Code::Success) break;
        const auto left = plan.wireBytes-result.sent;
        const auto bytes = plan.segmentBytes(index++);
        if (!bytes || bytes > left) {
            status = Code::InvalidRequest;
            break;
        }
        if (!initial) remaining -= 2;
        // Selection and pin polling can consume the margin for later
        // commands. Keep their clocks reserved through every slice.
        const auto bytesLeft = pending - static_cast<std::int64_t>(result.sent);
        const auto wire = (bytesLeft*8'000'000 + profile_.clockHz-1) / profile_.clockHz;
        if (deadline_ - previous_.nowUs <= wire + remaining + reservedHoldUs_) {
            status = Code::Deadline;
            break;
        }
        const auto part = io.shift(context,result.sent,bytes,deadline_);
        status = checkpoint(attempt);
        result.nativeError = part.nativeError;
        result.cleanupError = part.cleanupError;
        // A slice cannot prove that CS was never asserted. Preserve
        // valid prefixes even if one of the returned counts is impossible.
        if (part.clocks == ClockActivity::NotStarted && (part.sent || part.received)) {
            // recordTransfer excludes a contradictory attempt. Its earlier
            // slices have already retired and remain known progress.
            progress_.sent += static_cast<std::uint32_t>(result.sent);
            progress_.received += static_cast<std::uint32_t>(result.received);
            attempt.clockConflict = true;
            status = Code::TransferError;
        }
        if (part.sent <= bytes) result.sent += part.sent;
        if (part.received <= bytes) result.received += part.received;
        if (attempt.clockConflict) break;
        if (part.sent != bytes || part.received != bytes) {
            status = Code::LengthMismatch;
            break;
        }
    }
    const auto cleanup = io.end(context,deadline_);
    if (!result.cleanupError) result.cleanupError = cleanup;
    return result;
}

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
// most 24 quad dummy bytes.
std::uint8_t extra(DirectInterval wait, std::uint32_t hz, unsigned clocks = 8) noexcept {
    const auto required = (std::uint64_t{wait.requiredNs} * hz + 999'999'999) / 1'000'000'000;
    if (required <= wait.clocks) return 0;
    return static_cast<std::uint8_t>((required - wait.clocks + clocks - 1) / clocks);
}

} // namespace

DirectCounts detail::directCounts(const SpiProfile& profile) noexcept {
    const auto hz = profile.clockHz;
    const auto op = directInstruction(profile);
    const auto data = 8u / op.data;
    DirectCounts counts{};
    if (op.data == 1 && hz <= detail::readLimitHz) {
        const auto gaps = extra({8,370}, hz);
        counts.read = {extra({1,370}, hz), gaps, gaps};
    }
    auto first = extra({1,610}, hz, 8u/op.address);
    if (first < op.dummy) first = op.dummy;
    counts.fastRead = {first, 0, extra({4*data,610}, hz, data)};
    // Both write modes share a triple. Allow a one-byte final DWORD
    // forced by CS rising. Its gap also covers a byte at a boundary.
    auto& w = counts.write;
    w.betweenDwords = extra({data,490}, hz, data);
    w.withinDword = extra({data,250}, hz, data);
    if (w.betweenDwords && !w.withinDword) w.withinDword = 1;
    return counts;
}

namespace {
bool valid(const DirectCounts& c, const SpiProfile& profile) noexcept {
    const auto hz = profile.clockHz;
    const auto op = detail::directInstruction(profile);
    const auto data = 8u / op.data;
    // Application notes pp. 151-152,160 and 172-173,181. The third
    // count replaces the second at the boundary. READ and byte WRITE
    // forbid a nonzero third count with a zero second count.
    const auto legal = [](DirectDummies d) { return d.withinDword || !d.betweenDwords; };
    const auto& r = c.read;
    const auto& f = c.fastRead;
    const auto& w = c.write;
    if (!legal(r) || !legal(w) || f.initial < op.dummy) return false;
    if (op.data != 1 && (r.initial || r.withinDword || r.betweenDwords)) return false;
    if (op.data == 1 && hz <= detail::readLimitHz &&
        (!DirectInterval{1u+8u*r.initial,370}.fits(hz) ||
         !DirectInterval{8u+8u*r.withinDword,370}.fits(hz) ||
         !DirectInterval{8u+8u*r.betweenDwords,370}.fits(hz))) return false;
    // Padding fills the first word. The shortest following write
    // includes just the boundary gap and one data byte.
    return DirectInterval{1u+(8u/op.address)*f.initial,610}.fits(hz) &&
           DirectInterval{data*(4u+3u*f.withinDword+f.betweenDwords),610}.fits(hz) &&
           DirectInterval{data*(1u+w.withinDword),250}.fits(hz) &&
           DirectInterval{data*(1u+w.betweenDwords),490}.fits(hz);
}
} // namespace

std::optional<DirectConfig> planDirectConfig(const SpiProfile& profile, std::size_t maxWireBytes,
                                             std::optional<DirectCounts> proposed) noexcept {
    DirectConfig plan{};
    if (profile.pdi != SpiPdi::Direct || !hostReadBytes(profile) || profile.clockHz < 10'000'000 ||
        (!profile.higherDirectClock && profile.clockHz > 12'000'000) ||
        maxWireBytes < plan.frame.size()) return std::nullopt;
    plan.counts = proposed ? *proposed : detail::directCounts(profile);
    if (!valid(plan.counts, profile)) return std::nullopt;
    // Tables 9-1 to 9-3, pp. 142-147 and 163-168. Indices exclude
    // the opcode. Keep unselected instruction pairs at reset counts.
    plan.frame[0] = 0x01;
    const auto put = [&](unsigned index, DirectDummies d) {
        plan.frame[index+1] = d.initial;
        plan.frame[index+2] = d.withinDword;
        plan.frame[index+3] = d.betweenDwords;
    };
    put(3,{1,0,0});
    put(6,{1,0,0});
    put(9,{2,0,0});
    put(12,{1,0,0});
    put(15,{4,0,0});
    put(33,{3,0,0});
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (profile.lanes != LaneFormat::Serial) {
        // Program the SQI pair in the same frame, before any EQIO.
        auto sqi = profile;
        sqi.lanes = LaneFormat::Sqi;
        const auto counts = detail::directCounts(sqi);
        put(33,counts.fastRead);
        put(36,counts.write);
        unsigned index{};
        switch (profile.lanes) {
        case LaneFormat::DualData: index = 6; break;
        case LaneFormat::DualIo: index = 9; break;
        case LaneFormat::QuadData: index = 12; break;
        case LaneFormat::QuadIo: index = 15; break;
        case LaneFormat::Sqi: index = 33; break;
        default: return std::nullopt;
        }
        put(index,plan.counts.fastRead);
        put(index == 33 ? 36 : index+15,plan.counts.write);
        return plan;
    }
#endif
    put(0,plan.counts.read);
    put(3,plan.counts.fastRead);
    put(18,plan.counts.write);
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

CompatibilityResult Controller::Session::checkWaitMux() noexcept {
    CompatibilityResult result{};
    result.validation = recipe_.result();
    const auto reply = system_.read(SystemRegister::PmtCtrl);
    auto& d = result.detail;
    d = reply.detail;
    d.operation = Operation::DirectStartup;
    d.phase = OperationPhase::SystemRead;
    system_.publish(d);
    if (d.code == OperationCode::Success) {
        result.hostValue = reply.value;
        // Both B editions pp. 52,58. Even disabled PME can take the pad.
        const auto mux = (*reply.value >> 7) & 7;
        if (mux == 2 || mux > 4) {
            d.code = OperationCode::ConfigurationMismatch;
        } else {
            muxChecked_ = true;
            validating_ = !owner_.profile_.setConfig || owner_.configConfirmed_;
            d.code = OperationCode::Pending;
        }
    }
    if (d.code != OperationCode::Pending) {
        prior_ = AccessState::Closed;
        releaseDiscovery(d);
    }
    return result;
}

CompatibilityResult Controller::Session::advanceConfig(std::uint16_t remaining,
                                                         std::uint32_t pauses) noexcept {
    CompatibilityResult result{};
    result.validation = recipe_.result();
    auto& d = result.detail;
    if (!owner_.configGeneration_) {
        const auto generation = system_.last().generation;
        remaining += static_cast<std::uint16_t>(detail::hostLayout(owner_.profile_,true).read);
        system_.reserve(0,0,pauses,remaining);
        d = system_.setConfig().detail;
        // The completion observation can already belong to a new generation.
        if (d.attempt.deviceEffectPossible) owner_.configGeneration_ = generation;
        if (d.code == OperationCode::Success) system_.configured(true);
    } else {
        system_.reserve(0,0,pauses,remaining);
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
