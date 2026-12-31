#pragma once
#include "ChipModel.h"

extern fixture::ChipModel fakeChip;
inline std::int64_t esp_timer_get_time() { return fakeChip.bus.nowUs; }
