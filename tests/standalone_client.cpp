// An external project can omit the entire ESC binding.
#ifdef WITH_ESC
#include <LAN925x/LAN925x.h>
#include <cstdio>

namespace {
using namespace lan925x;
using C = Controller;

template<class... Work>
constexpr std::size_t largest() {
    std::size_t bytes{};
    ((bytes = bytes < sizeof(Work) ? sizeof(Work) : bytes), ...);
    return bytes;
}

// Host regression limits for one binding plus one live operation.
// These exclude the caller's payloads, result copies and call stack.
constexpr auto workspace = largest<C::Startup, C::Reset, C::FieldRead, C::UserRam, C::AlDl,
    C::Mappings, C::FifoAbort, C::FifoRead, C::FifoWrite, C::BufferTransfer, C::EventRegisters,
    C::EventPass, C::Watchdogs, C::DcRead, C::SyncPulses, C::PinFunctions, C::LatchCapture,
    C::EepromRead, C::Mii, C::PhyPorts, C::Diagnostics, C::SpanAccess>();
static_assert(workspace <= 4096);
#ifdef WITH_OPTIONAL_ESC
constexpr auto optionalWorkspace = largest<C::ClockControls, C::SyncStart, C::EepromMaintenance,
    C::EepromEmulation, C::IrqClockTest, C::Power, C::Wake>();
static_assert(sizeof(C) <= 384 && optionalWorkspace <= 4096);

bool beckhoffRefusal() {
    const SpiProfile profile{Device::Lan9253, SpiPdi::Beckhoff, 0x1234, 1,
                             10'000'000, 10'000'000, true};
    SpiPort port{};
    port.beckhoff = BeckhoffPortSettings{1, false, true, 240};
    const StartupBoard board{0x5678, 0, 1, 0x11};
    C chip(port, profile, board);
    const auto result = chip.startup(2000, {2,1,1});
    return result.detail.code == OperationCode::InvalidPort && !result.detail.attempts;
}
#else
static_assert(sizeof(C) <= 256);
#endif

bool refused(Device part) {
    const SpiProfile profile{part, SpiPdi::Compatibility, 0x1234, 3, 40'000'000, 40'000'000, true};
    const StartupBoard board = part == Device::Lan9252 ? StartupBoard{0x5678,0,1}
                                                       : StartupBoard{0x5678,0,1,0};
    C chip({}, profile, board);
    const auto result = chip.startup(2000, {2,1,1});
    return result.detail.code == OperationCode::InvalidPort && !result.detail.attempts;
}
} // namespace
#endif

int main() {
#ifdef WITH_ESC
    std::printf("Controller %zu B, largest default workspace %zu B\n", sizeof(C), workspace);
#ifdef WITH_OPTIONAL_ESC
    std::printf("Largest optional workspace %zu B\n", optionalWorkspace);
    if (!beckhoffRefusal()) return 1;
#endif
    return refused(Device::Lan9252) && refused(Device::Lan9253) && refused(Device::Lan9254) ? 0 : 1;
#else
    return 0;
#endif
}
