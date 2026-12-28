#pragma once

#if defined(LAN925X_ENABLE_PARALLEL_BUS) && LAN925X_ENABLE_PARALLEL_BUS

#include "ParallelPort.h"

#include "driver/gpio.h"
#include "esp_cpu.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"
#include "soc/gpio_sig_map.h"
#include "soc/soc_caps.h"

namespace bringup {

class S3ParallelGpio {
public:
    explicit S3ParallelGpio(const std::uint32_t& generation) : generation_(generation) {}

    int configureInputs(std::uint64_t mask) {
        if (mask & ~SOC_GPIO_VALID_OUTPUT_GPIO_MASK) return ESP_ERR_INVALID_ARG;
        gpio_config_t config{};
        config.pin_bit_mask = mask;
        config.mode = GPIO_MODE_INPUT;
        if (const auto error = gpio_config(&config); error != ESP_OK) return error;
        for (std::uint32_t pin = 0; pin < SOC_GPIO_PIN_COUNT; ++pin)
            if (mask & (std::uint64_t{1} << pin))
                gpio_ll_set_output_signal_matrix_source(&GPIO, pin, SIG_GPIO_OUT_IDX, false);
        return ESP_OK;
    }

    lan925x::SpiObservation observe() const { return {esp_timer_get_time(), generation_}; }
    auto maskInterrupts() const { return portSET_INTERRUPT_MASK_FROM_ISR(); }
    void restoreInterrupts(UBaseType_t saved) const { portCLEAR_INTERRUPT_MASK_FROM_ISR(saved); }

    void level(int pin, bool high) const {
        gpio_ll_set_level(&GPIO, static_cast<std::uint32_t>(pin), high);
    }
    void output(int pin, bool enabled) const {
        const auto gpio = static_cast<std::uint32_t>(pin);
        if (enabled) gpio_ll_output_enable(&GPIO, gpio);
        else gpio_ll_output_disable(&GPIO, gpio);
    }
    bool sample(int pin) const {
        return gpio_ll_get_level(&GPIO, static_cast<std::uint32_t>(pin)) != 0;
    }
    void waitNs(unsigned ns) const {
        // Drain preceding GPIO stores before starting the timing interval.
        asm volatile("memw" ::: "memory");
        // Use the S3 maximum CPU frequency. Slower clocks extend the delay.
        // Unsigned subtraction tolerates one CCOUNT wrap.
        const auto ticks = (ns * 240u + 999u) / 1000u;
        const auto first = esp_cpu_get_cycle_count();
        while (esp_cpu_get_cycle_count() - first < ticks) {}
    }

private:
    const std::uint32_t& generation_;
};

} // namespace bringup

#endif
