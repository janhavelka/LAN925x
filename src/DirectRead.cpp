#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "SystemAccess.h"
#include "LAN925x/DirectPlan.h"

#include <algorithm>

namespace lan925x::detail {

SystemReply SpiSystem::readDirect(std::uint32_t address, std::uint32_t width) noexcept {
    if (failed_) return {progress_};
    progress_.attempt = {};
    progress_.space = RegisterPath::Invalid;
    progress_.offset = 0;
    // One naturally aligned register, never a process RAM transfer.
    if ((width != 1 && width != 2 && width != 4) || address > 0x1000u - width || address % width)
        return fail(OperationCode::InvalidRequest);
    const auto plan = planDirect(profile_, {DirectCommand::FastRead, address, width}, port_.maxBytes);
    if (plan.status == DirectStatus::FrameTooLarge) return fail(OperationCode::FrameTooLarge);
    if (!plan.ready()) return fail(OperationCode::InvalidRequest);
    if (!port_.observe || !port_.exchange) return fail(OperationCode::InvalidPort);

    // One reset dummy, then at most four lanes including leading pads.
    std::array<std::uint8_t, 9> tx{}, rx{};
    if (plan.wireBytes > tx.size()) return fail(OperationCode::InvalidRequest);
    std::copy_n(plan.header.begin(), plan.headerBytes, tx.begin());
    auto reply = runFrame(RegisterPath::EscDirect, static_cast<std::uint16_t>(address),
                          tx.data(), rx.data(), plan.wireBytes, false);
    if (reply.detail.code == OperationCode::Success) {
        const auto first = plan.headerBytes + plan.dummyBytes + plan.padBytes;
        std::uint32_t value{};
        for (unsigned i = 0; i < width; ++i)
            value |= std::uint32_t{rx[first + i]} << (8 * i);
        reply.value = value;
    }
    return reply;
}

} // namespace lan925x::detail
#endif
