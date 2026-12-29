#include "LAN925x/HostProbe.h"

#include "SystemAccess.h"

namespace lan925x {

// Host ID_REV, DS00001909A p. 302, DS00003421B p. 376, DS00003422B p. 398.
std::uint16_t detail::chipId(Device device) noexcept {
    switch (device) {
    case Device::Lan9252: return 0x9252;
    case Device::Lan9253: return 0x9253;
    case Device::Lan9254: return 0x9254;
    default: return 0;
    }
}

OperationCode detail::checkHostSample(const SpiProfile& profile, SystemRegister reg,
                                      std::uint32_t word) noexcept {
    using Code = OperationCode;
    if (reg == SystemRegister::ByteTest)
        return word == 0x87654321 ? Code::Success : Code::ByteOrder;
    if (word == 0xFFFFFFFF) return Code::FloatingBus;
    if (reg == SystemRegister::HwCfg)
        return (word & (std::uint32_t{1} << 27)) ? Code::Success : Code::NotReady;
    if (reg != SystemRegister::IdRev || !profile.revision) return Code::InvalidRequest;
    if ((word >> 16) != chipId(profile.device)) return Code::WrongDevice;
    return (word & 0xFFFF) == *profile.revision ? Code::Success : Code::WrongRevision;
}

// The legacy status prioritizes observations after release over callback
// failures, and cleanup over a short transfer (see docs/host-probe.md).
ProbeStatus detail::probeFailure(const OperationResult& d) noexcept {
    if (d.attempt.generationChanged) return ProbeStatus::Invalidated;
    if (d.attempt.invalidTime) return ProbeStatus::ClockError;
    if (d.attempt.deadlineReached) return ProbeStatus::Deadline;
    switch (d.code) {
    case OperationCode::InvalidPort: return ProbeStatus::InvalidPort;
    case OperationCode::Invalidated: return ProbeStatus::Invalidated;
    case OperationCode::FrameTooLarge: return ProbeStatus::FrameTooLarge;
    case OperationCode::Deadline: return ProbeStatus::Deadline;
    case OperationCode::TransferError: return ProbeStatus::TransferError;
    case OperationCode::CleanupError: return ProbeStatus::CleanupError;
    case OperationCode::LengthMismatch:
        return d.cleanupError ? ProbeStatus::CleanupError : ProbeStatus::LengthMismatch;
    case OperationCode::ByteOrder: return ProbeStatus::ByteOrder;
    case OperationCode::NotReady: return ProbeStatus::NotReady;
    case OperationCode::FloatingBus: return ProbeStatus::FloatingBus;
    case OperationCode::WrongDevice: return ProbeStatus::WrongDevice;
    case OperationCode::WrongRevision: return ProbeStatus::WrongRevision;
    default: return ProbeStatus::InvalidProfile;
    }
}

ProbeResult probeHost(SpiProfile profile, SpiPort port, std::int64_t deadlineUs,
                      std::uint16_t pollsPerPhase) noexcept {
#if defined(LAN925X_ENABLE_MULTI_LANE) && LAN925X_ENABLE_MULTI_LANE
    if (profile.lanes != LaneFormat::Serial) return {};
#endif
    detail::SpiSystem system(profile, port, deadlineUs);
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (detail::beckhoff(profile.pdi)) system.verifyBeckhoffPdi();
#endif
    return detail::Discovery{}.run(profile, system, pollsPerPhase);
}

ProbeResult detail::Discovery::run(const SpiProfile& profile, SystemAccess& system,
                                    std::uint16_t pollsPerPhase) noexcept {
    ProbeResult result;
    do {
        result = advance(profile, system, pollsPerPhase);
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
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (beckhoff(profile.pdi) && d.space == RegisterPath::EscDirect) {
        d.phase = OperationPhase::DirectRead;
        if (d.code == OperationCode::Pending) result.beckhoffEvents = reply.beckhoffEvents;
        else result.status = probeFailure(d);
        return result;
    }
#endif
    bool indexPoll = false;
#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS
    indexPoll = reply.indexPoll;
#endif
    if (!reply.value && !indexPoll) {
        result.status = probeFailure(d);
        return result;
    }

    if (reply.value) d.code = checkHostSample(profile, next, *reply.value);
#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI
    if (d.code == OperationCode::Success) result.beckhoffEvents = reply.beckhoffEvents;
#endif
    if (d.code == OperationCode::Success && (byteTest || ready)) {
        next = byteTest ? SystemRegister::HwCfg : SystemRegister::IdRev;
        polls = 0;
        d.code = OperationCode::Pending;
    } else if ((d.code == OperationCode::ByteOrder || d.code == OperationCode::NotReady) &&
               ++polls < pollsPerPhase) {
        // Initialization can ignore the first CS. Poll only the current address.
        repolled = true;
        d.code = OperationCode::Pending;
    } else if (d.code == OperationCode::Success) {
        result.status = ProbeStatus::HostMatched;
    } else {
        result.status = probeFailure(d);
    }
    return result;
}

} // namespace lan925x
