#pragma once

#include <LAN925x/LAN925x.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace example {

// Application-owned, single-threaded simulation. Each generation identifies
// one complete acquisition and increases within one session. Start a new
// session with an empty active image before wrap or after reset.
struct Measurement {
    std::array<std::uint8_t, 112> bytes{};
    std::uint32_t generation = 0; // Zero means unavailable.
};

// The producer exposes its current generation and a bounded synchronous read.
// The owner serializes publication. Readers never see a partially filled image.
template<class Source>
bool prepareInput(lan925x::Device device, Source& source, std::size_t maxBytes,
                  Measurement& active) {
    lan925x::RamRequest request{128, 128, 16, 0, 0};
    if (maxBytes == 0 || !lan925x::processImageBytes(8, 4, 3, 16, request.inputBytes) ||
        request.inputBytes != active.bytes.size() || !lan925x::ramBudget(device, request).fits()) {
        return false;
    }

    Measurement next{};
    next.generation = source.generation;
    if (next.generation <= active.generation) {
        return false;
    }
    for (std::size_t offset = 0; offset < next.bytes.size();) {
        const auto remaining = next.bytes.size() - offset;
        const auto count = remaining < maxBytes ? remaining : maxBytes;
        if (source.read(offset, next.bytes.data() + offset, count) != count ||
            source.generation != next.generation) {
            return false;
        }
        offset += count;
    }
    active = next;
    return true;
}

// Simulated acquisition source shared by the standalone and ESP-IDF examples.
struct SampleSource {
    std::uint32_t generation = 1;

    std::size_t read(std::size_t offset, std::uint8_t* out, std::size_t count) const {
        for (std::size_t i = 0; i < count; ++i) {
            out[i] = static_cast<std::uint8_t>(offset + i);
        }
        return count;
    }
};

inline bool runExample() {
    // Synthetic revision and board limit. Calculate the wire size without using SPI.
    const lan925x::SpiProfile profile{lan925x::Device::Lan9252, lan925x::SpiPdi::Compatibility,
                                      1, 0, 40'000'000, 40'000'000, true};
    Measurement active{};
    SampleSource source{};
    return lan925x::hostReadBytes(profile) == 8 &&
           prepareInput(profile.device, source, 64, active) &&
           active.generation == 1 && active.bytes.back() == 111;
}

} // namespace example
