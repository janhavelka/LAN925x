# LAN925x

[![CI](https://github.com/janhavelka/LAN925x/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/janhavelka/LAN925x/actions/workflows/ci.yml)

Portable C++17 driver for the Microchip LAN9252, LAN9253 and LAN9254
EtherCAT SubDevice Controllers (ESCs). An external MCU can validate
startup, access registers, exchange process data and service events
without an Ethernet MAC. The driver uses no dynamic allocation and has
no SDK or EtherCAT stack dependency.

**Development version `0.1.0-dev.1`**. Host tests use simulated controllers,
clocks and peers. ESP32-S3 builds check integration. No board, silicon
revision, timing margin or end-to-end EtherCAT cycle has been qualified.

[Offline examples](examples/README.md) · [Engineering guide](https://github.com/janhavelka/LAN925x/blob/main/docs/README.md) · [API and ownership](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md) · [Verification status](https://github.com/janhavelka/LAN925x/blob/main/docs/verification.md) · [Changelog](CHANGELOG.md)

## Run on a host

With CMake 3.20+ and a C++17 compiler, build the
[RAM budget example](examples/host/budget.cpp) from a checkout or unpacked package.
The commands below assume a single-configuration generator.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLAN925X_BUILD_EXAMPLES=ON
cmake --build build --target lan925x_budget
./build/lan925x_budget
```

The example reports **592 B and 640 B** used on LAN9253, without any device
access. For Visual Studio, add `--config Release` to the build command and
run `.\build\Release\lan925x_budget.exe`.

A full checkout also includes the simulated bus, two-controller example
and test suite. With Python 3.10+ installed, run the tests separately.

```sh
cmake -S . -B build-tests -DCMAKE_BUILD_TYPE=Release -DLAN925X_BUILD_TESTS=ON
cmake --build build-tests --config Release --parallel 2
ctest --test-dir build-tests -C Release --output-on-failure --no-tests=error
```

## Which chip?

| Part | RAM | SyncManagers / FMMUs | Integrated PHYs | Practical choice |
| --- | ---: | ---: | ---: | --- |
| LAN9252 | 4 KiB | 4 / 3 | 2 | First compatibility-mode reference, existing SPI projects and fiber designs |
| LAN9253 | 8 KiB | 8 / 8 | 2 | Compact new board with optional direct SPI access |
| LAN9254 | 8 KiB | 8 / 8 | 2 | Direct digital I/O up to 32 pins or separate parallel address and data buses |

All three have 64-bit Distributed Clocks. A third copper port requires an
external PHY. Check [part and package differences](https://github.com/janhavelka/LAN925x/blob/main/docs/device-support.md)
and [pin conflicts](https://github.com/janhavelka/LAN925x/blob/main/docs/hardware.md#documentation-conflicts-and-errata)
before choosing a board.

On compatibility SPI the **default FIFO window is `0x1000–0x1FFF`**
on all three parts. The LAN9253/54 data sheets
[disagree about the upper FIFO limit](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/registers.md#process-ram-limits).
Access through `0x2FFF` requires both `LAN925X_ENABLE_UPPER_FIFO_WINDOW`
and `FifoWindow::ExtendedUnverified` on these two parts. Check for aliasing
on the fitted silicon before relying on upper addresses. The direct map
uses the full 8 KiB independently of that option.

## Size a measurement node

With eight channels at 4 kS/s and a 1 ms cycle, pack four 24-bit values per
channel. Add 16 bytes of metadata to the 96 sample bytes. Two 128-byte
mailboxes, a 16-byte command and a 112-byte input use **640 bytes** including
three copies of each cyclic block.

```cpp
#include <LAN925x/LAN925x.h>

int main() {
    using namespace lan925x;
    RamRequest request{128, 128, 16, 0, 0};
    if (!processImageBytes(8, 4, 3, 16, request.inputBytes)) {
        return 1;
    }
    const auto budget = ramBudget(Device::Lan9252, request);
    return budget.fits() && budget.requiredBytes == 640 ? 0 : 1;
}
```

The example fits all three parts. The same layout with 1,265 input bytes
needs 4,099 bytes, three more than LAN9252 provides. Check placement,
timing and configuration independently. See
[the calculation API](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#current-api)
and [a worked memory map](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/process-data.md).

## Use in firmware

Pin the source revision, include `<LAN925x/LAN925x.h>` and choose one
integration method. `lan925x::VERSION` gives the package version.

| Consumer | Integration |
| --- | --- |
| [CMake target](examples/consumer/CMakeLists.txt) | Use `add_subdirectory(path/to/LAN925x)` and link `LAN925x::LAN925x`. |
| [Source snapshot](cmake/LAN925xSources.cmake) | Compile `LAN925X_SOURCES` in your C++17 target and add `LAN925X_INCLUDE_DIR` to its include path. |
| [ESP-IDF](examples/esp_idf/CMakeLists.txt) | Add the library root to `EXTRA_COMPONENT_DIRS`. The ESP32-S3 example uses ESP-IDF v6.1.1. |
| [PlatformIO](examples/consumer/platformio.ini) | Use the local library as a dependency and enable C++17. |

## Probe a declared controller

The first target is LAN9252 with four-wire Microchip SPI, process data
interface (PDI) `0x80` and an external configuration EEPROM. Compare
20 MHz READ with 40 MHz FASTREAD only within the board's clock limit.

1. Supply an exclusive synchronous [`SpiPort`](include/LAN925x/HostProbe.h).
   The `observe` callback returns monotonic time in microseconds and the
   reset generation. Each `exchange` completes one chip-select (CS) session
   including cleanup. The caller owns the bus, scheduling and buffers.
2. Declare the part, PDI, exact host design revision, mode, actual clock,
   board limit and reset framing in `SpiProfile`. For startup also declare
   the independent silicon revision, chip mode, EEPROM address width and
   LAN9253/54 SPI settings in [`StartupBoard`](include/LAN925x/StartupRecipe.h).
3. For identification alone, [`probeHost`](https://github.com/janhavelka/LAN925x/blob/main/docs/host-probe.md)
   reads BYTE_TEST, HW_CFG and ID_REV on `0x80`. A match cannot open
   process data access. Startup includes this check, so a separate probe
   is optional.
4. Bind `lan925x::Controller controller(port, profile, board)`.
   For blocking startup, save the result of `controller.startup(deadlineUs, limits)`.
   For stepped startup, use [`Controller::Startup`](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#compatibility-startup).
   Supply one absolute deadline and nonzero host, EEPROM and CSR poll
   limits. After the host match, compatibility startup writes indirect
   read commands to check the loaded configuration and resources.
   Only `result.detail.code == lan925x::OperationCode::Success` opens access.

Keep each operation exclusive through its final check. The
[ESP-IDF polling example](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/esp-idf.md)
waits for accepted SPI work to finish before releasing CS or reusing
buffers. A local deadline cannot interrupt a stalled SDK call. Provide
independent supervision.

## Supported functions

The default build includes the following operations for compatibility SPI.

| Task | API and limits |
| --- | --- |
| Inspect registers and diagnose errors | [Register lookup](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/register-catalog.md) runs offline. After startup, use `readField` or [passive diagnostics](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#passive-diagnostics). Even passive reads can restart the PDI watchdog. |
| Move data | [FIFO reads and writes](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#compatibility-fifo-control) handle scratch or mapped RAM. [`BufferTransfer`](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#buffer-handoff) tracks mailbox spans and complete buffered images. [User RAM](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#user-ram) has separate operations. |
| Service events | [Host IRQ](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#host-interrupts), [AL events](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#al-event-service) and [watchdogs](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#watchdog-diagnostics) separate observations from acknowledgements. |
| Measure time | Read host timers and [distributed clocks](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#clock-observations), configure [SYNC](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#sync-pulses) and capture [LATCH](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#latch-capture) timestamps. |
| Manage peripherals | Check [GPIO and LED routes](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#gpio-and-leds), read an [assigned EEPROM window](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#external-eeprom-read) and access PHYs through [MII](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#mii-management). |
| Recover after faults | [Stepped resets](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#resets) distinguish PHY, core, digital and whole-chip effects. Chip reset drives RST# low for at least 80 ms and can restart a host on the same net. |

### Optional features

All library options default to off. Set each CMake or ESP-IDF option to
`ON` before configuring. The target exports the definitions to consumers.
For a source snapshot or PlatformIO build, define each selected macro as
`1` for the library and **every** translation unit using its headers.
`LAN925X_ENABLE_ALL=ON` enables all library options in CMake for testing.

| Build option | Capability and conditions |
| --- | --- |
| `LAN925X_ENABLE_DIRECT_SPI` | [Microchip SPI `0x82`](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#direct-startup) on LAN9253/54. The static four-wire profile uses 10–12 MHz FASTREAD for core and RAM. At 20 MHz the reset dummy counts give too little [first-sample time](https://github.com/janhavelka/LAN925x/blob/main/docs/spi.md#direct-timing). |
| `LAN925X_ENABLE_DIRECT_RATES` | Requires `LAN925X_ENABLE_DIRECT_SPI`. Select [higher clocks, SETCFG, long frames, timed pauses or WAIT_ACK](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#direct-rate-options) explicitly. |
| `LAN925X_ENABLE_MULTI_LANE` | [Dual, quad and SQI](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#multi-lane-spi) with a lane port on `0x80`, or on `0x82` with direct SPI enabled. |
| `LAN925X_ENABLE_BECKHOFF_SPI` | [PDI `0x05`](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#beckhoff-spi) on LAN9253/54. The ET1100 framing comparison and physical timing checks remain open. |
| `LAN925X_ENABLE_PARALLEL_BUS` | [Compatibility HBI](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#compatible-parallel-controller) `0x88–0x8D` on all parts and `0x8E–0x8F` on LAN9254. [Direct HBI](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#direct-parallel-controller) `0x90–0x95` on LAN9253/54 and `0x96–0x97` on LAN9254. |
| `LAN925X_ENABLE_UPPER_FIFO_WINDOW` | [Upper compatibility FIFO window](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#process-ram-windows) on LAN9253/54. Also requires explicit selection for the transfer. |
| `LAN925X_ENABLE_CONFIG_AREA` | [Offline configuration codec and digital I/O mapping](https://github.com/janhavelka/LAN925x/blob/main/docs/config-area.md). Digital I/O mode operates without host register access. |
| `LAN925X_ENABLE_EEPROM_WRITE` | [External EEPROM word writes and reloads](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#external-eeprom-maintenance) under a verified assignment. |
| `LAN925X_ENABLE_EEPROM_EMULATION` | [LAN9253/54 emulation](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#eeprom-emulation) with caller-owned data. Enable the selected boot and loaded transports too. |
| `LAN925X_ENABLE_CLOCK_CONTROLS` | [PDI-owned clock adjustments](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#clock-controls) on LAN9253/54. |
| `LAN925X_ENABLE_SYNC_START` | 64-bit SYNC start on all three parts. Confirm ownership with the network. |
| `LAN925X_ENABLE_IRQ_CLOCK_TEST` | Crystal clock output on an isolated IRQ pin. |
| `LAN925X_ENABLE_PHY_MMD` | [Extended PHY registers](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#extended-phy-registers) and energy-detect power-down settings. |
| `LAN925X_ENABLE_PHY_EEE_WRITE` | LAN9253/54 Energy Efficient Ethernet writes for isolated tests. Requires `LAN925X_ENABLE_PHY_MMD`. |
| `LAN925X_ENABLE_PHY_MAINTENANCE` | [PHY tests and mode changes](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#phy-maintenance) can drop a link. |
| `LAN925X_ENABLE_PHY_ALTINT` | Alternate PHY interrupt handling. Flag recheck behavior needs measurement. |
| `LAN925X_ENABLE_PHY_ID_WRITE` | Replace one integrated PHY identifier word. |
| `LAN925X_ENABLE_SIGNAL_QUALITY` | [LAN9253/54 signal quality](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#signal-quality) puts both PHYs in test mode. Confirm the test register address and reset procedure with Microchip first. |
| `LAN925X_ENABLE_POWER` | [Power transitions](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#power-states). D3 stops CLK_25 on LAN9253/54. |
| `LAN925X_ENABLE_WAKE` | [PHY wake sources](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#phy-wake-sources). Verify the IRQ or PME route and exclude occupied pads. |

## Integrating an EtherCAT device

The selected stack validates mappings and handles EtherCAT state and
mailbox protocols. Use [checked spans](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#stack-access)
for register and process RAM access. The application owns the object
dictionary, data layout, acquisition, command permissions, sample age
and output policy. A matching working counter cannot establish freshness.

Keep write data immutable until completion. Publish a received image only
after the whole transfer succeeds. A failed launch can consume a notification
before the first host byte arrives. Inspect `detail.open` and the
[recovery table](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#recovery) before any new access.
Never replay an uncertain write automatically. After a chip, digital or core
reset, advance the generation and run startup again.

See the [hardware guide](https://github.com/janhavelka/LAN925x/blob/main/docs/hardware.md), [data sheets](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/README.md)
and [contributor checks](https://github.com/janhavelka/LAN925x/blob/main/CONTRIBUTING.md).
The project has [no open-source license](LICENSE) yet.
