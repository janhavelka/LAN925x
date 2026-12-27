# Arduino console on ESP32-S3

This checkout-only example uses the [shared commands](../01_bringup_cli/README.md#requests)
and [case list](../common/README.md). **Console evidence only.** Use the
[ESP-IDF port](../esp_idf_bringup/README.md) for bench qualification.

## Build without a board

The [project](platformio.ini) pins [pioarduino 55.03.311](https://github.com/pioarduino/platform-espressif32/releases/tag/55.03.311)
with Arduino-ESP32 3.3.11 and ESP-IDF 5.5.5. Use a matching PlatformIO
environment with its own tools directory. Build from the repository root.
On Windows use `scripts\pio.cmd` for `pio`.

```sh
pio run -d examples/02_arduino_bringup_cli
```

By default the application starts no console, configures no pins and
issues no SPI commands. The Arduino runtime can assign UART0 pins before
`setup()` and the bootloader can print. The `compile_only` and
`direct_compile_only` environments use [synthetic declarations](../../tests/boards/arduino/BoardConfig.h).
Never flash either build.

To check all three images outside the checkout, choose two new external
directories. The [builder](../../scripts/build_arduino.py) verifies the
library inputs, adds only the example files and checks the console
strings in all three binaries. It uses the managed wrapper on Windows.

```sh
python scripts/check_package.py platformio ../verified-library
python scripts/build_arduino.py ../verified-library ../arduino-check
```

## Declare the wiring at build time

For a separate private configuration, use the common `[env]` settings
with these additional flags. Supply one private `BoardConfig.h` on this
include path. Keep it outside the checkout.

```ini
[env:declared]
build_flags =
    ${env.build_flags}
    -DLAN925X_ARDUINO_BOARD=1
    -I/path/to/board
```

Define `constexpr arduino_cli::Declaration boardConfig` in the order
shown by the synthetic header. Check each value independently.

- Use four-wire Microchip SPI mode 0. Select 80h at 20 MHz READ or
  40 MHz FASTREAD on all three parts. For 82h on LAN9253/54 select
  10 MHz and add `-DLAN925X_ENABLE_DIRECT_SPI=1` to the build flags.
  Declare the exact ID_REV design revision,
  board ceiling in Hz and external EEPROM with reset dummy settings
  and no pending write. Verify [sampling margin](../../docs/spi.md#pin-and-register-timing)
  at that rate with the actual routing and load.
  Supply distinct GPIO numbers in SCK, MOSI, MISO, CS order. Give the
  application exclusive use of SPI and manual active-low CS. The board
  must hold CS high through boot until the application takes control.
- For all three parts declare the Product ID silicon revision, CHIP_MODE
  and EEPROM address width in bytes. On LAN9253 and LAN9254 also supply
  the loaded SPI configuration bits. On LAN9252 omit that fourth field
  entirely. Supply EEPROM capacity in words, a nonzero firmware ID and
  verified wiring.
- The target is the ESP32-S3-DevKitC-1 N8 with quad flash and no PSRAM.
  Check the [header tables and board revision](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html#header-block).
  The example excludes unavailable pins, both RGB LED positions,
  UART0, native USB and [strap pins](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/peripherals/gpio.html).
  Check other conflicts including debug wiring. Octal modules can also
  consume GPIO35–37 and need a separate board review.

## Console contract

UART0 runs at 115200 baud. Send one numbered request at a time, ending
in LF or CRLF. Wait for its `end` line. The application reads at most
32 bytes or one line per loop, then requests a 1 ms pause. For example,

```text
1 version
2 selftest
3 probe
4 validate
5 watch 2
```

The first two use no SPI. The version line says `source=console`.
Successful live requests end with `end console`. Cached results stay
cached. The fixture runner requires a different source. This binding
provides no maintenance, peer, scratch, MII or EEPROM management grants.
Even passive cases can wake the part, launch CSR commands and refresh
the PDI watchdog. Exclude resets, power changes and competing access
for the entire session. The example has no external reset detector.
On loss of these assumptions, stop, resolve the [recovery obligations](../../docs/architecture.md#recovery)
and start a new session. Never replay a possible effect.

The [adapter](src/main.cpp) checks the divider at setup and again before
CS. One transaction carries one complete command of at most 64 bytes.
The [shared port](../esp_idf_bringup/main/Port.h) uses aligned staging and
requests 1 µs each for setup, hold and inactive time through the S3 ROM
delay. Keep the CPU frequency fixed. The 64-bit timer can detect late
return. It cannot interrupt a stuck lock or transfer.
Arduino returns no SPI error, byte count, retirement or unlock status.
Reported counts assume the blocking transfer completed. Serial writes
also return the requested length without proving delivery. Use independent
supervision and isolation. No physical timing or delivery is established.
