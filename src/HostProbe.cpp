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
    const auto size = hostReadBytes(profile);
    if (!size || !pollsPerPhase) return result;
    if (!port.observe || !port.exchange) {
        result.status = ProbeStatus::InvalidPort;
        return result;
    }
    if (port.maxBytes < size) {
        result.status = ProbeStatus::FrameTooLarge;
        return result;
    }

    const auto wireUs = [&](std::int64_t commands) {
        return (commands * static_cast<std::int64_t>(size) * 8'000'000 + profile.clockHz - 1)
               / profile.clockHz;
    };
    auto previous = port.observe(port.context);
    const auto start = previous.nowUs;
    auto timely = [&]() {
        const auto now = port.observe(port.context);
        if (now.generation != previous.generation) result.status = ProbeStatus::Invalidated;
        else if (previous.nowUs < 0 || now.nowUs < previous.nowUs) result.status = ProbeStatus::ClockError;
        else if (now.nowUs >= deadlineUs) result.status = ProbeStatus::Deadline;
        else {
            previous = now;
            return true;
        }
        return false;
    };

    std::int64_t remaining = 3;
    for (const auto reg : {SystemRegister::ByteTest, SystemRegister::HwCfg, SystemRegister::IdRev}) {
        result.phase = reg;
        const auto info = registerInfo(profile.device, profile.pdi, reg);
        if (!info || info->widthBytes != 4) {
            result.status = ProbeStatus::InvalidProfile;
            return result;
        }
        result.address = info->address;
        const auto tx = readFrame(profile.device, result.address, size);
        for (std::uint16_t left = pollsPerPhase; left; --left) {
            result.value.reset();
            result.lastTransfer = {};
            if (!timely()) return result;
            // Reserve every mandatory later read as well. Even a stalled
            // clock cannot make extra polls physically free.
            if (deadlineUs - previous.nowUs <= wireUs(remaining) ||
                deadlineUs - start <= wireUs(result.attempts + remaining)) {
                result.status = ProbeStatus::Deadline;
                return result;
            }

            Frame rx{};
            ++result.attempts;
            result.lastTransfer = port.exchange(port.context, tx.data(), rx.data(), size, deadlineUs);
            const auto& op = result.lastTransfer;
            if (!timely()) return result;
            if (op.nativeError || op.cleanupError || op.sent != size || op.received != size) {
                result.status = op.nativeError ? ProbeStatus::TransferError
                              : op.cleanupError ? ProbeStatus::CleanupError
                                                : ProbeStatus::LengthMismatch;
                return result;
            }

            const auto word = payload(rx.data() + size - 4);
            result.value = word;
            if (reg == SystemRegister::ByteTest) {
                // Initialization can ignore the first CS session. Re-poll this address only.
                if (word == 0x87654321) break;
                result.status = ProbeStatus::ByteOrder;
            } else if (word == 0xFFFFFFFF) {
                result.status = ProbeStatus::FloatingBus;
                return result;
            } else if (reg == SystemRegister::HwCfg) {
                if (word & (std::uint32_t{1} << 27)) break;
                result.status = ProbeStatus::NotReady;
            } else {
                if ((word >> 16) != chipId(profile.device)) result.status = ProbeStatus::WrongDevice;
                else if ((word & 0xFFFF) != *profile.revision) result.status = ProbeStatus::WrongRevision;
                else result.status = ProbeStatus::HostMatched;
                return result;
            }
            if (left == 1) return result;
        }
        --remaining;
    }
    return result;
}

} // namespace lan925x
