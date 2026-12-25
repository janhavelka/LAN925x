# One read-only ESP32-S3 probe

This checkout-only example uses the [host probe](../../docs/host-probe.md)
with ESP-IDF v6.1.1. The default image prints an offline message and
returns without configuring GPIO or SPI. Use separate build directories.
CMake remembers the board header across builds.

```sh
idf.py -C examples/esp_idf_bringup -B build/offline -D IDF_TARGET=esp32s3 -D LAN925X_BOARD= build
idf.py -C examples/esp_idf_bringup -B build/declared -D IDF_TARGET=esp32s3 -D LAN925X_BOARD=/absolute/path/to/board.h build
```

On Windows use a short absolute build path. To link an extracted component
add `-D LAN925X_ROOT=/absolute/path/to/component` before `build`.

## Board declaration

Use a private header defining one `constexpr bringup::Board board`. See the
[synthetic compiler input](../../tests/boards/compile_only.h) for the format.
Never flash that test configuration. The first argument is a complete
`lan925x::SpiProfile`. Supply the part, Microchip SPI PDI, exact revision,
mode 0, requested frequency in Hz, board ceiling in Hz and confirmation of
external configuration EEPROM with reset dummy counts and no pending write.
Then supply SCK, MOSI, MISO and active-low CS GPIO numbers in that order.

The app accepts 20 MHz READ and 40 MHz FASTREAD on the five supported
[host maps](../../docs/host-probe.md#profile-matrix). Missing headers in
the default configuration, invalid profiles, duplicate pins and invalid
S3 pad numbers leave SPI offline. A malformed explicit header fails the
build. The board owner must verify the fitted package, pin mux, CS pull-up,
sampling margin, routing and availability of every pin. Exclude flash,
PSRAM, console, strapping and other occupied pins. The SDK can warn about a
pin conflict and still reconfigure it.

## Request and result

On a separately authorized fixture, a valid image waits for the exact first
line `probe` on standard input, terminated by CR or LF. Other input cancels
the request. Only that request initializes SPI2 and checks the SDK frequency.
The app calls `probeHost` once with a 2 ms absolute budget starting after
initialization and at most three polls per phase, seven exchanges total.
It prints the initialization error and reported kHz, then the numeric
[probe status](../../include/LAN925x/HostProbe.h), attempt count and errors
if the probe ran. A match confirms host identity only.

## Port contract

- Dedicate SPI2 to this device and this task for the whole boot. Keep the
  port, SDK object and transaction storage alive. No other user, background
  transfers, DMA, automatic retry or teardown. On failure leave the host
  isolated until reset. Restore inactive CS before reuse.
- [Port.h](main/Port.h) admits one complete 1–64 byte full-duplex frame.
  It checks the remaining wire and delay budget before acquisition, before
  CS and after setup. It requests 1 µs each for setup, hold and idle.
  The private aligned buffers separate SDK storage from caller memory.
  A successful start always leads to retirement before deassertion and
  unlock. A late reply contributes progress and cannot publish a probe word.
- Errors `-1001` and `-1002` denote local refusal and a divider mismatch.
  SDK failures retain their native codes. The first cleanup error is
  independent of transfer failure. The target unlock API returns void.
- The owner must advance generation for every observed reset. This one-shot
  app has no external reset detector or reset command. It assumes stable
  power and reset throughout. Generation changes are tested on the host.
- **A deadline cannot stop a stuck SDK call.** The
  [wait audit](../../docs/reference/esp-idf.md#polling-port-waits) identifies
  unbounded waits. Provide an independent watchdog or reset covering the
  whole owner, including a stalled clock observation. Expiry never retires
  a transfer. Do not resume a timed-out task or reuse its storage on the
  strength of a supervisor timeout. No latency or wiring is qualified.
