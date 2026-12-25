#include <cstdio>

#ifdef LAN925X_BOARD_DECLARED
#include "Port.h"
// Use the header selected by CMake even if main/ contains a private copy.
#include <BoardConfig.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstdlib>

namespace {

// Exclusive SPI2 owner. No other devices, background traffic or DMA.
struct S3 {
    gpio_num_t cs{};
    spi_device_handle_t device{};
    spi_transaction_t transaction{};
    std::uint32_t generation{}; // Single owner, no reset source in this app.

    lan925x::SpiObservation observe() const { return {esp_timer_get_time(), generation}; }
    void delayUs(unsigned us) const { esp_rom_delay_us(us); }
    int select(bool active) const { return gpio_set_level(cs, active ? 0 : 1); }

    int begin(const bringup::Board& pins) {
        cs = static_cast<gpio_num_t>(pins.cs);
        if (const int error = select(false)) return error; // Preload the output latch.
        gpio_config_t config{};
        config.pin_bit_mask = std::uint64_t{1} << pins.cs;
        config.mode = GPIO_MODE_OUTPUT;
        if (const int error = gpio_config(&config)) return error;
        delayUs(1);

        spi_bus_config_t bus{};
        bus.sclk_io_num = pins.sck;
        bus.mosi_io_num = pins.mosi;
        bus.miso_io_num = pins.miso;
        bus.quadwp_io_num = bus.quadhd_io_num = -1;
        bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
        bus.max_transfer_sz = bringup::capacity;
        if (const int error = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED)) return error;

        spi_device_interface_config_t settings{};
        settings.mode = 0;
        settings.clock_speed_hz = static_cast<int>(pins.profile.clockHz);
        settings.spics_io_num = -1;
        settings.queue_size = 1; // Required by add_device even for polling only.
        return spi_bus_add_device(SPI2_HOST, &settings, &device);
    }

    int frequencyKHz(int& actual) const { return spi_device_get_actual_freq(device, &actual); }
    int acquire() const { return spi_device_acquire_bus(device, portMAX_DELAY); }

    int start(const std::uint8_t* tx, std::uint8_t* rx, std::size_t n) {
        transaction.length = transaction.rxlength = n * 8;
        transaction.tx_buffer = tx;
        transaction.rx_buffer = rx;
        const int error = spi_device_polling_start(device, &transaction, portMAX_DELAY);
        if (error) transaction = {};
        return error;
    }

    lan925x::SpiTransfer finish() {
        // A finite timeout would leave the descriptor live. With this SDK
        // and DMA off, only ESP_OK certifies completion after a start.
        if (spi_device_polling_end(device, portMAX_DELAY) != ESP_OK) std::abort();
        const auto n = transaction.length / 8;
        transaction = {};
        return {n, n};
    }

    int release() const {
        spi_device_release_bus(device); // void in v6.1.1
        return ESP_OK;
    }
};

bool requested() {
    std::puts("Enter probe for one read-only host identification.");
    constexpr char command[] = "probe";
    std::size_t pos = 0;
    for (;;) {
        const int c = std::getchar();
        if (c == EOF) {
            std::clearerr(stdin);
            vTaskDelay(1);
        } else if (c == '\r' || c == '\n') {
            return pos == sizeof(command) - 1;
        } else if (pos == sizeof(command) - 1 || c != command[pos]) {
            return false;
        } else {
            ++pos;
        }
    }
}

} // namespace
#endif

extern "C" void app_main() {
#ifdef LAN925X_BOARD_DECLARED
    if (bringup::valid(board) && requested()) {
        static S3 sdk;
        static bringup::Port<S3> owner(sdk);
        const int error = owner.open(board);
        std::printf("SPI2 init=%d actual=%d kHz\n", error, owner.actualKHz());
        if (error) return;
        const auto result = lan925x::probeHost(board.profile, owner.port(),
                                               esp_timer_get_time() + 2000, 3);
        std::printf("Host %s status=%u attempts=%u native=%d cleanup=%d\n",
                    result.matched() ? "matched" : "unconfirmed",
                    static_cast<unsigned>(result.status), static_cast<unsigned>(result.attempts),
                    static_cast<int>(result.detail.nativeError),
                    static_cast<int>(result.detail.cleanupError));
        return;
    }
#endif
    std::puts("Offline. No SPI probe.");
}
