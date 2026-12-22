# LAN925x foundation audit

Reviewed on 2026-12-21 against [93017de](https://github.com/janhavelka/LAN925x/commit/93017de3432392ece2a28a5e3c7a5518fae1096c).
The baseline had two portable source files, a public umbrella header,
seven [decisions](decisions.md) and a [nine-stage plan](https://github.com/janhavelka/LAN925x/tree/93017de3432392ece2a28a5e3c7a5518fae1096c/docs/prompts).
The useful boundary is a chip library that a measurement service can select
without inheriting a task, bus, stack or product data model.

## Findings and disposition

| Priority | Finding at the reviewed revision | Resolution and remaining proof |
| --- | --- | --- |
| High | The startup sequence mixed read-only discovery with indirect reads that require writing the host command register. | [Separate the probe from core validation](spi.md#cold-start-and-register-spaces). Require a trace with zero writes in stage 2, then only approved validation commands in [compatibility validation](prompts/11_verify-compatibility.md) before opening normal access. |
| High | A process image, a FIFO credit window and an adapter call have different limits. A 64-byte call cannot hold a 64-byte payload plus its SPI header. | [Specify all three limits](architecture.md#driver-contract-for-later-stages). The local copy example exercises short reads and generation changes. The [FIFO](prompts/18_pram-engine.md) and [handoff](prompts/21_buffer-handoff.md) stages need real command vectors and failure injection. |
| High | An application can repeat an old measurement while exchange continues. A successful transfer alone gives no sample age or output authority. | Preserve source identity and expiry at the application boundary. [Test stalled acquisition and recovery](verification.md#optional-external-interoperability) even when the link stays up. |
| Medium | A general board recommendation favored direct access. A first compatibility-mode sensor should be independently usable. | Keep LAN9252 plus external EEPROM and 0x80 first for driver verification. Leave board choice open, retain 53/54 profiles and qualify 0x82 separately. |
| Medium | CI compiled only the checkout. Two identical lists could pass even if the IDF exclusion key disappeared. | Check the manifest structure and [real archives](../scripts/check_package.py), including deliberately unlisted files. Build an isolated consumer, with a different component directory name. |
| Medium | Consumers lacked a supported source list, version identity and independent header checks. | Use [one source list](../cmake/LAN925xSources.cmake), [checked-in metadata](../include/LAN925x/Version.h), separate header builds and [standalone clients](../examples/README.md). |
| Open | [LICENSE](../LICENSE) records no selected open-source license. | Keep the current terms. A peer project's license does not decide the distribution terms for this repository. |

## Review of the seven original decisions

| Decision | Disposition | What could change it |
| --- | --- | --- |
| D01 · One family library | Keep one resource lookup. Separate command framing by documented part and PDI. | Add a profile only with identity, command and fault vectors for that combination. |
| D02 · Part preference | Separate the first software reference from the compact board recommendation. | Select hardware after checking the actual pin budget, board availability and measured workload. |
| D03 · Four-wire SPI and external EEPROM | Keep for first bring-up. This removes MCU EEPROM service from the startup path. | Revisit emulation after reset, error and subsequent EEPROM requests have bounded service. |
| D04 · Caller-owned C++17 core | Keep. Define limits and late completion at the adapter boundary. | A backend unable to bound or retire its calls needs separate recovery evidence before use. |
| D05 · Stack in firmware | Keep. The stack and application jointly define the device profile and own its lifecycle. | Extract an optional adapter only after two consumers demonstrate the same integration. |
| D06 · SYNC as timing reference | Keep. Identify sample origin, conversion delay and uncertainty independently of exchange cadence. | Require measured timing across modes, clock loss and reacquisition before scheduling dependent outputs. |
| D07 · Separate evidence | Keep. Pin references and distinguish simulated data, compiled firmware, bench measurements and master tests. | Recheck affected evidence after a change of part, revision, board, SDK or access mode. |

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

Introduce transport configuration and typed operation status alongside
the first scripted transport. Distinguish invalid requests, incomplete work,
native transfer errors, cleanup failures and possible side effects. Keep
calculator outcomes independent of controller health. A command table,
diagnostic CLI, board-specific backend and live fixture require actual
operations to exercise. None is needed to size RAM.

The [verification record](verification.md) distinguishes host tests, target
builds and open physical work. The later [profile review](reports/prompt_1.md) established a declaration
policy. The [implementation plan](prompts/README.md) tracks remaining
work, including board evidence for exact revisions and pin multiplexing.
