#include "SystemAccess.h"
#include "SystemTiming.h"

#include <array>
#include <limits>

namespace lan925x {

std::size_t hostReadBytes(const SpiProfile& p) noexcept {
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (!detail::validDirectWait(p)) return 0;
    if ((p.higherDirectClock || p.longFrames || p.setConfig || p.segments) &&
        p.pdi != SpiPdi::Direct) return 0;
    if (p.longFrames && !detail::validDirectBuffers(*p.longFrames)) return 0;
#else
    if (p.directWait != DirectWait::Continuous) return 0;
#endif
#endif
    if (detail::beckhoff(p.pdi)) {
        return p.externalEepromDefaults && p.revision.value_or(0xFFFF) != 0xFFFF &&
               p.mode <= 3 && p.clockHz && p.clockHz <= p.boardLimitHz && p.clockHz <= 20'000'000 &&
               registerInfo(p.device, p.pdi, SystemRegister::ByteTest)
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
               && p.lanes == LaneFormat::Serial
#endif
               ? 8 : 0;
    }
    if (!p.externalEepromDefaults || !p.revision || *p.revision == 0xFFFF ||
        (p.mode != 0 && p.mode != 3) || !p.clockHz || p.clockHz > p.boardLimitHz ||
        p.clockHz > detail::spiLimitHz || !registerInfo(p.device, p.pdi, SystemRegister::ByteTest)) {
        return 0;
    }
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (p.lanes != LaneFormat::Serial) {
        const auto op = detail::instruction(p.lanes);
        if (!op.data) return 0;
#if !defined(LAN925X_ENABLE_DIRECT_SPI) || !LAN925X_ENABLE_DIRECT_SPI
        if (p.pdi != SpiPdi::Compatibility) return 0;
#endif
        return 7u + unsigned(p.device != Device::Lan9252) + op.dummy;
    }
#endif
    if (p.clockHz <= detail::readLimitHz) return 7;
    return p.device == Device::Lan9252 ? 8 : 9;
}

namespace detail {
HostLayout hostLayout(const SpiProfile& profile, bool configured) noexcept {
    const auto reset = hostReadBytes(profile);
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (reset && configured) {
        // Section 9.3.1. System commands each carry one aligned DWORD,
        // so only initial and intra-DWORD gaps contribute.
        const auto counts = directCounts(profile);
        const auto read = reset == 7 ? counts.read : counts.fastRead;
        const auto header = reset == 7 ? 3u : 4u;
        return {header + read.initial + 4u + 3u*read.withinDword,
                7u + 3u*counts.write.withinDword, read.withinDword, counts.write.withinDword};
    }
#else
    (void)configured;
#endif
    return {reset,7};
}

namespace {

#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
using Frame = std::array<std::uint8_t, 8 + 16 * 4>; // 53/54 SQIOR with four initial dummies.
#else
using Frame = std::array<std::uint8_t, 5 + 16 * 4>;
#endif

// DS00001909A figures 10-4/5/11, DS00003421B and DS00003422B figures
// 9-6/7/13. Fixed address and no trailing dummy.
Frame encode(const SpiProfile& profile, std::uint16_t address, std::size_t size,
             std::size_t writeGap,
             std::optional<std::uint32_t> data, const FifoBurst* burst, const std::uint8_t* source) noexcept {
    Frame tx{};
    tx[1] = static_cast<std::uint8_t>(address >> 8);
    tx[2] = static_cast<std::uint8_t>(address);
    const auto device = profile.device;
    std::uint8_t read = 0x0B, write = 0x02;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (profile.lanes != LaneFormat::Serial) {
        const auto op = instruction(profile.lanes);
        read = op.read;
        write = op.write;
    }
#endif
    if (source) {
        // The aligned FIFO port takes complete DWORDs. Leave both edge
        // pads zero and touch only the caller's valid slice.
        tx[0] = write;
        for (std::size_t i = 0; i < burst->imageBytes; ++i)
            tx[3 + burst->firstLane + i] = source[burst->imageOffset + i];
    } else if (data) {
        tx[0] = write;
        for (unsigned i = 0; i < 4; ++i)
            tx[3 + i*(1+writeGap)] = static_cast<std::uint8_t>(*data >> (8 * i));
    } else if (hostReadBytes(profile) == 7) {
        tx[0] = 0x03;
        if (device != Device::Lan9252) tx[size - 1] = 0xFF; // End READ without prefetch.
    } else {
        tx[0] = read;
        if (device != Device::Lan9252) tx[3] = burst ? static_cast<std::uint8_t>(4 * burst->words) : 4;
    }
    return tx;
}

std::uint32_t payload(const std::uint8_t* bytes, std::size_t stride) noexcept {
    return std::uint32_t{bytes[0]} | (std::uint32_t{bytes[stride]} << 8) |
           (std::uint32_t{bytes[2*stride]} << 16) | (std::uint32_t{bytes[3*stride]} << 24);
}

void recordTransfer(OperationResult& detail, const SpiTransfer& transfer, std::size_t size) noexcept {
    auto& attempt = detail.attempt;
    attempt.requested = size;
    attempt.sent = transfer.sent;
    attempt.received = transfer.received;
    attempt.clocks = transfer.clocks;
    attempt.lengthMismatch = transfer.sent != size || transfer.received != size;
    attempt.clockConflict |= transfer.clocks == ClockActivity::NotStarted &&
                             (transfer.sent != 0 || transfer.received != 0);
    // Even a read can wake the part or change access-error diagnostics.
    attempt.deviceEffectPossible = transfer.clocks != ClockActivity::NotStarted || attempt.clockConflict;
    detail.deviceEffectPossible |= attempt.deviceEffectPossible;
    detail.nativeError = transfer.nativeError;
    detail.cleanupError = transfer.cleanupError;
    detail.open.busNotReleased = transfer.cleanupError != 0;
    // Admission reserves space for both totals. Never add an impossible count.
    if (attempt.clockConflict) return;
    if (transfer.sent <= size) detail.sent += static_cast<std::uint32_t>(transfer.sent);
    if (transfer.received <= size) detail.received += static_cast<std::uint32_t>(transfer.received);
}

} // namespace

OperationCode SpiSystem::checkpoint(AttemptResult& a) noexcept {
    return checkpoint(a, port_.observe(port_.context));
}

OperationCode SpiSystem::checkpoint(AttemptResult& a, SpiObservation now) noexcept {
    a.generationChanged |= now.generation != previous_.generation;
    a.invalidTime |= previous_.nowUs < 0 || now.nowUs < previous_.nowUs;
    a.deadlineReached |= previous_.nowUs >= deadline_ || now.nowUs >= deadline_;
    previous_.nowUs = now.nowUs;
    if (a.generationChanged || (mapping_ && *mapping_ != epoch_)) return OperationCode::Invalidated;
    if (a.invalidTime) return OperationCode::ClockError;
    if (a.deadlineReached) return OperationCode::Deadline;
    return OperationCode::Success;
}

void SpiSystem::publish(OperationResult& d) noexcept {
    const bool timelyReturn = d.attempt.requested && !d.attempt.deadlineReached;
    const auto final = checkpoint(d.attempt);
    if (timelyReturn && d.attempt.deadlineReached) d.attempt.deadlineAfterReturn = true;
    if (final != OperationCode::Success &&
        (d.code == OperationCode::Success || d.code == OperationCode::Pending))
        d.code = final;
}

SystemReply SpiSystem::exchange(SystemRegister reg, std::size_t index,
                                std::optional<std::uint32_t> data,
                                std::uint16_t followingReads, std::uint16_t followingWrites,
                                const FifoBurst* burst, std::uint8_t* destination,
                                const std::uint8_t* source) noexcept {
    auto& d = progress_;
    if (failed_) return {d};
    d.attempt = {};
    d.space = RegisterPath::Invalid;
    d.offset = 0;
    const auto layout = hostLayout(profile_,configured_);
    const auto readSize = layout.read;
    const bool write = data || source;
    const auto info = registerInfo(profile_.device, profile_.pdi, reg, index);
    if (!readSize || (sample_ && profile_.device == Device::Lan9252) ||
        !info || info->path != RegisterPath::System || info->widthBytes != 4 ||
        info->address > 0x3FFC || (info->address & 3) ||
        (write ? info->writeEffect == WriteEffect::Unavailable
              : info->readEffect == ReadEffect::Unavailable))
        return fail(OperationCode::InvalidRequest);
    if (!port_.observe || (!port_.exchange
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
                            && !parallel_
#endif
    )) return fail(OperationCode::InvalidPort);
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (!beckhoffPortMatches(profile_, port_)) return fail(OperationCode::InvalidPort);
    if (beckhoff(profile_.pdi)) {
        if (burst) return fail(OperationCode::InvalidRequest);
        return systemBeckhoff(reg, *info, data, followingReads, followingWrites);
    }
#endif
    const auto writeSize = layout.write;
    const auto header = write ? 3 : readSize - 4;
    if (burst && ((!destination && !source) || profile_.pdi != SpiPdi::Compatibility ||
                  !burst->words || burst->words > 16 || burst->wireBytes != header + 4 * burst->words ||
                  burst->firstLane > 3 || burst->imageBytes > 4 * burst->words - burst->firstLane))
        return fail(OperationCode::InvalidRequest);
    const std::size_t size = burst ? burst->wireBytes : write ? writeSize : readSize;
    if (size > port_.maxBytes || (followingReads && readSize > port_.maxBytes))
        return fail(OperationCode::FrameTooLarge);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (parallel_) return exchangeParallel(reg, *info, data, followingReads, followingWrites,
                                        burst, destination, source);
#endif

    const auto tx = encode(profile_, info->address, size, layout.writeGap, data, burst, source);
    Frame rx{};
    auto reply = runFrame(info->path, info->address, tx.data(), rx.data(), size, write,
                          followingReads, followingWrites);
    if (reply.detail.code != OperationCode::Success) return reply;
    if (destination) {
        const auto start = readSize - 4 + burst->firstLane;
        for (std::size_t i = 0; i < burst->imageBytes; ++i)
            destination[burst->imageOffset + i] = rx[start + i];
    } else if (!write) reply.value = payload(rx.data() + size - 4 - 3*layout.readGap, 1+layout.readGap);
    return reply;
}

SystemReply SpiSystem::runFrame(RegisterPath space, std::uint16_t address, const std::uint8_t* tx,
                                std::uint8_t* rx, std::size_t size, bool write,
                                std::uint16_t followingReads, std::uint16_t followingWrites,
                                const DirectPlan* plan) noexcept {
    auto& d = progress_;
    if (failed_) return {d};
    d.attempt = {};
    d.space = space;
    d.offset = address;
    const auto layout = hostLayout(profile_,configured_);
    const auto readSize = layout.read;
    const auto writeSize = layout.write;
    if (!d.attempts) {
        if (anchored_) {
            const auto entry = checkpoint(d.attempt);
            if (entry != OperationCode::Success) return fail(entry);
        } else {
            previous_ = port_.observe(port_.context);
        }
    }
    const auto admission = checkpoint(d.attempt);
    if (admission != OperationCode::Success) return fail(admission);

    // Prior successful attempts were full duplex. Reserve the remaining
    // clocks even if the caller's clock stalls. Round the aggregate up once.
    const auto wireUs = [&](std::int64_t bytes) {
        const auto clocks = (bytes * 8'000'000 + profile_.clockHz - 1) / profile_.clockHz;
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
        // Charge the declared recovery interval once per byte so the
        // estimate covers even an unknown partition into later CS sessions.
        if (beckhoff(profile_.pdi)) {
            const auto ns = port_.beckhoff->inactiveNs;
            return clocks + bytes * (ns / 1000) + (bytes * (ns % 1000) + 999) / 1000;
        }
#endif
        return clocks;
    };
    // The first frame can start only after admission. A pause since
    // entry cannot account for any of its clocks. On later admissions
    // restart only when elapsed time covers all earlier clocks and no
    // explicit reset hold needs the original budget.
    if (!wireBytes_ || (!reservedHoldUs_ && !elapsedHoldUs_ &&
                        previous_.nowUs - start_ >= wireUs(wireBytes_))) {
        start_ = previous_.nowUs;
        wireBytes_ = 0;
    }
    // Widen before multiplying even when size_t and int are both 16 bits.
    const auto pending = static_cast<std::int64_t>(size) + reservedWireBytes_ +
                         static_cast<std::int64_t>(readSize) * (std::int64_t{followingReads} + reservedReads_) +
                         static_cast<std::int64_t>(writeSize) * (std::int64_t{followingWrites} + reservedWrites_);
    const auto total = std::int64_t{wireBytes_} + pending;
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    const auto pauses = plan ? plan->waitUs : 0u;
#else
    (void)plan;
    constexpr unsigned pauses = 0;
#endif
    constexpr auto maxBytes = (std::numeric_limits<std::uint32_t>::max)();
    if (total > maxBytes || pending > maxBytes - d.sent ||
        deadline_ - previous_.nowUs <= wireUs(pending) + reservedHoldUs_ + pauses ||
        deadline_ - start_ <= wireUs(total) + reservedHoldUs_ + pauses + elapsedHoldUs_) {
        shortOfTime_ = true;
        return fail(OperationCode::Deadline);
    }

    const auto admittedUs = previous_.nowUs;
    ++d.attempts;
    auto status = OperationCode::Success;
    const auto op =
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI && \
    defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
        plan && plan->wait != DirectWait::Continuous ? exchangeSegments(*plan,pending,tx,rx,status) :
#endif
        port_.exchange(port_.context, tx, rx, size, deadline_);
    recordTransfer(d, op, size);
    const auto completion = checkpoint(d.attempt);
    if (op.nativeError || d.attempt.clockConflict) d.code = OperationCode::TransferError;
    else if (status != OperationCode::Success) d.code = status;
    else if (d.attempt.lengthMismatch) d.code = OperationCode::LengthMismatch;
    else if (op.cleanupError) d.code = OperationCode::CleanupError;
    else d.code = completion;
    if (d.code != OperationCode::Success) {
        d.open.writePossiblyCommitted = write && d.attempt.deviceEffectPossible;
        return fail(d.code);
    }

    wireBytes_ += static_cast<std::uint32_t>(size);
    elapsedHoldUs_ += pauses;
    SystemReply reply{d};
    reply.admittedUs = admittedUs;
    if (beckhoff(profile_.pdi)) return reply;
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    // Section 9.2.7 only offers early output with a serial address.
    if (profile_.lanes != LaneFormat::Serial && instruction(profile_.lanes).address != 1)
        return reply;
#endif
    if (sample_) {
        // Section 9.2.7. These observations precede the register payload.
        reply.addressSample = static_cast<std::uint16_t>(rx[1] | (std::uint16_t{rx[2]} << 8));
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
        if (tx[0] == 0x3B || tx[0] == 0x6B) reply.dummySample = rx[(tx[3] & 0x80) ? 5 : 4];
#endif
        if (tx[0] == 0x0B) reply.dummySample = rx[(tx[3] & 0x80) ? 5 : 4];
        if (tx[0] == 0x03 && configured_) reply.dummySample = rx[3];
    }
    return reply;
}

} // namespace detail
} // namespace lan925x
