# Prompt 61 — Add the Beckhoff SPI transport for PDI 0x05

Status: COMPLETE
Revision: b593afdb8ef828ddb57d87697b39bed2b7ff936f
Output: beckhoff-spi
Checks: PASS

## Evidence

The checkpoint contains the transport, direct-map dispatch, package inputs,
example selection and initial host vectors. Its parent is the reviewed
[prompt 60](prompt_60.md) revision `b4e4a1bbc6b5d69a49d28e3992e570da9bafa359`.
The continuation checked the clean checkpoint and the [direct parity
producer](prompt_53.md), then tested the checkpoint plus the working-tree
repairs. The Beckhoff-only build preserves the `0x82` access refusals. Failed
startup suppresses its event sample. The example verifies the actual clock
at the SDK's kHz resolution. The fixture wrapper preserves the Beckhoff
port declaration and the size check accounts for its two copies.

### Source review

Verified the local Microchip PDF hashes. DS00003421B pp. 267–268, 311,
315 and 327 and DS00003422B pp. 288–289, 332, 336 and 349 identify the
EEPROM-configured `0x05` interface, `0x0150` mode bits 1:0, CS polarity
bit 4 and data-out sample bit 5, and the Beckhoff layout of `0x030E`.
The error byte records command bits 2:1, continued or missing read
termination, a busy read and clocks modulo eight. LAN9252's PDI table,
DS00001909A p. 242, excludes `0x05`. The system DWORD offsets and 8 KiB
process RAM bounds follow the existing direct map.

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
handoffs with Microchip `0x82`, on both supported parts.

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
  default archive contains no Beckhoff executor.
- PlatformIO Core and the pinned IDF Component Manager each packed and
  extracted 92 verified files. MinGW exported-target and source-list
  consumers passed against both extractions, including the Beckhoff and
  `0x82` parity vectors. Compiler dependencies resolved to the intended
  extraction. The separate PlatformIO native run requested an unavailable
  SCons package and stopped while unpacking it. The CMake consumers ran
  directly against the verified package files.
- Built and linked the ESP32-S3 polling example with the feature off and
  with a synthetic Beckhoff board declaration. Each image compiled all 55
  component units from the verified extraction with Xtensa GCC 15.2.0.
  Both image and link-map checks passed. The Beckhoff executable links the
  polling port and Beckhoff executor. The pinned v6.1.1 wrapper could not
  activate because `esp-clangd` is missing. Target builds used the retained
  SDK configuration, archives and linker inputs from the same pinned SDK
  revision. Fresh SDK configuration remains unverified.
- Repository metadata, 21 repository tests, inventory rejection tests,
  prompt validation, whitespace and 32 cached reference hashes passed.
  Logs, JUnit XML, package extractions and target images are under
  `C:/esp/build/p61`. The review was performed in this session without
  delegation. AgentCore owns Git writes and publication.

### Scope and remaining evidence

The offline case is `ctest --output-on-failure --no-tests=error -R ^beckhoff-spi$`
in an enabled host build. The ESP32-S3 example exposes `probe` only after
an explicit board declaration. No live fixture console case was added here.
[Case 82](../prompts/82_beckhoff-capture.md) requires an admitted `0x05` board,
its EEPROM image, qualified sampling and CS timing, and a trace before its
measurement commands can be enabled. No electrical, interoperability or
conformance result is claimed. Hosted CI and its GCC, Clang, sanitizer,
package, Arduino and ESP-IDF jobs are deferred and unverified.
