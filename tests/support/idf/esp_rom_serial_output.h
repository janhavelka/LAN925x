#pragma once
#include <cstdint>
#include <cstdio>

inline int esp_rom_output_rx_one_char(std::uint8_t* out) {
    const int c = std::getchar();
    if (c == EOF) return 1;
    *out = static_cast<std::uint8_t>(c);
    return 0;
}
