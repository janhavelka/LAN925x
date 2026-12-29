# LAN925x library comparison

The portable chip library fits under a measurement service that owns
its bus, scheduling, stack and application data. See the [design decisions](decisions.md)
and [consumer contract](architecture.md#consumer-contract) for the boundaries.
The [verification record](verification.md) separates host tests, firmware
builds and open physical work.

## Which conventions carry over?

Each link pins the inspected peer file. These are engineering comparisons.
The portable library has no peer dependency.

| GitHub reference | LAN925x choice |
| --- | --- |
| [OneWireEEPROM build](https://github.com/janhavelka/OneWireEEPROM/blob/fd123ec7dc4f1985d85fe81ac0a34765048ef3c3/CMakeLists.txt) and [TEDS consumer](https://github.com/janhavelka/TEDS/blob/5b2a46de925431675c4a16d2093e034297558fd4/examples/consumer/CMakeLists.txt) | Keep `tests/`, `examples/host/`, opt-in tests and examples, and one root for host CMake and IDF. Exercise the parent target and source snapshot separately. |
| [DP8382x configuration](https://github.com/janhavelka/DP8382x/blob/128338ca659161f4fc6b398b96bbbc9c94ae3a0a/include/DP8382x/Config.h) | Separate declared variant and board capabilities from observed identity. Never infer the PDI from a family ID. |
| [TUSB32x version](https://github.com/janhavelka/TUSB32x/blob/0b59866c64747a47f26a1b14932acce5e33f4874/include/TUSB32x/Version.h) and [TMP11x build](https://github.com/janhavelka/TMP11x/blob/bd5d16c6332775d7107d46c09bad83be310d7975/CMakeLists.txt) | Generate deterministic package metadata from `library.json`. Build each public header alone. Retain the existing lowercase namespace and include path. |
| [MAX31865 SPI callbacks](https://github.com/janhavelka/MAX31865/blob/c3bb6b0bae6fa0ffa3ca28c830465bdee6638024/include/MAX31865/Transport.h) and [LDC161x owner model](https://github.com/janhavelka/LDC161x/blob/a875dcbae58410cebee78933d8bb06f0ec86b472/README.md) | Use borrowed, single-attempt calls and one owner deadline. Preserve hardware effects beyond a timeout. Derive command and CS rules from the ESC documents. |
| [SEN059x documentation](https://github.com/janhavelka/SEN059x/blob/5d00dc1cd0051985329190a768d3215224299e48/Doxyfile) | Generate API documentation from the actual public surface. Keep implementation plans separate from callable functions. |
| [Arduino library template](https://github.com/janhavelka/esp32-platformio-library-template/blob/34e0b226282248ad5bfee20da8f842a67a6fecae/README.md) | Keep the quick start and explicit build instructions. Board pins, firmware timestamps, framework initialization and the console belong in applications. |

## Scope of the portable API

The [budget](../src/RamBudget.cpp) checks multiplication and addition before
forming totals. Invalid devices fail closed. Exact fit and over-capacity both
leave zero free bytes, so callers must inspect `fits()` or `status`.
The [tests](../tests/test_foundation.cpp) cover the full device byte domain,
arithmetic overflow and device capacity boundaries. Retain this calculation
contract. It cannot certify address placement, minimum SyncManager lengths,
object mappings, throughput or latency.

The [read-only SPI probe](host-probe.md) checks host identity.
[Compatibility startup](architecture.md#compatibility-startup) then
issues CSR commands to validate the core. Preserve the difference
between a read-only probe and commands that can leave work in progress.

The [FIFO](architecture.md#compatibility-fifo-control) can grant 64 bytes
of payload. A 64-byte SPI exchange also needs room for its header.
[Buffer tests](../tests/test_buffer_handoff.cpp) exercise handoff across
multiple commands. Even a complete transfer leaves sample freshness and
output authority with the [application](architecture.md#integrating-a-measurement-node).
