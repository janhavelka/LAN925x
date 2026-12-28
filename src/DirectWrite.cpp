#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "ControllerSession.h"

#include <algorithm>

namespace lan925x {
namespace detail {

// DS00003421B pp. 166, 171-175 and DS00003422B pp. 187, 192-196.
// No credit for the adapter's CS hold or inactive time. Wait under the
// same ownership even when the next command addresses a system register.
OperationCode SpiSystem::waitDirect(AttemptResult& attempt) noexcept {
    const auto retired = previous_.nowUs;
    for (unsigned sample = 0; sample < 64; ++sample) {
        const auto code = checkpoint(attempt);
        if (code != OperationCode::Success) return code;
        if (previous_.nowUs - retired >= directHoldUs) return OperationCode::Success;
    }
    return OperationCode::NotReady;
}

SystemReply SpiSystem::transferDirect(std::size_t address, std::size_t length,
                                      const std::uint8_t* source, std::uint8_t* destination) noexcept {
    if (failed_) return {progress_};
    progress_.attempt = {};
    progress_.space = RegisterPath::Invalid;
    progress_.offset = 0;
    if (bool(source) == bool(destination)) return fail(OperationCode::InvalidRequest);
    const auto plan = planDirect(profile_, directRequest(address, length, source != nullptr), port_.maxBytes);
    if (plan.status == DirectStatus::FrameTooLarge) return fail(OperationCode::FrameTooLarge);
    if (!plan.ready()) return fail(OperationCode::InvalidRequest);
    if (!port_.observe || !port_.exchange) return fail(OperationCode::InvalidPort);

    // Short frames share the original 135 slots. Chunking accounts for all gaps.
    std::array<std::uint8_t, 4 + 1 + 3 + 127> localTx, localRx{};
    auto* tx = localTx.data();
    auto* rx = localRx.data();
    auto capacity = localTx.size();
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (length > 127 || plan.wireBytes > localTx.size()) {
        // planDirect checked both capacity limits. Never expose a failed
        // read or destroy an overlapping source while clearing dummy clocks.
        if (!profile_.longFrames || !validDirectBuffers(*profile_.longFrames,
                source ? source : destination, length)) return fail(OperationCode::InvalidRequest);
        tx = profile_.longFrames->tx;
        rx = profile_.longFrames->rx;
        capacity = profile_.longFrames->capacity;
    }
#endif
    if (plan.wireBytes > capacity) return fail(OperationCode::InvalidRequest);
    std::fill_n(tx, plan.wireBytes, std::uint8_t{});
    std::copy_n(plan.header.begin(), plan.headerBytes, tx);
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (plan.lengthHigh) tx[plan.headerBytes] = plan.lengthHigh;
#endif
    auto first = plan.headerBytes + plan.dummyBytes + plan.padBytes;
    DirectDummies counts{};
#if defined(LAN925X_ENABLE_DIRECT_RATES) && LAN925X_ENABLE_DIRECT_RATES
    if (plan.lengthHigh) ++first;
    counts = plan.counts;
#endif
    // The automatic FASTREAD triple has no gaps within a word, including
    // leading pads. For both directions use the actual preceding lane.
    const auto move = [&](bool write) {
        std::size_t pos = first;
        for (std::size_t i = 0; i < length; ++i) {
            if (write) tx[pos] = source[i];
            else destination[i] = rx[pos];
            pos += 1u + (((address+i) & 3) == 3 ? counts.betweenDwords : counts.withinDword);
        }
    };
    if (source) move(true);
    auto reply = runFrame(RegisterPath::EscDirect, static_cast<std::uint16_t>(address),
                          tx, rx, plan.wireBytes, source != nullptr, 0, 0, &plan);
    auto& d = reply.detail;
    if (d.code != OperationCode::Success) return reply;
    if (source) {
        d.code = waitDirect(d.attempt);
        d.attempt.deadlineAfterReturn = d.attempt.deadlineReached;
        if (d.code != OperationCode::Success) d.open.writePossiblyCommitted = true;
        else elapsedHoldUs_ += directHoldUs;
    } else {
        move(false);
    }
    return reply;
}

} // namespace detail
} // namespace lan925x
#endif

#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
#include "ControllerSession.h"

namespace lan925x {
detail::CoreReply Controller::Session::writeDirect() noexcept {
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (system_.parallelDirect()) {
        if (!grouped_ && key_ == Key::None) system_.reserve(0, 0);
        return publishCore(system_.transferParallelCore(field_.address, field_.width, field_.data),
                           OperationPhase::DirectWrite, false);
    }
#endif
#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI)
    std::uint8_t bytes[4]{};
    for (unsigned i = 0; i < field_.width; ++i)
        bytes[i] = static_cast<std::uint8_t>(*field_.data >> (8 * i));
#endif
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (detail::beckhoff(owner_.profile_.pdi)) {
        if (!grouped_ && key_ == Key::None) system_.reserve(0, 0);
        return publishCore(system_.transferBeckhoff(field_.address, field_.width, bytes, nullptr),
                           OperationPhase::DirectWrite, false);
    }
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    if (!grouped_ && key_ == Key::None) system_.reserve(0, 0, detail::directHoldUs);
    return publishCore(system_.transferDirect(field_.address, field_.width, bytes, nullptr),
                       OperationPhase::DirectWrite, false);
#else
    return publishCore({OperationResult{OperationCode::InvalidRequest}},
                       OperationPhase::DirectWrite, false);
#endif
}

} // namespace lan925x
#endif
