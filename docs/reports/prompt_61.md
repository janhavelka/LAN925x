# Prompt 61 — Add the Beckhoff SPI transport for PDI 0x05

Status: COMPLETE
Revision: b31e67e9d7307885c3cf0e21adb2e319432b7afa
Output: beckhoff-spi
Checks: PASS

## Evidence

The independent review covered both commits since the [prompt 60](prompt_60.md)
base `b4e4a1bbc6b5d69a49d28e3992e570da9bafa359`. The initial transport
and package inputs landed in `b593afd`. The checkpoint above includes
the Beckhoff-only feature gate, fixture wrapper, size check and extended
wire tests. The checkout was clean with no later commits. All 39 recorded
input hashes matched. Reviewed the [direct parity producer](prompt_53.md)
and tested the checkpoint plus the following repairs.

### Independent findings and repairs

- The first nonblocking startup step sent two commands. Discovery now
  yields after the single `0140` read, with its own address, phase and AL
  sample. The next step retains the full BYTE_TEST poll budget. A wrong
  host revision previously returned a valid-looking event sample. Failed
  identification now withholds it. A successful IRQ snapshot reports all
  three earlier AL bytes separately from the INT_STS payload.
- Wake routing treated nonzero clock modes as enabled WAIT_ACK. On both
  parts, table 3-7 p. 24 disables WAIT_ACK on Beckhoff SPI. Checked PME
  routing on pp. 52 and 58. All four modes now allow the free pad while
  refusing a declared conflict before CS.
- With the direct-rate option enabled, a WAIT_ACK pin could alias CS
  and reconfigure it as an input. The [example](../../examples/esp_idf_bringup/main/Port.h)
  now refuses any WAIT_ACK assignment for this PDI. It also rejects
  13,333,000 Hz, which could pass the truncated kHz comparison with an
  actual divider of six from 80 MHz. Checked the S3 APB source in
  `soc/clk_tree_defs.h` and `soc/soc.h`, integer dividers in
  `hal/spi_ll.h` and `spi_device_get_actual_freq` in `spi_master.c`.
  The probe requires exact whole-kHz divisors and verifies the readback.
- A valid Beckhoff declaration could enter the Microchip exerciser,
  including its raw frame mode. Fixture admission now keeps these modes
  offline for `0x05`. The separate explicit probe still works in all
  four modes in the polling adapter simulation.

The pre-repair failures are in `before-beckhoff.log`, `before-idf_port.log`
and `before-exerciser.log` in the audit directory below.

### Source review

Verified the local Microchip PDF hashes. DS00003421B pp. 267–268, 311,
315 and 327 and DS00003422B pp. 288–289, 332, 336 and 349 identify the
EEPROM-configured `0x05` interface, `0x0150` mode bits 1:0, CS polarity
bit 4 and data-out sample bit 5, and the Beckhoff layout of `0x030E`.
The error byte records command bits 2:1, continued or missing read
termination, a busy read and clocks modulo eight. LAN9252's PDI table,
DS00001909A p. 242, excludes `0x05`. Table 13-2 on pp. 368 and 390
respectively confirms direct mapping on LAN9253/54. The system DWORD
offsets and 8 KiB process RAM bounds follow that map.

The [ET1100 v2.1 original](../reference/README.md#standards-changes-and-scope),
section III §6.3, printed pp. III-55–III-62, was unavailable in the offline
cache. The shipped framing is source-unverified under prompt 61's fallback.
The comparison still needs to check all of these transcribed values against
the original.

- A12–A5 in byte one, A4–A0 in byte two, and the three command bits in
  byte two. Extension command `110` adds A15–A13, the actual command and
  two zero bits in byte three. The first extension boundary is `0x2000`.
- Commands `000`, `010`, `011` and `100` for no operation, read, read with
  wait and write. The `FF` wait byte, `FF` on the final read data byte,
  and low MOSI on preceding data bytes govern read prefetch.
- Address-phase returns from `0x0220` through `0x0222` are earlier AL
  event observations. The pre-clock status level needs independent sampling.
  The driver uses the passive `0x030E` diagnostic path.
- After a faulty transaction, register writes are discarded, process RAM
  bytes can still change, and the `0x030D` counter increments. The model
  checks this behavior together with Microchip's error layout.
- The assumed ET1100 limits are 20 MHz, 240 ns from address to read data
  without a wait byte, and 240 ns inactive CS for accesses shorter than two
  bytes or 15 ns otherwise. The implementation uses one wait byte and a
  conservative 240 ns minimum inactive interval for every frame. At
  20 MHz the wait byte clocks for 400 ns. The example inserts 1 µs of
  inactive time and requires the normal sample setting.

### Wire and recovery review

Recomputed the vectors from the fallback field table without calling the
production encoder. `0140h` gives address groups `0A` and `00`, so a
wait read begins `0A 03 FF`. `3064h` gives groups `83`, `04` and `01`,
so the prefix is `83 26 2C FF`. The last byte below the boundary gives
`FF FB FF FF` at `1FFFh`. The next read begins `00 06 2C FF` at `2000h`.
The model decodes captured streams independently, including bad termination,
busy and incomplete-byte cases. Parity compares direct-map system and core
values, destructive AL acknowledgement, masked writes and upper RAM buffer
handoffs with Microchip `0x82`, on both supported parts. The shared
exercise also compares pending timer interrupts, FMMU values, a latched
64-bit system time, MI reads and release, and the final eight-byte EEPROM
window. The stack replay with a 64-byte port used three CS assertions for
16 bytes in and 112 bytes out on both maps. Beckhoff used 19, 64 and
52 wire bytes (135 total) versus 139 on `0x82`. The write headers are
`89 84` at `1130h` and `8B 74` at `116Eh`.

The model retained one timestamp latch and returned no sample after a
lost upper DWORD. A write crossing `2FFFh` was refused before CS. Cutting
`7F F6 30 39 C5` after four bytes at `2FFEh` changed just the first RAM
byte. The result reported zero confirmed and two possible bytes without
replay. A simulated chip reset sent three `02 0C` key frames, then
observed the 80 ms hold, ignored cycle, signature and READY. Only fresh
startup in the next generation restored access.

A wrong board configuration can stop before CS. A wrong loaded PDI stops
after the read of `0x0140`. Wrong `0x0150` settings stop startup at that
register. The host vectors preserve short, lost, late and reset observations
and independent cleanup status. Losing the final extended-window reply
leaves one confirmed byte, a possible close and a possible write. The fake
network peer can read the entire committed mailbox. The stopped operation
cannot replay it. Follow the [recovery table](../architecture.md#recovery)
for missing data, possible register or RAM writes, uncertain buffer ownership
and failed CS release. No CSR or FIFO engine is started. Restore bus ownership
and reconcile possible effects before a new startup. The independent model
binding remains usable after the first binding faults.

### Local verification

- Strict GCC C++17 Release passed 64/64 default, 64/64 Beckhoff-only and
  65/65 all-feature CTest suites, with assertions active. All-feature Debug
  passed 65/65 with trapping UBSan and libstdc++ assertions. The replay used
  a local anonymous-pipe adapter and console Python. Windows named-pipe
  behavior remains unverified. Archive inspection checked imports and
  writable storage and reviewed two compiler-emitted local lambdas. The
  default archive contains no Beckhoff executor. All 867 inventory part
  variants reconciled in each build. The final partial-write and upper
  bound vectors passed a further focused rerun in all four builds.
- PlatformIO Core and the pinned IDF Component Manager each packed and
  extracted 92 verified files. Eight MinGW consumer builds covered both
  packages, exported targets and source lists, with default options and
  with both SPI extensions enabled. The enabled clients ran the Beckhoff
  and `0x82` parity vectors. Each build resolved all 69 expected compiler
  dependencies to its extraction. The omitted client, default standalone
  clients and isolated header checks passed. The earlier PlatformIO native
  attempt failed while unpacking
  SCons. The independent replay used the already installed SCons 4.11.1
  package and passed the native 112-byte measurement example offline.
- Built and linked the ESP32-S3 polling example with the feature off and
  with a synthetic Beckhoff board declaration. Each image compiled all 55
  component units from the verified extraction with Xtensa GCC 15.2.0.
  Both image and link-map checks passed. The Beckhoff executable links the
  polling port and Beckhoff executor. The pinned v6.1.1 wrapper could not
  activate because `esp-clangd` is missing. Target builds used the retained
  SDK configuration, archives and linker inputs from the same pinned SDK
  revision `051e4c4eb20346e043cdd47bc388fde75ff8af63`. The two example
  CMake files and `sdkconfig.defaults` matched the retained inputs. Compiler dependencies
  confirmed the selected board and current extracted headers. Fresh SDK
  configuration remains unverified.
- Repository metadata, 21 repository tests, 21 inventory rejection tests,
  prompt validation, whitespace and 32 cached reference hashes passed.
  Logs, JUnit XML, package extractions and target images are under
  `C:/esp/build/p61/audit61`. The review was performed in this session without
  delegation. Prompt 62 is next. AgentCore owns Git writes and publication.

### Scope and remaining evidence

The offline case is `ctest --output-on-failure --no-tests=error -R ^beckhoff-spi$`
in an enabled host build. The ESP32-S3 example exposes `probe` only after
an explicit board declaration. No live fixture console case was added here.
[Case 82](../prompts/94_case-82-beckhoff-capture.md) requires an admitted `0x05` board,
its EEPROM image, qualified sampling and CS timing, and a trace before its
measurement commands can be enabled. No electrical, interoperability or
conformance result is claimed. Hosted CI and its GCC, Clang, sanitizer,
package, Arduino and ESP-IDF jobs are deferred and unverified.
