#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS

#include "PramEngine.h"

namespace lan925x {
namespace detail {

bool SpiSystem::supportsParallelCore(std::size_t address, std::size_t length) const noexcept {
    return static_cast<const ParallelBinding*>(port_.context)->supportsCore(address, length);
}

unsigned SpiSystem::parallelCoreCycles(std::size_t address, std::size_t length) const noexcept {
    if (!length) return 0;
    const auto& p = static_cast<const ParallelBinding*>(port_.context)->profile_;
    const unsigned bytes = p.dataBits / 8;
    const auto units = (length + (address & (bytes - 1)) + bytes - 1) / bytes;
    return static_cast<unsigned>(units) * (1 + (p.addressing == ParallelAddressing::Indexed ? 4 / bytes : 0));
}

SystemReply SpiSystem::transferParallelCore(std::size_t address, std::size_t width,
                                          std::optional<std::uint32_t> data) noexcept {
    if (failed_) return {progress_};
    auto& d = progress_;
    d.attempt = {};
    d.space = RegisterPath::Invalid;
    d.offset = 0;
    if (!parallelDirect() || !width || width > 4 || address >= 0x3000 || width > 0x3000 - address ||
        !supportsParallelCore(address, width)) return fail(OperationCode::InvalidRequest);
    d.space = RegisterPath::EscDirect;
    d.offset = static_cast<std::uint16_t>(address);
    const auto& p = static_cast<const ParallelBinding*>(port_.context)->profile_;
    // Either byte of AL Control releases its mailbox, 53/54 pp. 308/329. A
    // second cycle could take the next request. The high byte is reserved.
    if (address == 0x120 && p.dataBits == 8 && !data) width = 1;
    const auto code = admitParallel(parallelCoreCycles(address, width));
    if (code != OperationCode::Success) return fail(code);
    std::uint32_t result{};
    for (unsigned offset = 0; offset < width;) {
        const auto location = address + offset;
        const unsigned bytes = p.dataBits == 16 && !(location & 1u) && width - offset >= 2 ? 2 : 1;
        const auto mask = bytes == 2 ? 0xFFFFu : 0xFFu;
        ParallelAccess access{ParallelTarget::CoreUnit,
                              data ? ParallelDirection::Write : ParallelDirection::Read,
                              static_cast<std::uint16_t>(location)};
        access.pair = p.addressing == ParallelAddressing::Indexed ? 1 : 0;
        access.coreBytes = static_cast<std::uint8_t>(bytes);
        access.value = (data.value_or(0) >> (8 * offset)) & mask;
        auto plan = parallelPlan(access);
        if (data && plan.count && offset + bytes == width) {
            // Confirm the posted tail inside the bounded release callback
            // before publishing a completed register or buffer handoff.
            auto& gap = plan.cycles[plan.count - 1].timing.recoveryNs;
            const std::uint16_t completion = p.dataBits == 16 ? 280 : 200;
            if (!p.nonPostedWrite && gap < completion) gap = completion;
        }
        std::uint32_t unit{};
        if (!runParallel(plan, unit)) return fail(d.code);
        result |= (unit & mask) << (8 * offset);
        offset += bytes;
    }
    SystemReply reply{d};
    if (!data) reply.value = result;
    return reply;
}

} // namespace detail

detail::PramReply Controller::PramEngine::moveParallel() noexcept {
    auto& r = result_;
    auto& system = session_.system_;
    const auto& p = session_.owner_.parallelBinding()->profile_;
    const auto address = r.address + r.hostBytes;
    const auto remaining = r.length - r.hostBytes;
    const unsigned bytes = p.dataBits == 16 && !(address & 1u) && remaining >= 2 ? 2 : 1;
    system.reserve(0, 0, 0, static_cast<detail::WireCount>(
        system.parallelCoreCycles(address + bytes, remaining - bytes)));
    std::optional<std::uint32_t> data;
    if (write_) {
        data = storage_.source[r.hostBytes];
        if (bytes == 2) *data |= std::uint32_t{storage_.source[r.hostBytes + 1]} << 8;
    }
    const auto reply = system.transferParallelCore(address, bytes, data);
    r.detail = reply.detail;
    if (r.detail.code == OperationCode::Success && reply.value)
        for (unsigned i = 0; i < bytes; ++i)
            storage_.destination[r.hostBytes + i] = static_cast<std::uint8_t>(*reply.value >> (8 * i));
    return publishDirectUnit(bytes);
}

} // namespace lan925x
#endif
