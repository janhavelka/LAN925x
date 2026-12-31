#pragma once

// Fake polling SPI master. The test board supplies the chip model.
#include "esp_timer.h"

constexpr int ESP_OK = 0, SPI2_HOST = 2, SPI_DMA_DISABLED = 0;
constexpr int SPI_DEVICE_HALFDUPLEX = 1, SPI_DEVICE_NO_DUMMY = 2;
using spi_device_handle_t = int;
struct spi_bus_config_t {
    int sclk_io_num, mosi_io_num, miso_io_num, quadwp_io_num, quadhd_io_num;
    int data4_io_num, data5_io_num, data6_io_num, data7_io_num;
    std::size_t max_transfer_sz;
};
struct spi_device_interface_config_t {
    int mode, flags, clock_speed_hz, spics_io_num, queue_size;
};
struct spi_transaction_t {
    std::size_t length, rxlength;
    const void* tx_buffer;
    void* rx_buffer;
};
inline int spi_bus_initialize(int, const spi_bus_config_t*, int) { return ESP_OK; }
inline int spi_bus_add_device(int, const spi_device_interface_config_t* settings, spi_device_handle_t* handle) {
    *handle = settings->clock_speed_hz / 1000;
    return ESP_OK;
}
inline int spi_device_get_actual_freq(spi_device_handle_t handle, int* actual) {
    *actual = handle;
    return ESP_OK;
}
inline int spi_device_acquire_bus(spi_device_handle_t, unsigned) { return ESP_OK; }
inline void spi_device_release_bus(spi_device_handle_t) {}
inline int spi_device_polling_start(spi_device_handle_t, spi_transaction_t* t, unsigned) {
    const auto port = fakeChip.port();
    const auto bytes = t->length / 8;
    const auto result = port.exchange(port.context, static_cast<const std::uint8_t*>(t->tx_buffer),
                                      static_cast<std::uint8_t*>(t->rx_buffer), bytes, esp_timer_get_time() + 2000);
    return result.sent == bytes && result.received == bytes ? ESP_OK : -1;
}
inline int spi_device_polling_end(spi_device_handle_t, unsigned) { return ESP_OK; }
