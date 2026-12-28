#if (defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI) || \
    (defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS)
#include "SystemAccess.h"

namespace lan925x::detail {

SystemReply SpiSystem::readDirect(std::uint32_t address, std::uint32_t width, bool startup) noexcept {
    if (failed_) return {progress_};
    progress_.attempt = {};
    progress_.space = RegisterPath::Invalid;
    progress_.offset = 0;
    // One naturally aligned register, never a process RAM transfer.
    if ((width != 1 && width != 2 && width != 4) || address > 0x1000u - width || address % width)
        return fail(OperationCode::InvalidRequest);
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    if (parallelDirect()) {
        // The recipe's byte fields are in passive identification and
        // configuration words. Read those aligned words on open-BE boards.
        if (startup && !supportsParallelCore(address, width)) {
            auto reply = transferParallelCore(address & ~1u, 2);
            if (reply.value) reply.value = (*reply.value >> (8 * (address & 1u))) & 0xFFu;
            reply.detail.offset = static_cast<std::uint16_t>(address);
            return reply;
        }
        return transferParallelCore(address, width);
    }
#else
    (void)startup;
#endif
#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
    std::uint8_t bytes[4]{};
    auto reply = transferDirect(address, width, nullptr, bytes);
    if (reply.detail.code == OperationCode::Success) {
        std::uint32_t value{};
        for (unsigned i = 0; i < width; ++i)
            value |= std::uint32_t{bytes[i]} << (8 * i);
        reply.value = value;
    }
    return reply;
#else
    return fail(OperationCode::InvalidRequest);
#endif
}

} // namespace lan925x::detail
#endif
