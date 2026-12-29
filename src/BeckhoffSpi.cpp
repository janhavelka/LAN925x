#if defined(LAN925X_ENABLE_BECKHOFF_SPI) && LAN925X_ENABLE_BECKHOFF_SPI

#include "PramEngine.h"

#include <algorithm>
#include <array>

namespace lan925x {
namespace {
constexpr std::size_t maxPayload = 127;

std::size_t chunk(std::size_t capacity, std::size_t address, std::size_t left, bool write) noexcept {
    const auto overhead = detail::beckhoffFrameBytes(address, 0, write);
    if (capacity <= overhead) return 0;
    const auto end = address < 0x2000 ? 0x2000u : 0x3000u;
    return (std::min)({left, capacity - overhead, std::size_t{end - address}, maxPayload});
}

std::uint32_t word(const std::uint8_t* bytes, std::size_t size) noexcept {
    std::uint32_t value{};
    for (unsigned i = 0; i < size; ++i) value |= std::uint32_t{bytes[i]} << (8 * i);
    return value;
}
} // namespace

namespace detail {
WireCount planBeckhoffSpan(std::size_t capacity, std::size_t address, std::size_t length, bool write) noexcept {
    if (address < 0x1000 || address >= 0x3000 || length > 0x3000 - address) return 0;
    WireCount total{};
    while (length) {
        const auto n = chunk(capacity, address, length, write);
        if (!n) return 0;
        // An 8 KiB span has at most five slots per payload byte.
        total += static_cast<WireCount>(beckhoffFrameBytes(address, n, write));
        address += n;
        length -= n;
    }
    return total;
}

SystemReply SpiSystem::exchangeBeckhoff(std::uint16_t address, std::size_t length,
                                        const std::uint8_t* source, std::uint8_t* destination,
                                        RegisterPath space, std::uint16_t reads,
                                        std::uint16_t writes) noexcept {
    if (failed_) return {progress_};
    progress_.attempt = {};
    progress_.space = RegisterPath::Invalid;
    progress_.offset = 0;
    if (!beckhoff(profile_.pdi) || !hostReadBytes(profile_) || !length || length > maxPayload ||
        bool(source) == bool(destination)) return fail(OperationCode::InvalidRequest);
    if (!port_.observe || !port_.exchange || !beckhoffPortMatches(profile_, port_))
        return fail(OperationCode::InvalidPort);
    const auto size = beckhoffFrameBytes(address, length, source != nullptr);
    const auto layout = hostLayout(profile_, false);
    if (size > port_.maxBytes || (reads && layout.read > port_.maxBytes) ||
        (writes && layout.write > port_.maxBytes)) return fail(OperationCode::FrameTooLarge);

    // ET1100 v2.1, section III, chapter 6.3, from prompt 61's transcription. The
    // Microchip data sheets establish the map and settings independently.
    const bool extended = address >= 0x2000;
    const unsigned command = source ? 4u : 3u;
    std::array<std::uint8_t, maxPayload + 4> tx{}, rx{};
    tx[0] = static_cast<std::uint8_t>((address & 0x1FFFu) >> 5);
    tx[1] = static_cast<std::uint8_t>(((address & 0x1Fu) << 3) | (extended ? 6u : command));
    if (extended) tx[2] = static_cast<std::uint8_t>(((address >> 13) << 5) | (command << 2));
    const std::size_t addressBytes = extended ? 3 : 2;
    const auto first = size - length;
    if (source) std::copy_n(source, length, tx.data() + first);
    else {
        tx[addressBytes] = 0xFF; // Whole wait byte before reading SDO data.
        tx[size - 1] = 0xFF;    // Terminate prefetch on the last data byte.
    }
    auto reply = runFrame(space, address, tx.data(), rx.data(), size, source != nullptr, reads, writes);
    if (reply.detail.code == OperationCode::Success) {
        reply.beckhoffEvents = BeckhoffEventSample{word(rx.data(), addressBytes),
                                                  static_cast<std::uint8_t>(addressBytes)};
        if (destination) std::copy_n(rx.data() + first, length, destination);
    }
    return reply;
}

SystemReply SpiSystem::transferBeckhoff(std::size_t address, std::size_t length,
                                        const std::uint8_t* source, std::uint8_t* destination) noexcept {
    const auto end = address < 0x2000 ? 0x2000u : 0x3000u;
    if (address >= end || length > end - address) return fail(OperationCode::InvalidRequest);
    return exchangeBeckhoff(static_cast<std::uint16_t>(address), length, source, destination,
                             RegisterPath::EscDirect);
}

SystemReply SpiSystem::systemBeckhoff(SystemRegister reg, const RegisterInfo& info,
                                      std::optional<std::uint32_t> data, std::uint16_t reads,
                                      std::uint16_t writes) noexcept {
    std::uint8_t bytes[4]{};
    if (!data && reg == SystemRegister::ByteTest && verifyBeckhoffPdi_) {
        // Check the declared PDI with a read-only core byte before probing
        // the upper system map. No other transport is tried on mismatch.
        if (reads == UINT16_MAX) return fail(OperationCode::InvalidRequest);
        auto check = exchangeBeckhoff(0x140, 1, nullptr, bytes, RegisterPath::EscDirect,
                                      static_cast<std::uint16_t>(reads + 1), writes);
        if (check.detail.code != OperationCode::Success) return check;
        if (bytes[0] != 0x05) return fail(OperationCode::ConfigurationMismatch);
        verifyBeckhoffPdi_ = false;
        // Yield without consuming a BYTE_TEST poll. A nonblocking startup
        // may perform only one read in this call.
        check.detail.code = OperationCode::Pending;
        return check;
    }
    if (data)
        for (unsigned i = 0; i < 4; ++i) bytes[i] = static_cast<std::uint8_t>(*data >> (8 * i));
    auto reply = exchangeBeckhoff(info.address, 4, data ? bytes : nullptr, data ? nullptr : bytes,
                                  RegisterPath::System, reads, writes);
    if (!data && reply.detail.code == OperationCode::Success) reply.value = word(bytes, 4);
    return reply;
}
} // namespace detail

detail::PramReply Controller::PramEngine::moveBeckhoff() noexcept {
    auto& r = result_;
    auto& system = session_.system_;
    const auto address = r.address + r.hostBytes;
    const auto left = r.length - r.hostBytes;
    const auto n = chunk(session_.owner_.port_.maxBytes, address, left, write_);
    beckhoffReserved_ -= static_cast<detail::WireCount>(detail::beckhoffFrameBytes(address, n, write_));
    system.reserve(0, 0, 0, beckhoffReserved_);
    const auto reply = system.transferBeckhoff(address, n, write_ ? storage_.source + r.hostBytes : nullptr,
                                               write_ ? nullptr : storage_.destination + r.hostBytes);
    r.detail = reply.detail;
    r.beckhoffEvents = reply.beckhoffEvents;
    return publishDirectUnit(n);
}
} // namespace lan925x
#endif
