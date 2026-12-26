#include <Arduino.h>

#if __cplusplus != 201703L || defined(__GXX_RTTI)
#error Build this example with -std=gnu++17 -fno-rtti
#endif

#ifndef LAN925X_ARDUINO_BOARD
#define LAN925X_ARDUINO_BOARD 0
#endif

#if LAN925X_ARDUINO_BOARD == 1
#include <SPI.h>
#include <driver/gpio.h>
#include <esp_random.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>

#include "Console.h"
#include <BoardConfig.h>

SET_LOOP_TASK_STACK_SIZE(24576);
static_assert(!lan925x::examples::Lan925xCli::maintenance);
static_assert(TX == 43 && RX == 44, "Check UART0 pin exclusions");

namespace {
struct ArduinoPort {
    std::uint32_t generation{}, hz{};
    gpio_num_t cs{};
    std::size_t requested{};

    std::uint64_t bootId() const {
        std::uint64_t id{};
        esp_fill_random(&id, sizeof id);
        return id;
    }
    void beginSerial() const { Serial.begin(115200); }
    int read() const { return Serial.read(); }
    std::size_t write(std::string_view line) const {
        return Serial.write(reinterpret_cast<const std::uint8_t*>(line.data()), line.size());
    }
    lan925x::SpiObservation observe() const { return {esp_timer_get_time(), generation}; }
    // Arduino's delayMicroseconds(1) can end at the next timer tick.
    // Use the S3 ROM delay for the short CS intervals.
    void delayUs(unsigned us) const { esp_rom_delay_us(us); }
    int select(bool active) const { return gpio_set_level(cs, active ? 0 : 1); }

    int begin(const bringup::Board& b) {
        if (SPI.bus()) return refused;
        cs = static_cast<gpio_num_t>(b.cs);
        if (const int error = select(false)) return error; // Preload before enabling output.
        gpio_config_t output{};
        output.pin_bit_mask = std::uint64_t{1} << b.cs;
        output.mode = GPIO_MODE_OUTPUT;
        if (const int error = gpio_config(&output)) return error;
        delayUs(1);
        if (!SPI.begin(b.sck, b.miso, b.mosi, -1)) return refused;
        hz = b.profile.clockHz;
        SPI.setFrequency(hz);
        return 0;
    }

    std::uint32_t actualHz() const {
        return spiClockDivToFrequency(SPI.bus(), SPI.getClockDivider());
    }
    int frequencyKHz(int& actual) const {
        const auto rate = actualHz();
        actual = static_cast<int>(rate / 1000);
        return rate == hz ? 0 : wrongClock;
    }
    int acquire() const {
        SPI.beginTransaction(SPISettings(hz, MSBFIRST, SPI_MODE0));
        if (actualHz() == hz) return 0;
        SPI.endTransaction();
        return wrongClock;
    }
    int start(const std::uint8_t* tx, std::uint8_t* rx, std::size_t n) {
        // Console evidence only. Blocking transferBytes has no timeout,
        // error, progress or retirement status. Counts assume normal return.
        SPI.transferBytes(tx, rx, n);
        requested = n;
        return 0;
    }
    lan925x::SpiTransfer finish() const { return {requested, requested}; }
    int release() const {
        SPI.endTransaction();
        return 0; // No unlock status either.
    }
    static constexpr int refused = bringup::Port<ArduinoPort>::refused;
    static constexpr int wrongClock = bringup::Port<ArduinoPort>::wrongClock;
};

ArduinoPort io;
arduino_cli::Console<ArduinoPort> app(io);
} // namespace
#endif

void setup() {
#if LAN925X_ARDUINO_BOARD == 1
    app.begin(&boardConfig);
#endif
}

void loop() {
#if LAN925X_ARDUINO_BOARD == 1
    app.poll();
#endif
    delay(1);
}
