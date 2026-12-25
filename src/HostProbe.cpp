#include "LAN925x/HostProbe.h"

#include "SystemAccess.h"

#include <initializer_list>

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
    ProbeResult result{};
    auto& d = result.detail;
    d.operation = Operation::HostProbe;
    if (!pollsPerPhase) return result;

    std::uint16_t followingReads = 2;
    struct Step { SystemRegister reg; OperationPhase phase; };
    for (const auto step : {Step{SystemRegister::ByteTest, OperationPhase::ByteTest},
                            Step{SystemRegister::HwCfg, OperationPhase::HwCfg},
                            Step{SystemRegister::IdRev, OperationPhase::IdRev}}) {
        result.phase = step.reg;
        for (std::uint16_t left = pollsPerPhase; left; --left) {
            const auto reply = system.read(step.reg, 0, followingReads);
            d = reply.detail;
            d.operation = Operation::HostProbe;
            if (d.space == RegisterPath::System) d.phase = step.phase;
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
            if (step.reg == SystemRegister::ByteTest) {
                // Initialization can ignore the first CS session. Re-poll this address only.
                if (word == 0x87654321) break;
                result.status = ProbeStatus::ByteOrder;
                d.code = OperationCode::ByteOrder;
            } else if (word == 0xFFFFFFFF) {
                result.status = ProbeStatus::FloatingBus;
                d.code = OperationCode::FloatingBus;
                return result;
            } else if (step.reg == SystemRegister::HwCfg) {
                if (word & (std::uint32_t{1} << 27)) break;
                result.status = ProbeStatus::NotReady;
                d.code = OperationCode::NotReady;
            } else {
                if ((word >> 16) != chipId(profile.device)) {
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
            if (left == 1) return result;
        }
        --followingReads;
    }
    return result;
}

} // namespace lan925x
