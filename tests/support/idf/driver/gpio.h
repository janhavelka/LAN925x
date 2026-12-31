#pragma once

// Host fakes for the four-wire campaign. No GPIO or interrupt delivery.
#include <cstdint>

using gpio_num_t = int;
constexpr int GPIO_MODE_INPUT = 1, GPIO_MODE_OUTPUT = 2;
constexpr int GPIO_INTR_POSEDGE = 1, GPIO_INTR_NEGEDGE = 2;
struct gpio_config_t {
    std::uint64_t pin_bit_mask;
    int mode, intr_type;
};
inline int gpio_config(const gpio_config_t*) { return 0; }
inline int gpio_set_level(gpio_num_t, int) { return 0; }
inline int gpio_get_level(gpio_num_t) { return 0; }
inline int gpio_install_isr_service(int) { return -1; }
inline int gpio_isr_handler_add(gpio_num_t, void (*)(void*), void*) { return -1; }
inline int gpio_isr_handler_remove(gpio_num_t) { return -1; }
inline int gpio_intr_disable(gpio_num_t) { return -1; }
