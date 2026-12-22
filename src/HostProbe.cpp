#include "LAN925x/HostProbe.h"

#include <array>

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

using Frame = std::array<std::uint8_t, 9>;

// One system DWORD per CS. DS00001909A pp. 102–108, DS00003421B pp. 141–153,
// DS00003422B pp. 162–174. The extra FASTREAD length precedes the dummy byte.
Frame readFrame(Device device, std::uint16_t address, std::size_t size) noexcept {
    Frame tx{};
    tx[0] = size == 7 ? 0x03 : 0x0B;
    tx[1] = static_cast<std::uint8_t>(address >> 8);
    tx[2] = static_cast<std::uint8_t>(address);
    if (device != Device::Lan9252) {
        if (size == 7) tx[6] = 0xFF; // End READ without prefetching another word.
        else tx[3] = 4;
    }
    return tx;
}

std::uint32_t payload(const std::uint8_t* bytes) noexcept {
    return std::uint32_t{bytes[0]} | (std::uint32_t{bytes[1]} << 8) |
           (std::uint32_t{bytes[2]} << 16) | (std::uint32_t{bytes[3]} << 24);
}

// Preserve the callback failure before release and the subsequent observation.
// The legacy status orders coincident faults differently (see docs/host-probe.md).
OperationCode primaryCode(const ProbeResult& result) noexcept {
    const auto& detail = result.detail;
    if (detail.nativeError || detail.attempt.clockConflict) return OperationCode::TransferError;
    if (detail.attempt.lengthMismatch) return OperationCode::LengthMismatch;
    if (detail.cleanupError) return OperationCode::CleanupError;
    switch (result.status) {
    case ProbeStatus::InvalidProfile: return OperationCode::InvalidRequest;
    case ProbeStatus::InvalidPort: return OperationCode::InvalidPort;
    case ProbeStatus::FrameTooLarge: return OperationCode::FrameTooLarge;
    case ProbeStatus::ClockError: return OperationCode::ClockError;
    case ProbeStatus::Deadline: return OperationCode::Deadline;
    case ProbeStatus::Invalidated: return OperationCode::Invalidated;
    case ProbeStatus::TransferError: return OperationCode::TransferError;
    case ProbeStatus::CleanupError: return OperationCode::CleanupError;
    case ProbeStatus::LengthMismatch: return OperationCode::LengthMismatch;
    case ProbeStatus::ByteOrder: return OperationCode::ByteOrder;
    case ProbeStatus::NotReady: return OperationCode::NotReady;
    case ProbeStatus::FloatingBus: return OperationCode::FloatingBus;
    case ProbeStatus::WrongDevice: return OperationCode::WrongDevice;
    case ProbeStatus::WrongRevision: return OperationCode::WrongRevision;
    case ProbeStatus::HostMatched: return OperationCode::Success;
    }
    return OperationCode::InvalidRequest;
}

void recordTransfer(OperationResult& detail, const SpiTransfer& transfer, std::size_t size) noexcept {
    auto& attempt = detail.attempt;
    attempt.requested = size;
    attempt.sent = transfer.sent;
    attempt.received = transfer.received;
    attempt.clocks = transfer.clocks;
    attempt.lengthMismatch = transfer.sent != size || transfer.received != size;
    attempt.clockConflict = transfer.clocks == ClockActivity::NotStarted &&
                            (transfer.sent != 0 || transfer.received != 0);
    // Even a read can wake the part or change access-error diagnostics.
    attempt.deviceEffectPossible = transfer.clocks != ClockActivity::NotStarted || attempt.clockConflict;
    detail.deviceEffectPossible |= attempt.deviceEffectPossible;
    detail.nativeError = transfer.nativeError;
    detail.cleanupError = transfer.cleanupError;
    detail.open.busNotReleased = transfer.cleanupError != 0;
    // At most (2 * 65535 + 1) frames of 9 bytes. Never add an impossible count.
    if (attempt.clockConflict) return;
    if (transfer.sent <= size) detail.sent += static_cast<std::uint32_t>(transfer.sent);
    if (transfer.received <= size) detail.received += static_cast<std::uint32_t>(transfer.received);
}

} // namespace

std::size_t hostReadBytes(const SpiProfile& p) noexcept {
    if (!p.externalEepromDefaults || !p.revision || *p.revision == 0xFFFF ||
        (p.mode != 0 && p.mode != 3) || !p.clockHz || p.clockHz > p.boardLimitHz ||
        p.clockHz > 80'000'000 || !registerInfo(p.device, p.pdi, SystemRegister::ByteTest)) {
        return 0;
    }
    if (p.clockHz <= 30'000'000) return 7;
    return p.device == Device::Lan9252 ? 8 : 9;
}

ProbeResult probeHost(SpiProfile profile, SpiPort port, std::int64_t deadlineUs,
                      std::uint16_t pollsPerPhase) noexcept {
    ProbeResult result{};
    auto& detail = result.detail;
    detail.operation = Operation::HostProbe;
    const auto finish = [&]() {
        detail.code = primaryCode(result);
        detail.attempts = result.attempts;
        return result;
    };
    const auto size = hostReadBytes(profile);
    if (!size || !pollsPerPhase) return finish();
    if (!port.observe || !port.exchange) {
        result.status = ProbeStatus::InvalidPort;
        return finish();
    }
    if (port.maxBytes < size) {
        result.status = ProbeStatus::FrameTooLarge;
        return finish();
    }

    const auto wireUs = [&](std::int64_t commands) {
        return (commands * static_cast<std::int64_t>(size) * 8'000'000 + profile.clockHz - 1)
               / profile.clockHz;
    };
    auto previous = port.observe(port.context);
    const auto start = previous.nowUs;
    auto timely = [&]() {
        const auto now = port.observe(port.context);
        auto& attempt = detail.attempt;
        attempt.generationChanged = now.generation != previous.generation;
        attempt.invalidTime = previous.nowUs < 0 || now.nowUs < previous.nowUs;
        // A backward second sample cannot erase an expired entry sample.
        attempt.deadlineReached = previous.nowUs >= deadlineUs || now.nowUs >= deadlineUs;
        if (attempt.generationChanged) result.status = ProbeStatus::Invalidated;
        else if (attempt.invalidTime) result.status = ProbeStatus::ClockError;
        else if (attempt.deadlineReached) result.status = ProbeStatus::Deadline;
        else {
            previous = now;
            return true;
        }
        return false;
    };

    std::int64_t remaining = 3;
    struct Step { SystemRegister reg; OperationPhase phase; };
    for (const auto step : {Step{SystemRegister::ByteTest, OperationPhase::ByteTest},
                            Step{SystemRegister::HwCfg, OperationPhase::HwCfg},
                            Step{SystemRegister::IdRev, OperationPhase::IdRev}}) {
        const auto reg = step.reg;
        result.phase = reg;
        detail.phase = step.phase;
        const auto info = registerInfo(profile.device, profile.pdi, reg);
        if (!info || info->widthBytes != 4) {
            result.status = ProbeStatus::InvalidProfile;
            return finish();
        }
        result.address = info->address;
        detail.space = info->path;
        detail.offset = info->address;
        const auto tx = readFrame(profile.device, result.address, size);
        for (std::uint16_t left = pollsPerPhase; left; --left) {
            result.value.reset();
            result.lastTransfer = {};
            detail.attempt = {};
            if (!timely()) return finish();
            // Reserve every mandatory later read as well. Even a stalled
            // clock cannot make extra polls physically free.
            if (deadlineUs - previous.nowUs <= wireUs(remaining) ||
                deadlineUs - start <= wireUs(result.attempts + remaining)) {
                result.status = ProbeStatus::Deadline;
                return finish();
            }

            Frame rx{};
            ++result.attempts;
            result.lastTransfer = port.exchange(port.context, tx.data(), rx.data(), size, deadlineUs);
            const auto& op = result.lastTransfer;
            recordTransfer(detail, op, size);
            if (!timely()) return finish();
            const bool transferFailed = op.nativeError || detail.attempt.clockConflict;
            if (transferFailed || op.cleanupError || detail.attempt.lengthMismatch) {
                result.status = transferFailed ? ProbeStatus::TransferError
                              : op.cleanupError ? ProbeStatus::CleanupError
                                                : ProbeStatus::LengthMismatch;
                return finish();
            }

            const auto word = payload(rx.data() + size - 4);
            result.value = word;
            if (reg == SystemRegister::ByteTest) {
                // Initialization can ignore the first CS session. Re-poll this address only.
                if (word == 0x87654321) break;
                result.status = ProbeStatus::ByteOrder;
            } else if (word == 0xFFFFFFFF) {
                result.status = ProbeStatus::FloatingBus;
                return finish();
            } else if (reg == SystemRegister::HwCfg) {
                if (word & (std::uint32_t{1} << 27)) break;
                result.status = ProbeStatus::NotReady;
            } else {
                if ((word >> 16) != chipId(profile.device)) result.status = ProbeStatus::WrongDevice;
                else if ((word & 0xFFFF) != *profile.revision) result.status = ProbeStatus::WrongRevision;
                else result.status = ProbeStatus::HostMatched;
                return finish();
            }
            if (left == 1) return finish();
        }
        --remaining;
    }
    return finish();
}

} // namespace lan925x
