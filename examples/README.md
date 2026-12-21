# Offline examples

These clients need no ESC, SPI driver, stack or board configuration. Use
the commands from a checkout or unpacked library. For a multi-configuration
generator add `--config Release` to builds and `-C Release` to CTest.

| Example | What it checks |
| --- | --- |
| [Budget](host/budget.cpp) | Two LAN9253 layouts use 592 and 640 bytes. Build with `LAN925X_BUILD_EXAMPLES=ON`. |
| [Measurement consumer](consumer/src/Measurement.h) | Check the LAN9252 budget and the eight-byte FASTREAD size at a synthetic 40 MHz. Copy one 112-byte local image in reads of 64 and 48 bytes and publish only a complete new acquisition. |
| [ESP-IDF](esp_idf/main/main.cpp) | Link the same portable consumer into an ESP32-S3 application. |

The measurement source is synthetic. One owner serializes the copy and
changes the generation whenever the source changes. The example uses a
local scratch image. A failed copy leaves the old bytes intact and does
not extend their validity. Real firmware also needs a time basis, expiry,
configuration checks and synchronization with concurrent readers.
The two memory reads give **no SPI framing or timing evidence**. Account
for bus overhead and chip select separately in the
[transport design](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md).

## External CMake project

Use the [standalone consumer](consumer/CMakeLists.txt) to check both
`add_subdirectory` and direct compilation into a firmware target.
Choose one method per target. To test a different pinned snapshot, pass
`-DLAN925X_ROOT=/absolute/path/to/snapshot` to either configure command.

```sh
cmake -S examples/consumer -B build-client
cmake --build build-client
ctest --test-dir build-client --output-on-failure --no-tests=error
cmake -S examples/consumer -B build-sources -DUSE_SOURCES=ON
cmake --build build-sources
ctest --test-dir build-sources --output-on-failure --no-tests=error
```

For a source snapshot keep [the source list](../cmake/LAN925xSources.cmake),
`include/`, `src/` and [LICENSE](../LICENSE) together. Record the exact Git
revision in the consumer. The source list has no SDK or generator dependency.

## PlatformIO native

The [native project](consumer/platformio.ini) uses the local library and
PlatformIO Native 1.2.1. PlatformIO may fetch that platform on first use.

```sh
pio run -d examples/consumer -e native
examples/consumer/.pio/build/native/program
```

## ESP-IDF component

In an ESP-IDF v6.1.1 environment with the ESP32-S3 toolchain, build the
[minimal project](esp_idf/CMakeLists.txt). It loads the local component using
`EXTRA_COMPONENT_DIRS`. To test a separate extraction, add
`-D LAN925X_ROOT=/absolute/path/to/component` before `build`.

```sh
idf.py -C examples/esp_idf -D IDF_TARGET=esp32s3 build
```

Use a short `-B` path on Windows. The build neither flashes nor tests hardware.
