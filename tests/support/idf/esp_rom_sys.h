#pragma once
#include "esp_timer.h"

inline void esp_rom_delay_us(unsigned us) { fakeChip.bus.advance(us); }
