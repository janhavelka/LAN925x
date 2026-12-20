#include "LAN925x/RamBudget.h"

#include <limits>

namespace lan925x {
namespace {

constexpr auto maxSize = (std::numeric_limits<std::size_t>::max)();

// Check the multiply and add together before computing either result.
bool append(std::size_t& total, std::size_t bytes, std::size_t copies) noexcept {
    if (copies != 0 && bytes > (maxSize - total) / copies) {
        return false;
    }
    total += bytes * copies;
    return true;
}

} // namespace

bool processImageBytes(std::size_t channels, std::size_t samplesPerChannel,
                       std::size_t bytesPerSample, std::size_t overheadBytes,
                       std::size_t& result) noexcept {
    result = 0;
    std::size_t samples = 0;
    if (bytesPerSample != 0 && !append(samples, channels, samplesPerChannel)) {
        return false;
    }
    if (!append(overheadBytes, samples, bytesPerSample)) {
        return false;
    }
    result = overheadBytes;
    return true;
}

RamBudget ramBudget(Device device, const RamRequest& request) noexcept {
    const auto* part = capabilities(device);
    if (!part) {
        return {BudgetStatus::UnknownDevice};
    }

    std::size_t used = request.paddingBytes;
    if (!append(used, request.mailboxOutBytes, 1) ||
        !append(used, request.mailboxInBytes, 1) ||
        !append(used, request.outputBytes, 3) ||
        !append(used, request.inputBytes, 3)) {
        return {BudgetStatus::Overflow};
    }
    const auto managers = static_cast<std::uint8_t>(
        (request.mailboxOutBytes != 0) + (request.mailboxInBytes != 0) +
        (request.outputBytes != 0) + (request.inputBytes != 0));
    if (used > part->processRamBytes || managers > part->syncManagers) {
        return {BudgetStatus::OverCapacity, used, 0, managers};
    }
    return {BudgetStatus::Fits, used, part->processRamBytes - used, managers};
}

} // namespace lan925x
