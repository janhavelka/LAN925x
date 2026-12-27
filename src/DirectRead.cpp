#if defined(LAN925X_ENABLE_DIRECT_SPI) && LAN925X_ENABLE_DIRECT_SPI
#include "SystemAccess.h"

namespace lan925x::detail {

SystemReply SpiSystem::readDirect(std::uint32_t address, std::uint32_t width) noexcept {
    if (failed_) return {progress_};
    progress_.attempt = {};
    progress_.space = RegisterPath::Invalid;
    progress_.offset = 0;
    // One naturally aligned register, never a process RAM transfer.
    if ((width != 1 && width != 2 && width != 4) || address > 0x1000u - width || address % width)
        return fail(OperationCode::InvalidRequest);
    std::uint8_t bytes[4]{};
    auto reply = transferDirect(address, width, nullptr, bytes);
    if (reply.detail.code == OperationCode::Success) {
        std::uint32_t value{};
        for (unsigned i = 0; i < width; ++i)
            value |= std::uint32_t{bytes[i]} << (8 * i);
        reply.value = value;
    }
    return reply;
}

} // namespace lan925x::detail
#endif
