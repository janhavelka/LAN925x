// Keep this caller buildable with the original discovery API.
#include <LAN925x/HostProbe.h>

namespace {
using namespace lan925x;

static_assert(static_cast<unsigned>(ProbeStatus::InvalidProfile) == 0);
static_assert(static_cast<unsigned>(ProbeStatus::InvalidPort) == 1);
static_assert(static_cast<unsigned>(ProbeStatus::FrameTooLarge) == 2);
static_assert(static_cast<unsigned>(ProbeStatus::ClockError) == 3);
static_assert(static_cast<unsigned>(ProbeStatus::Deadline) == 4);
static_assert(static_cast<unsigned>(ProbeStatus::Invalidated) == 5);
static_assert(static_cast<unsigned>(ProbeStatus::TransferError) == 6);
static_assert(static_cast<unsigned>(ProbeStatus::CleanupError) == 7);
static_assert(static_cast<unsigned>(ProbeStatus::LengthMismatch) == 8);
static_assert(static_cast<unsigned>(ProbeStatus::ByteOrder) == 9);
static_assert(static_cast<unsigned>(ProbeStatus::NotReady) == 10);
static_assert(static_cast<unsigned>(ProbeStatus::FloatingBus) == 11);
static_assert(static_cast<unsigned>(ProbeStatus::WrongDevice) == 12);
static_assert(static_cast<unsigned>(ProbeStatus::WrongRevision) == 13);
static_assert(static_cast<unsigned>(ProbeStatus::HostMatched) == 14);

constexpr std::size_t (*frameBytes)(const SpiProfile&) noexcept = hostReadBytes;
constexpr ProbeResult (*identify)(SpiProfile, SpiPort, std::int64_t, std::uint16_t) noexcept = probeHost;
} // namespace

int main() {
    using namespace lan925x;
    const SpiProfile profile{Device::Lan9252, SpiPdi::Compatibility, 0x1234, 0,
                             40'000'000, 40'000'000, true};
    const SpiPort port{nullptr, 8, [](void*) { return SpiObservation{10, 4}; },
                       [](void*, const std::uint8_t*, std::uint8_t*, std::size_t, std::int64_t) {
                           return SpiTransfer{3, 1, -5, -6};
                       }};
    const auto result = identify(profile, port, 100, 1);
    return frameBytes(profile) == 8 && result.status == ProbeStatus::TransferError &&
           result.attempts == 1 && !result.value && result.lastTransfer.sent == 3 &&
           result.lastTransfer.received == 1 && result.lastTransfer.nativeError == -5 &&
           result.lastTransfer.cleanupError == -6 ? 0 : 1;
}
