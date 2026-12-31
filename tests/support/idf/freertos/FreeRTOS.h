#pragma once
#include <cstdint>

#define CONFIG_ESP_MAIN_TASK_STACK_SIZE 24576
using BaseType_t = int;
using portMUX_TYPE = int;
constexpr int portMUX_INITIALIZER_UNLOCKED = 0;
constexpr int pdTRUE = 1, pdFALSE = 0, pdPASS = 1;
constexpr unsigned portMAX_DELAY = UINT32_MAX;
constexpr unsigned pdMS_TO_TICKS(unsigned ms) { return ms; }
inline void portENTER_CRITICAL(portMUX_TYPE*) {}
inline void portEXIT_CRITICAL(portMUX_TYPE*) {}
inline void portENTER_CRITICAL_ISR(portMUX_TYPE*) {}
inline void portEXIT_CRITICAL_ISR(portMUX_TYPE*) {}
inline void portYIELD_FROM_ISR() {}
