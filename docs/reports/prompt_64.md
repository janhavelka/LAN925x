# Prompt 64 — Verify the complete library with every optional function

Status: PARTIAL
Revision: dab2f95d24bd457995ec4e343dc985d2232420e1
Output: complete-evidence
Checks: NOT RUN

## Evidence

## Inventory and scope

The tested working diff starts at the reviewed prompt 63 result. The preceding
diff from `244961c3ffdbb6cf8bdcb230e1fbcbb3112afd78` includes the final-fragment
CSR tail reservation and the external-reset interlock shared across the HBI
bootstrap and loaded endpoints. The option and sanitizer runs include those
repairs. The [chip inventory](../reference/chip-inventory.json) is the operations
list. `coverage.csv` from the default standalone check keeps the optional rows
open. `complete-evidence.csv` uses all-feature JUnit results to close applicable
host rows and to retain exclusions and board or peer questions by variant.

- The inventory checker now requires a driver test for every operation,
  observation and refusal. Board and peer rows name the bench case. The HBI
  startup and GPIO tests provide explicit evidence for 0150h and 0152h.
- Added a standalone read of ASIC Configuration at 0142h, masking everything
  outside `8080h` on LAN9252 and `C0C0h` on LAN9253/54. See DS00001909A
  pp. 201–202 and 244, DS00003421B p. 313 and DS00003422B p. 334. The LAN9252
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

The integration guide now gives the definitions for source-list and PlatformIO
builds, and the Beckhoff section shows how to derive 0150h from the port
settings. A real port additionally needs the board's silicon and product
revisions, CHIP_MODE, EEPROM address width and loaded image, electrical limits
and actual SPI clock, routed pads, SPI mode, sampling and polarity, a guaranteed
CS inactive interval and callback latency, and an owner-supplied timebase and
reset generation. Those inputs come from the board design, image, adapter and
case 82 measurements. The original ET1100 framing comparison remains pending.

## Bench measurements

The following handoff groups physical and peer questions from the inventory
and [coverage map](../prompts/COVERAGE.md). Each case applies to its declared
part, revision, board, image, port and mode. No physical case was executed.

| Bench case | Operations and remaining question |
| --- | --- |
| [65](../prompts/65_fixture-admission.md), [66](../prompts/66_wire-capture.md) | Fixture rails, POR/RST#, pin admission, straps, routed ports and host probe. Do BYTE_TEST and ID_REV agree with the declared part and actual READ/FASTREAD wire margin, duty cycle, CS times and dummy counts? |
| [67](../prompts/67_startup-capture.md) | External EEPROM boot, configuration codec, passive 0142h and the other loaded configuration, protection and resource observations. Does silicon load the intended values and distinguish pending, invalid and complete configurations? |
| [68](../prompts/68_ram-capture.md) | User RAM and compatibility FIFO reads, writes, spans and abort. Do credits, unaligned ends and sentinels match an independent path? Does 53/54 upper-window addressing alias at 2000h and can a fault be retired without replay? |
| [69](../prompts/69_manager-capture.md) | Checked stack spans, link/AL control and status, alias, FMMU, SyncManager control and activation, buffer handoff and watchpoint effects. Do network state, mapping, first/last byte, mailbox repeat and producer ownership match the recorded generation? |
| [70](../prompts/70_interrupt-capture.md) | IRQ electrical modes, enables, acknowledgement, software IRQ, isolated IRQ clock output, AL/ECAT event sampling and AL service, process/PDI watchdog effects. Which sources drive the pin and when do they assert, clear and expire? |
| [71](../prompts/71_clock-capture.md) | DC snapshots, 53/54 clock adjustments, SYNC next/acknowledge/cycle/activation and optional 64-bit start, and LATCH edge setup/status/consume. Do device time and captured edges agree across wrap, and what is the write and acknowledgement behavior under peer control? |
| [72](../prompts/72_services-capture.md) | FREE_RUN/GPT, GPIO and LED including mux and polarity, MI ownership and consuming PHY status/interrupt reads, link/error counters, and external EEPROM read with assignment. Do the elapsed intervals, driven levels, latched sources and approved command rights agree with the external fixtures and reader? |
| [73](../prompts/73_load-recovery.md), [74](../prompts/74_profile-evidence.md) | Diagnostic, PDI error, reset and recovery paths under load. Which chip, digital, EtherCAT, PHY, peer and external reset actions retain state or resample straps, what latency is measured, and which one exact compatibility profile earns a qualification record? |
| [75](../prompts/75_phy-capture.md) | Forced mode, loopback, TDR, PHY isolation/power, identifier replacement, alternate interrupt mode and disputed flags, and signal quality preparation/capture/read. Do link changes, cancellation, results, restoration and the companion port match the source rules? Signal quality requires Microchip confirmation of PHY_TSTWRITE before any measurement. |
| [76](../prompts/76_eeprom-capture.md) | External EEPROM single-word write, busy/ownership and reload. Does silicon grant the disputed PDI commands and preserve the original word and configuration on restoration? |
| [77](../prompts/77_wake-capture.md) | MMD access and defaults, EDPD/EEE, power selection and sleep/core enable, wake configuration/cause/acknowledgement, PME routes and CLK_25. Which events wake each state, what register access works, and when are clocks, link and controller readiness restored? |
| [78](../prompts/78_direct-capture.md), [79](../prompts/79_rates-capture.md) | Static 82h startup and direct system/core/RAM, long transfers, higher rates, SETCFG and timed or WAIT_ACK segments. Do framing signals, early status/events, last-byte effects and recovery agree at the measured limits? |
| [80](../prompts/80_lanes-capture.md) | Dual, quad and SQI on supported maps, lane transitions and recovery to serial. Do phase widths, lane order, dummy cycles and both drive directions agree with the wire contract? |
| [81](../prompts/81_parallel-capture.md) | Compatible and direct HBI, indexed/byte-enable and multiplexed/demultiplexed profiles, fixed waits/WAIT_ACK, serial-mode transition, ESP32-S3 dual-ALE adapter and native RAM. Do timing, byte lanes, turnaround, counter recovery and external reset match the declared part and adapter? Each other wiring needs its own profile. |
| [82](../prompts/82_beckhoff-capture.md) | 05h probe, startup, direct map, event bytes, transfers and recovery. Confirm address, wait and final byte against the ET1100 original and measure actual clock, sample, CS polarity and inactive interval. |
| [83](../prompts/83_emulation-capture.md) | Six emulated bootstrap selectors and loaded-interface handoff, runtime read/write/reload, error/expiry/reset. Measure pre-READY access, the final data write and CSR tail, 0508h upper bits, and peer behavior when the host pauses. Each selector needs its own profile. |
| [84](../prompts/84_digital-capture.md), [85](../prompts/85_board-options.md) | Network-only digital I/O, pin polarity/direction, third-port MII routing, copper/fiber media and JTAG/test pins. Do the peer image and the physical connections implement the intended routing on the selected package? |

Hosted CI jobs, physical qualification, external interoperability and
conformance remain unverified. Merge and release checks stay in force.
