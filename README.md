# LAN925x

Portable C++17 foundation for Microchip LAN9252, LAN9253 and LAN9254
EtherCAT SubDevice Controllers (ESCs). Intended for an external MCU using
SPI, including ESP32-S3 with ESP-IDF.

**Development status · 0.1.0-dev.1** — The library identifies resources for
an explicitly selected part and calculates process RAM requirements. SPI
communication, automatic discovery, interrupts and clock handling are planned.
No hardware or EtherCAT cycle rate has been qualified.

[Part comparison](https://github.com/janhavelka/LAN925x/blob/main/docs/device-support.md) · [PDFs and data sheets](https://github.com/janhavelka/LAN925x/tree/main/docs/reference) · [SPI details](https://github.com/janhavelka/LAN925x/blob/main/docs/spi.md) · [Implementation plan](https://github.com/janhavelka/LAN925x/tree/main/docs/prompts)

## Which chip?

| Part | RAM | SyncManagers / FMMUs | Integrated PHYs | Practical choice |
| --- | ---: | ---: | ---: | --- |
| LAN9252 | 4 KiB | 4 / 3 | 2 | Existing SPI projects, fiber designs, reference boards |
| **LAN9253** | **8 KiB** | **8 / 8** | **2** | New compact sensor with direct SPI access |
| LAN9254 | 8 KiB | 8 / 8 | 2 | Direct digital I/O up to 32 pins or separate parallel address and data buses |

All three have 64-bit Distributed Clocks. An MCU without an Ethernet MAC can
host any of them. A third copper port needs an external PHY. The common
register interface still requires model-specific SPI handling.
See the [one-page selection sheet](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/LAN925x-selection.pdf).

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
    const auto budget = ramBudget(Device::Lan9253, request);
    return budget.fits() && budget.requiredBytes == 640 ? 0 : 1;
}
```

The example fits all three parts. The same layout with 1,265 input bytes
needs 4,099 bytes, three more than LAN9252 provides. Check placement,
timing and configuration independently. See
[the calculation API](https://github.com/janhavelka/LAN925x/blob/main/docs/architecture.md).

## Run on a host

From a full checkout, use a C++17 compiler and CMake 3.20 or newer for these commands.

```sh
cmake -S . -B build -DLAN925X_BUILD_TESTS=ON -DLAN925X_BUILD_EXAMPLES=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure --no-tests=error
./build/lan925x_budget
```

For a CMake consumer, use `add_subdirectory(path/to/LAN925x)` and link
`LAN925x::LAN925x`. ESP-IDF component and PlatformIO package manifests
provide the same portable helpers. The library uses no dynamic allocation
and has no required stack, framework, or network download.

## Integrating an EtherCAT device

An application can attach a selected slave stack directly to its local
driver adapter. The product owns its object dictionary, scaling, device
identity, process data and output policy. This repository keeps hardware
access independent of those choices. See the [stack and library examples](https://github.com/janhavelka/LAN925x/blob/main/docs/ecosystem.md).

- [Board connections](https://github.com/janhavelka/LAN925x/blob/main/docs/hardware.md) and [printable bench record](https://github.com/janhavelka/LAN925x/blob/main/docs/reference/LAN925x-bring-up.pdf)
- [Design decisions](https://github.com/janhavelka/LAN925x/blob/main/docs/decisions.md) and [verification status](https://github.com/janhavelka/LAN925x/blob/main/docs/verification.md)
- [Start or resume development](https://github.com/janhavelka/LAN925x/blob/main/START_HERE.md) and [contributor checks](https://github.com/janhavelka/LAN925x/blob/main/CONTRIBUTING.md)
- [Change log](CHANGELOG.md) and [distribution terms](LICENSE)
