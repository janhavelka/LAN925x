#pragma once
#include <cstdint>
#include <cstring>

inline void esp_fill_random(void* out, std::size_t size) {
    constexpr std::uint64_t boot = 53;
    if (size == sizeof boot) std::memcpy(out, &boot, size);
}
