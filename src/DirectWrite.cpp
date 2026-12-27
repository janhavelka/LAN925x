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

    // One-byte length, one dummy and at most three leading pads on FASTREAD.
    std::array<std::uint8_t, 4 + 1 + 3 + 127> tx{}, rx{};
    if (plan.wireBytes > tx.size()) return fail(OperationCode::InvalidRequest);
    std::copy_n(plan.header.begin(), plan.headerBytes, tx.begin());
    const auto first = plan.headerBytes + plan.dummyBytes + plan.padBytes;
    if (source) std::copy_n(source, length, tx.data() + first);
    auto reply = runFrame(RegisterPath::EscDirect, static_cast<std::uint16_t>(address),
                          tx.data(), rx.data(), plan.wireBytes, source != nullptr);
    auto& d = reply.detail;
    if (d.code != OperationCode::Success) return reply;
    if (source) {
        d.code = waitDirect(d.attempt);
        d.attempt.deadlineAfterReturn = d.attempt.deadlineReached;
        if (d.code != OperationCode::Success) d.open.writePossiblyCommitted = true;
        else elapsedHoldUs_ += directHoldUs;
    } else {
        std::copy_n(rx.data() + first, length, destination);
    }
    return reply;
}

} // namespace detail

detail::CoreReply Controller::Session::writeDirect() noexcept {
    std::uint8_t bytes[4]{};
    for (unsigned i = 0; i < field_.width; ++i)
        bytes[i] = static_cast<std::uint8_t>(*field_.data >> (8 * i));
    if (!grouped_ && key_ == Key::None) system_.reserve(0, 0, detail::directHoldUs);
    return publishCore(system_.transferDirect(field_.address, field_.width, bytes, nullptr),
                       OperationPhase::DirectWrite, false);
}

} // namespace lan925x
#endif
