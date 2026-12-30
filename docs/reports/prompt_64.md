# Prompt 64 — Verify the complete library with every optional function

Status: COMPLETE
Revision: 5502750f037dba034d31898aa1b5deeb13901321
Output: complete-evidence
Checks: PASS

## Evidence

## Inventory and scope

The independent review checked the revision above, the implementation at
`5be5ef0ac4a5d85f9ff8b8508bd24ac9035c5fdc`, and the reviewed prompt 63 result
`dab2f95d24bd457995ec4e343dc985d2232420e1`. The latter revision
includes the final-fragment CSR tail reservation and the external-reset
interlock shared across the HBI bootstrap and loaded endpoints. The option
and sanitizer runs include both repairs. This resumption updates the evidence
and status records. The [chip inventory](../reference/chip-inventory.json)
is the operations list. The default profile leaves 374 optional variants
open. The all-feature results account for all 867 variants across 309 rows.

| Part | Operations | Observations | Refusals | Silicon exclusions | Board | Peer | Open |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| LAN9252 | 134 | 92 | 7 | 16 | 8 | 2 | 0 |
| LAN9253 | 168 | 101 | 7 | 16 | 8 | 2 | 0 |
| LAN9254 | 172 | 101 | 7 | 16 | 8 | 2 | 0 |

- The inventory checker now requires a driver test for every operation,
  observation and refusal. The checker also verifies the bench case mapping
  for all applicable rows. Board and peer rows carry explicit cases. The HBI
  startup and GPIO tests provide explicit evidence for 0150h and 0152h.
- Added a standalone read of ASIC Configuration at 0142h, masking everything
  outside `8080h` on LAN9252 and `C0C0h` on LAN9253/54. See DS00001909A
  §12.8 pp. 201–202 and §12.14.26 p. 244, DS00003421B §11.16.27 p. 313
  and DS00003422B §11.16.27 p. 334. The LAN9252
  table lists bit 7 individually despite an overlapping reserved range. Its
  EEPROM configuration table gives the same function for that bit. The exact
  two-byte read vectors cover returned values and the LED path still checks
  the unmasked reply, including its floating-bus guard.
- Standalone acceptance checks first-and-alone headers, the existing independent
  controller faults, caller storage budgets and the no-library client. The
  all-option package mode also links an external Beckhoff caller and verifies
  pre-I/O refusal when its callbacks are missing.
- `DIRECT_RATES` now requires `DIRECT_SPI` at compile time. `PHY_EEE_WRITE`
  requires `PHY_MMD`. A one-option build selects only that option. The two
  dependent options also run with their minimal prerequisite enabled.

## Local checks

Audit artifacts are under `C:/esp/build/p64/audit`. The 23 Release
profiles include the default build, all options with console maintenance,
console maintenance alone and each of the 20 library options.
`DIRECT_RATES` and `PHY_EEE_WRITE`
each have a negative build with the feature alone and a positive build with
its prerequisite. The negative builds fail at the two `Capabilities.h`
diagnostics. The builds used GCC 15.1, strict C++17 and warnings as errors
with RTTI and exceptions disabled. The all-feature Debug pass used trapping
UBSan and `_GLIBCXX_ASSERTIONS`.

- The Release profiles cover 66 CTest suites each, or 67 with `MULTI_LANE`.
  The all-feature UBSan profile covers 67. `matrix.log` and the per-profile
  JUnit files record the full runs, including the fixture runner in every
  profile. The clock-control fixture replay passed with the final report
  and index metadata. The simulated console used console Python 3.12 and
  the local anonymous-pipe adapter. The Windows named-pipe backend remains
  unverified.
- The all-feature Release and UBSan inventory reconciliations both account
  for 867 variants and reproduce the 819 applicable bench mappings from
  the checked-in inventory. The budget example passed
  throughout, including the 592 B and 640 B LAN9253 layouts. In a separate
  default build, omitting 29 guarded source files left 27 byte-identical
  archive members with equal section sizes and symbols. The archives were
  358,086 and 342,254 B. Omitted members contained 2,320 B of compiler
  metadata and archive overhead accounts for the rest of the difference.
  Both imported only `abort`. See `omit.log`.
- In a disposable copy, removed the Beckhoff SPI implementation and its
  `beckhoff-spi` suite registration. The reduced archive built without
  that transport. The exact suite-name delta was `beckhoff-spi` and the
  unchanged inventory rejected `PDI:0x05` for lacking its passing result.
  See `negative.log`.
- PlatformIO Core and the ESP-IDF 6.1.1 Component Manager each verified a
  93-file archive. Both extractions passed first-and-alone header builds,
  exported CMake target and direct source consumers, with all 20 feature
  definitions verified in the enabled builds. Both modes also passed with
  features off. The compiler dependencies led to the extracted inputs.
  The final extractions match the checkout, with equivalent serialized IDF
  manifests. The prior consumer builds differ from the final extractions
  only in README text. The consumer tests and enabled and omitted clients
  were rerun. The all-option client measured 344 B for `Controller` and
  1,856 B for its largest checked optional workspace. The feature-off
  client measured 128 B and 1,680 B for the largest checked workspace.
  The all-option archives imported `abort`, `memcpy`, `memmove` and
  `memset`. The default archives imported only `abort`. The archive
  audit found no writable objects. The audit repeated the consumer and
  client runs and verified the retained package inputs in `packages.log`.
- The all-option host console script completed `free-run` and
  `scratch` on the LAN9252 compatibility model and `events` and `eeprom`
  on the LAN9254 direct model. The JSONL records contain model identity,
  startup, bounded requests and simulated outcomes. The registered
  `console_transcript`, `portable_independent`, `portable_refusal` and
  `portable_release` suites passed in the full matrix. See `console.log`
  and the simulated JSONL records.
- Repository integrity, 21 repository tests, inventory rejection tests,
  prompt metadata, whitespace and 32 cached reference fingerprints passed.

## Public ownership review

Reviewed the public configuration, ports, controller operations and result
types against the [ownership contract](../architecture.md#what-belongs-in-this-repository)
and the [standalone baseline](prompt_39.md#public-ownership-review).

| Surface | Decision and reason |
| --- | --- |
| Profiles, startup recipes and capability planners | Keep explicit part, revision, PDI, EEPROM, timing, strap and port declarations. Configuration codecs inspect caller data and return words. Product identity, SII content and the target clock budget belong to the consumer. |
| Controller, sessions and recovery | Keep fixed per-controller state and caller-owned workspaces. Synchronous wrappers poll only while their operation is pending within its budget. The owner schedules calls, restores the bus and decides whether to retry. An unresolved side effect needs explicit recovery. |
| Optional SPI, lanes, WAIT_ACK and parallel endpoints | Keep bounded callback contracts and exact converted spans. Actual peripheral programming, bus serialization, clocks, pins, capture and reset remain with the adapter. Early event bytes are observations. |
| EEPROM emulation and external EEPROM actions | Keep one explicit request, supply and verification per service step. The caller owns backing storage, permitted writes and whether to return an error. Readiness is earned again after a generation change or uncertain handoff. |
| AL, RAM buffers, mapping, timers, DC, IRQ and pins | Keep byte windows, guard reads, given masks and result effects. The peer or stack owns mapping, protocol state and acknowledgement policy. The application owns publication, freshness, command permissions and scheduling. |
| PHY, wake, test controls and power | Keep bounded chip actions with declared routes, preconditions and permission. The consumer chooses when disruption or standby is permitted and supplies board-specific restoration. |
| Console, fakes, replay, SDK ports and fixtures | Keep those in examples, tests and tools. Package archive, dependency and import checks cover the portable C++ library boundary. |

## First use of an optional interface

Walked through a LAN9253 Beckhoff `0x05` binding with an external EEPROM using
the public headers and extracted target. Enable `LAN925X_ENABLE_BECKHOFF_SPI`,
use the same definitions in the consumer and library, declare `SpiPdi::Beckhoff`
and populate `SpiPort::beckhoff` and `StartupBoard::spiConfiguration`. The latter
is the loaded mode, CS polarity and data-out sample policy encoded at 0150h.
The extracted client compiles those declarations and calls `startup` with
no transfer callbacks. This exercises the configuration path with zero CS
attempts. The registered Beckhoff tests exercise accepted fake frames.

The integration guide gives the definitions for source-list and PlatformIO
builds, and the Beckhoff section shows how to derive 0150h from the port
settings. The first-use walkthrough still requires these external inputs.

| Integration step | Input the firmware author must obtain |
| --- | --- |
| Declare the part and board | Fitted silicon revision, expected product revision, CHIP_MODE, EEPROM address width and the actual EEPROM image. Obtain these from the assembly and provisioning records. |
| Configure the peripheral and pins | Board pin routing, electrical limits and the peripheral's actual clock. Read the loaded SPI mode, sampling and CS polarity from the image. |
| Supply callbacks and budget | Measure the configured CS inactive interval and transfer latency. The firmware supplies a monotonic timebase, reset generation and dispatch budget. Consult the target SDK or peripheral manual for bus configuration and completion behavior. |
| Qualify the route | Case 82 measures the declared settings. The original ET1100 framing comparison is pending. |

## Bench measurements

The following handoff groups physical and peer questions from the inventory
and [coverage map](../prompts/COVERAGE.md). The all-feature standalone check
writes the name and case numbers for each of the 819 applicable inventory
variants into `coverage.csv`. The inventory retains the mapping used to
generate the CSV. The other
48 variants have silicon exclusions. Each case applies to its declared part,
revision, board, image, port and mode. Measurements are pending.

| Bench case | Operations and remaining question |
| --- | --- |
| [65](../prompts/94_case-65-fixture-admission.md), [66](../prompts/94_case-66-wire-capture.md) | Fixture rails, POR/RST#, pin admission, straps, routed ports and host probe. Do BYTE_TEST and ID_REV agree with the declared part and actual READ/FASTREAD wire margin, duty cycle, CS times and dummy counts? |
| [67](../prompts/94_case-67-startup-capture.md) | External EEPROM boot, configuration codec, passive 0142h and the other loaded configuration, protection and resource observations. Does silicon load the intended values and distinguish pending, invalid and complete configurations? |
| [68](../prompts/94_case-68-ram-capture.md) | User RAM and compatibility FIFO reads, writes, spans and abort. Do credits, unaligned ends and sentinels match an independent path? Does 53/54 upper-window addressing alias at 2000h and can a fault be retired without replay? |
| [69](../prompts/94_case-69-manager-capture.md) | Checked stack spans, link/AL control and status, alias, FMMU, SyncManager control and activation, buffer handoff and watchpoint effects. Do network state, mapping, first/last byte, mailbox repeat and producer ownership match the recorded generation? |
| [70](../prompts/94_case-70-interrupt-capture.md) | IRQ electrical modes, enables, acknowledgement, software IRQ, isolated IRQ clock output, AL/ECAT event sampling and AL service, process/PDI watchdog effects. Which sources drive the pin and when do they assert, clear and expire? |
| [71](../prompts/94_case-71-clock-capture.md) | DC snapshots, 53/54 clock adjustments, SYNC next/acknowledge/cycle/activation and optional 64-bit start, and LATCH edge setup/status/consume. Do device time and captured edges agree across wrap, and what is the write and acknowledgement behavior under peer control? |
| [72](../prompts/94_case-72-services-capture.md) | FREE_RUN/GPT, GPIO and LED including mux and polarity, MI ownership and consuming PHY status/interrupt reads, link/error counters, and external EEPROM read with assignment. Do the elapsed intervals, driven levels, latched sources and approved command rights agree with the external fixtures and reader? |
| [73](../prompts/94_case-73-load-recovery.md), [74](../prompts/94_case-74-profile-evidence.md) | Diagnostic, PDI error, reset and recovery paths under load. Which chip, digital, EtherCAT, PHY, peer and external reset actions retain state or resample straps, what latency is measured, and which one exact compatibility profile earns a qualification record? |
| [75](../prompts/94_case-75-phy-capture.md) | Forced mode, loopback, TDR, PHY isolation/power, identifier replacement, alternate interrupt mode and disputed flags, and signal quality preparation/capture/read. Do link changes, cancellation, results, restoration and the companion port match the source rules? Signal quality requires Microchip confirmation of PHY_TSTWRITE before any measurement. |
| [76](../prompts/94_case-76-eeprom-capture.md) | External EEPROM single-word write, busy/ownership and reload. Does silicon grant the disputed PDI commands and preserve the original word and configuration on restoration? |
| [77](../prompts/94_case-77-wake-capture.md) | MMD access and defaults, EDPD/EEE, power selection and sleep/core enable, wake configuration/cause/acknowledgement, PME routes and CLK_25. Which events wake each state, what register access works, and when are clocks, link and controller readiness restored? |
| [78](../prompts/94_case-78-direct-capture.md), [79](../prompts/94_case-79-rates-capture.md) | Static 82h startup and direct system/core/RAM, long transfers, higher rates, SETCFG and timed or WAIT_ACK segments. Do framing signals, early status/events, last-byte effects and recovery agree at the measured limits? |
| [80](../prompts/94_case-80-lanes-capture.md) | Dual, quad and SQI on supported maps, lane transitions and recovery to serial. Do phase widths, lane order, dummy cycles and both drive directions agree with the wire contract? |
| [81](../prompts/94_case-81-parallel-capture.md) | Compatible and direct HBI, indexed/byte-enable and multiplexed/demultiplexed profiles, fixed waits/WAIT_ACK, serial-mode transition, ESP32-S3 dual-ALE adapter and native RAM. Do timing, byte lanes, turnaround, counter recovery and external reset match the declared part and adapter? Each other wiring needs its own profile. |
| [82](../prompts/94_case-82-beckhoff-capture.md) | 05h probe, startup, direct map, event bytes, transfers and recovery. Confirm address, wait and final byte against the ET1100 original and measure actual clock, sample, CS polarity and inactive interval. |
| [83](../prompts/94_case-83-emulation-capture.md) | Six emulated bootstrap selectors and loaded-interface handoff, runtime read/write/reload, error/expiry/reset. Measure pre-READY access, the final data write and CSR tail, 0508h upper bits, and peer behavior when the host pauses. Each selector needs its own profile. |
| [84](../prompts/94_case-84-digital-capture.md), [85](../prompts/94_case-85-board-options.md) | Network-only digital I/O, pin polarity/direction, third-port MII routing, copper/fiber media and JTAG/test pins. Do the peer image and the physical connections implement the intended routing on the selected package? |

The retained ESP32-S3 compile-only evidence in `C:/esp/build/p64/xtensa.log` used the pinned
ESP-IDF v6.1.1 configuration and linker inputs to build all 56 component
units and link declared and all-feature Beckhoff bring-up images. This
verified those build inputs. The audit checked the extracted sources,
board declarations, SDK revision and link maps in `xtensa-inputs.log`.
Fresh ESP-IDF configuration, Arduino target
builds, local Clang and AddressSanitizer remain unverified for this stage.
Hosted CI is deferred, including host, package, Arduino and ESP-IDF jobs.
Physical qualification, external interoperability and conformance remain
unverified. Merge and release checks stay in force.
