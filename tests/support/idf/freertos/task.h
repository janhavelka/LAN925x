#pragma once
#include "freertos/FreeRTOS.h"
#include "esp_timer.h"
#include <cstdio>
#include <cstdlib>

using TaskHandle_t = void*;
inline void vTaskDelay(unsigned ticks) {
    if (ticks == portMAX_DELAY) {
        std::fflush(stdout);
        std::exit(0);
    }
    fakeChip.bus.advance(ticks * 1000LL);
}
inline TaskHandle_t xTaskGetCurrentTaskHandle() { return nullptr; }
inline void vTaskNotifyGiveFromISR(TaskHandle_t, BaseType_t*) {}
inline unsigned ulTaskNotifyTake(int, unsigned) { return 0; }
inline void vTaskDelete(TaskHandle_t) {}
inline int xTaskCreatePinnedToCore(void (*)(void*), const char*, unsigned, void*, int, TaskHandle_t*, int) {
    return pdFALSE;
}
