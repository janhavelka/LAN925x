#include "LAN925x/HostProbe.h"

#include "SystemAccess.h"

namespace lan925x {
namespace {

// Host ID_REV, DS00001909A p. 302, DS00003421B p. 376, DS00003422B p. 398.
std::uint16_t chipId(Device device) noexcept {
    switch (device) {
    case Device::Lan9252: return 0x9252;
    case Device::Lan9253: return 0x9253;
    case Device::Lan9254: return 0x9254;
    default: return 0;
    }
}

} // namespace

// The legacy status prioritizes observations after release over callback
// failures, and cleanup over a short transfer (see docs/host-probe.md).
ProbeStatus detail::probeFailure(const OperationResult& d) noexcept {
    if (d.attempt.generationChanged) return ProbeStatus::Invalidated;
    if (d.attempt.invalidTime) return ProbeStatus::ClockError;
    if (d.attempt.deadlineReached) return ProbeStatus::Deadline;
    switch (d.code) {
    case OperationCode::InvalidPort: return ProbeStatus::InvalidPort;
    case OperationCode::FrameTooLarge: return ProbeStatus::FrameTooLarge;
    case OperationCode::Deadline: return ProbeStatus::Deadline;
    case OperationCode::TransferError: return ProbeStatus::TransferError;
    case OperationCode::CleanupError: return ProbeStatus::CleanupError;
    case OperationCode::LengthMismatch:
        return d.cleanupError ? ProbeStatus::CleanupError : ProbeStatus::LengthMismatch;
    default: return ProbeStatus::InvalidProfile;
    }
}

ProbeResult probeHost(SpiProfile profile, SpiPort port, std::int64_t deadlineUs,
                      std::uint16_t pollsPerPhase) noexcept {
    detail::SpiSystem system(profile, port, deadlineUs);
    return detail::identifyHost(profile, system, pollsPerPhase);
}

ProbeResult detail::identifyHost(const SpiProfile& profile, SystemAccess& system,
                                 std::uint16_t pollsPerPhase) noexcept {
    Discovery discovery;
    ProbeResult result;
    do {
        result = discovery.advance(profile, system, pollsPerPhase);
    } while (result.detail.code == OperationCode::Pending);
    return result;
}

ProbeResult detail::Discovery::advance(const SpiProfile& profile, SystemAccess& system,
                                       std::uint16_t pollsPerPhase) noexcept {
    ProbeResult result{};
    auto& d = result.detail;
    d.operation = Operation::HostProbe;
    if (!pollsPerPhase) return result;

    const bool byteTest = next == SystemRegister::ByteTest;
    const bool ready = next == SystemRegister::HwCfg;
    result.phase = next;
    const auto reply = system.read(next, 0, byteTest ? 2 : ready ? 1 : 0);
    d = reply.detail;
    d.operation = Operation::HostProbe;
    if (d.space == RegisterPath::System)
        d.phase = byteTest ? OperationPhase::ByteTest : ready ? OperationPhase::HwCfg : OperationPhase::IdRev;
    result.address = static_cast<std::uint16_t>(d.offset);
    result.attempts = d.attempts;
    result.lastTransfer = {d.attempt.sent, d.attempt.received, d.nativeError,
                           d.cleanupError, d.attempt.clocks};
    result.value = reply.value;
    if (!reply.value) {
        result.status = probeFailure(d);
        return result;
    }

    const auto word = *reply.value;
    if (!byteTest && word == 0xFFFFFFFF) {
        result.status = ProbeStatus::FloatingBus;
        d.code = OperationCode::FloatingBus;
    } else if (byteTest || ready) {
        // Initialization can ignore the first CS. Poll only the current address.
        if (byteTest ? word == 0x87654321 : (word & (std::uint32_t{1} << 27)) != 0) {
            next = byteTest ? SystemRegister::HwCfg : SystemRegister::IdRev;
            polls = 0;
        } else if (++polls == pollsPerPhase) {
            result.status = byteTest ? ProbeStatus::ByteOrder : ProbeStatus::NotReady;
            d.code = byteTest ? OperationCode::ByteOrder : OperationCode::NotReady;
            return result;
        }
        d.code = OperationCode::Pending;
    } else if ((word >> 16) != chipId(profile.device)) {
        result.status = ProbeStatus::WrongDevice;
        d.code = OperationCode::WrongDevice;
    } else if ((word & 0xFFFF) != *profile.revision) {
        result.status = ProbeStatus::WrongRevision;
        d.code = OperationCode::WrongRevision;
    } else {
        result.status = ProbeStatus::HostMatched;
    }
    return result;
}

} // namespace lan925x
