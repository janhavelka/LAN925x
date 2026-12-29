# LAN925x

[![CI](https://github.com/janhavelka/LAN925x/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/janhavelka/LAN925x/actions/workflows/ci.yml)

Portable C++17 foundation for Microchip LAN9252, LAN9253 and LAN9254
EtherCAT SubDevice Controllers (ESCs). Intended for an external MCU using
SPI, including ESP32-S3 with ESP-IDF.

**Development status · 0.1.0-dev.1** — Identify a declared controller with
a [read-only SPI probe](https://github.com/janhavelka/LAN925x/blob/main/docs/host-probe.md),
look up [registers and access effects](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/register-catalog.md)
and budget process RAM and FIFO bursts offline. The first target is LAN9252
with external serial EEPROM, Microchip SPI `0x80` and **40 MHz FASTREAD**.
The host probe stops at ID_REV. [Compatibility startup](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#compatibility-startup)
also verifies the loaded configuration on all three parts. FIFO transfers and
SyncManager handoff are model-tested. [Host IRQ operations](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#host-interrupts)
support polling and selective acknowledgement. [Host timers](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#host-timers)
provide a 25 MHz counter and a programmable countdown with a sticky interrupt.
[GPIO and LED operations](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#gpio-and-leds)
check declared wiring and loaded routing before updating outputs.
A [bounded AL event pass](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#al-event-service)
can run on a wakeup or a caller's timer. [Watchdog diagnostics](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#watchdog-diagnostics)
keep process event acknowledgement separate from ordinary sampling.
[Clock observations](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#clock-observations)
distinguish system time from local capture times.
[Optional clock controls](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#clock-controls)
require coordination with the network. Enable `LAN925X_ENABLE_CLOCK_CONTROLS`
for LAN9253/54 adjustments or `LAN925X_ENABLE_SYNC_START` for the
bench-unverified 64-bit start on all three parts. Both default to off.
[SYNC operations](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#sync-pulses)
read the next pulse per channel, acknowledge one signal or update PDI-owned
cycle and activation settings. [LATCH capture](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#latch-capture)
sets the mode of each edge and reads one coherent 64-bit timestamp.
[External EEPROM reads](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#external-eeprom-read)
require network assignment. PDI command rights remain bench-unverified.
[Single-word writes and reloads](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#external-eeprom-maintenance)
require `LAN925X_ENABLE_EEPROM_WRITE` and default to off.
[MII management](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#mii-management)
selects either integrated PHY or a declared third-port PHY after startup.
[PHY observations](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#phy-observations)
separate passive ESC counters and port status from consuming PHY reads.
[Extended PHY access](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#extended-phy-registers)
requires `LAN925X_ENABLE_PHY_MMD`. LAN9253/54 Energy Efficient Ethernet
writes also require `LAN925X_ENABLE_PHY_EEE_WRITE`. Both default to off.
[PHY maintenance](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#phy-maintenance)
adds isolated loopback, cable tests and mode changes. Enable
`LAN925X_ENABLE_PHY_MAINTENANCE` explicitly. These operations can drop a link.
[Signal quality](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#signal-quality)
on LAN9253/54 requires `LAN925X_ENABLE_SIGNAL_QUALITY` and a confirmed
PHY_TSTWRITE address. Preparation puts both PHYs in test mode. The address
and reset procedure remain unconfirmed.
[Power transitions](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#power-states)
require `LAN925X_ENABLE_POWER`. The option defaults to off. D3 stops
CLK_25 on LAN9253/54. SPI wake remains bench-unverified.
[PHY wake sources and PME](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#phy-wake-sources)
require `LAN925X_ENABLE_WAKE` and an explicit IRQ or PME route. This
option defaults to off. Startup leaves wake settings and causes intact.
[Multi-lane SPI](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#multi-lane-spi)
supports dual, quad and SQI commands on all three `0x80` maps and on
LAN9253/54 `0x82` with direct SPI enabled. Supply a lane port and
enable `LAN925X_ENABLE_MULTI_LANE`. The default remains four-wire SPI.
[Beckhoff SPI](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#beckhoff-spi)
uses PDI `0x05` and direct mapping on LAN9253/54. Enable
`LAN925X_ENABLE_BECKHOFF_SPI` and declare the port settings explicitly.
Framing awaits comparison with the ET1100 original and timing needs bench verification.
[Compatible parallel HBI](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#compatible-parallel-controller)
uses the same controller operations with a caller-provided port. Enable
`LAN925X_ENABLE_PARALLEL_BUS` for `0x88–0x8D` on all three devices or
`0x8E–0x8F` on LAN9254. An uncertain transfer counter requires a reset
through the external chip pin. The port has host simulation coverage only.
[Direct parallel HBI](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#direct-parallel-controller)
uses the same option for `0x90–0x95` on LAN9253/54 and `0x96–0x97` on
LAN9254. It supports fixed waits or WAIT_ACK and native access to all
8 KiB of process RAM.
[Direct SPI planning](https://github.com/janhavelka/LAN925x/blob/main/docs/spi.md#direct-timing)
checks one LAN9253/54 core or RAM frame offline. Enable
`LAN925X_ENABLE_DIRECT_SPI` for the 10 to 12 MHz profile with reset
dummy counts. On these two parts the same option enables
[direct startup and passive reads](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#direct-startup)
with external EEPROM. Use [User RAM](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#user-ram)
and [direct process RAM transfers](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#direct-ram-transfers)
for checked writes and buffered handoff on this map.
Add `LAN925X_ENABLE_DIRECT_RATES` for [long frames, higher clocks, SETCFG
and held-CS transfers](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#direct-rate-options).
Select each separately. With SETCFG enabled, startup programs the SPI
dummy counts and checks the new framing before opening the controller.
Segmented transfers can use timed pauses or a dedicated WAIT_ACK input.
The [diagnostic snapshot](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#passive-diagnostics)
records identity, status, events and error counters without acknowledging
pending requests. It can restart the PDI watchdog.
No board or cycle rate is qualified.

[Engineering guide](https://github.com/janhavelka/LAN925x/blob/main/docs/README.md) · [Part comparison](https://github.com/janhavelka/LAN925x/blob/main/docs/device-support.md) · [PDFs and data sheets](https://github.com/janhavelka/LAN925x/tree/main/docs/reference) · [SPI details](https://github.com/janhavelka/LAN925x/blob/main/docs/spi.md) · [Implementation plan](https://github.com/janhavelka/LAN925x/tree/main/docs/prompts)

## Which chip?

| Part | RAM | SyncManagers / FMMUs | Integrated PHYs | Practical choice |
| --- | ---: | ---: | ---: | --- |
| LAN9252 | 4 KiB | 4 / 3 | 2 | First compatibility-mode reference, existing SPI projects and fiber designs |
| LAN9253 | 8 KiB | 8 / 8 | 2 | Compact new board with optional direct SPI access |
| LAN9254 | 8 KiB | 8 / 8 | 2 | Direct digital I/O up to 32 pins or separate parallel address and data buses |

All three have 64-bit Distributed Clocks. An MCU without an Ethernet MAC can
host any of them. A third copper port needs an external PHY. The common
register interface still requires model-specific SPI handling.
The 8 KiB figure describes capacity. LAN9253/54 data sheets give
[conflicting limits for compatibility FIFO access](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/registers.md#process-ram-limits)
above `0x1FFF`. [Image window planning](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#process-ram-windows)
checks one image, mailbox spans or unassigned scratch RAM after startup
without issuing any transfers. On compatibility SPI, upper addresses require both
`LAN925X_ENABLE_UPPER_FIFO_WINDOW` and an explicit
`FifoWindow::ExtendedUnverified` declaration on LAN9253/54.
See the [one-page selection sheet](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/LAN925x-selection.pdf).

## Supported functions

| Function | Host evidence | Measurement needed |
| --- | --- | --- |
| Four-wire `0x80`, external EEPROM and startup | All three parts. Identity, configuration readback and configuration word codec. | Wire timing, straps, loaded image and command rights on the selected revision. |
| Process RAM, stack access, IRQ, diagnostics and pins | Checked FIFO and User RAM, SyncManager and AL handoff, event acknowledgement, watchdogs, reset recovery, GPIO and LEDs. Upper compatibility FIFO window is opt-in on LAN9253/54. | Address alias and boundary checks, peer handoff, signal timing, reset and recovery. |
| Timers and distributed clocks | Host timers, clock snapshots, SYNC/LATCH, optional IRQ clock output, 53/54 clock controls and optional 64-bit SYNC start. | Counter and pin timing, SYNC/LATCH edge correlation and network clock behavior. |
| External EEPROM maintenance and emulation | Optional word write/reload and LAN9253/54 emulation across six bootstrap selectors. | Write/reload rights, pre-READY access, CSR timing and loaded-interface handoff. |
| PHY, wake and power | MI and PHY observations. Optional mode, cable, signal quality, MMD/EDPD, EEE, alternate IRQ, identifier, wake, PME and power operations. | Link and power transitions, IRQ flags, EEE, test register address and restoration. |
| Direct and multi-lane SPI | Optional `0x82` static and configured framing, long and segmented transfers on LAN9253/54. Dual, quad and SQI on supported maps. | Wire limits, lane turnaround, WAIT_ACK and interrupted transfer behavior. |
| Beckhoff SPI and parallel HBI | Optional `0x05` on LAN9253/54. Optional compatible and direct HBI on the documented part and wiring combinations. | ET1100 framing comparison, CS inactive time, HBI timing, turnaround and recovery. |
| Digital I/O, port routing and media | Mode and access guards, host observations and network-only refusals. | Digital pin mapping and polarity with a peer, third-port routing, fiber and test pins. |

Host evidence comes from fakes, simulations and compile checks. The
[qualification handoff](https://github.com/janhavelka/LAN925x/blob/main/docs/reports/prompt_64.md#bench-measurements)
identifies the case and measurement for each group.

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
[the calculation API](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md)
and [a worked memory map](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/process-data.md).

## Probe a declared controller

Give `probeHost` an exclusive, synchronous SPI port, actual clock, board
ceiling, known revision and one absolute deadline. It reads BYTE_TEST,
HW_CFG and ID_REV. It selects READ through 30 MHz and FASTREAD above that
up to the lesser of 80 MHz and the declared board limit. The
[profile matrix and wire examples](https://github.com/janhavelka/LAN925x/blob/main/docs/host-probe.md)
explain setup and errors. A match identifies the host interface only.
Keep all general writes and image traffic disabled until the loaded PDI,
EEPROM status and resources have also been verified.

For four-wire SPI `0x80`, [Controller](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#controller-lifetime)
binds one port, SPI profile and startup board declaration. Its read-only
probe checks the reset generation and deadline again before returning.
Use `Controller::Startup` for stepped validation or `controller.startup`
for a blocking call. Both issue only the indirect read commands needed
to validate the configuration after a host match. Once ready, use
`controller.readField` for one [passive field](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/register-catalog.md#passive-reads)
at a time. Reads that acknowledge events stay with their owning operations.
Use [User RAM](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#user-ram)
for a checked byte, word or DWORD read or write. Coordinate with EtherCAT
writers and initialize assigned bytes before relying on their contents.
Use [Controller::FifoRead](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#compatibility-fifo-control)
for a mapped image, one span or unassigned scratch RAM. Keep the destination
private until the read succeeds. A failed launch can consume a notification.
Use [Controller::FifoWrite](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#compatibility-fifo-control)
with an immutable source. Check through engine completion. A failed transfer
can already have changed the image. Never replay it automatically.
Use [Controller::BufferTransfer](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#buffer-handoff)
to keep a mailbox cursor across spans or transfer a whole buffered image.
The stack checks manager status and grants each access.
Use [stepped resets](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#resets)
only after checking the board reset net. A chip reset can also restart
the host. Keep the port exclusive through the last check.

## Run on a host

From a full checkout, use a C++17 compiler and CMake 3.20 or newer for these commands.

```sh
cmake -S . -B build -DLAN925X_BUILD_TESTS=ON -DLAN925X_BUILD_EXAMPLES=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure --no-tests=error
./build/lan925x_budget
```

## Use in firmware

Choose one integration path for a pinned revision. The core uses no dynamic
allocation and needs no SDK, stack, generator or network download.

| Consumer | Integration |
| --- | --- |
| CMake | `add_subdirectory(path/to/LAN925x)` and link `LAN925x::LAN925x`. |
| Source snapshot | Use [LAN925xSources.cmake](cmake/LAN925xSources.cmake) to compile the sources into the parent target. |
| ESP-IDF | Register the library root as a component. See the [ESP32-S3 project](examples/esp_idf/CMakeLists.txt). |
| PlatformIO | Use the library manifest. See the [native example](examples/consumer/platformio.ini). |

Optional functions default to off. For CMake and ESP-IDF, set the selected
`LAN925X_ENABLE_*` cache option to `ON` before configuring. The CMake
target propagates its feature definitions to consumers. For a source
snapshot, use `target_compile_definitions(firmware PRIVATE LAN925X_ENABLE_<OPTION>=1)`.
For PlatformIO, use `build_flags = -DLAN925X_ENABLE_<OPTION>=1`. Apply the
same feature set to the library and every translation unit that includes
its public headers. Use `LAN925X_ENABLE_ALL=ON` for the CMake acceptance build.
`LAN925X_ENABLE_DIRECT_RATES` requires `LAN925X_ENABLE_DIRECT_SPI`.
`LAN925X_ENABLE_PHY_EEE_WRITE` requires `LAN925X_ENABLE_PHY_MMD`.

The [offline examples](examples/README.md) show how a sensor can prepare
a complete measurement from bounded reads. `lan925x::VERSION` gives the
full package version. See [LICENSE](LICENSE) for the current distribution status.

## Integrating an EtherCAT device

An application can attach a selected slave stack directly to its local
driver adapter. Use [checked spans](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md#stack-access)
for core addresses and mapped buffers. Keep failed reads out of the stack.
The product owns its object dictionary, scaling, device
identity, process data and output policy. This repository keeps hardware
access independent of those choices. See the [stack and library examples](https://github.com/janhavelka/LAN925x/blob/main/docs/ecosystem.md).

- [Board connections](https://github.com/janhavelka/LAN925x/blob/main/docs/hardware.md) and [printable bench record](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/LAN925x-bring-up.pdf)
- [Design decisions](https://github.com/janhavelka/LAN925x/blob/main/docs/decisions.md) and [verification status](https://github.com/janhavelka/LAN925x/blob/main/docs/verification.md)
- [Foundation audit and library comparison](https://github.com/janhavelka/LAN925x/blob/main/docs/library-comparison.md)
- [Start or resume development](https://github.com/janhavelka/LAN925x/blob/main/START_HERE.md) and [contributor checks](https://github.com/janhavelka/LAN925x/blob/main/CONTRIBUTING.md)
- [Change log](CHANGELOG.md) and [distribution terms](LICENSE)
