# Prompt 6 — Share system register framing and timing checks

Status: PARTIAL
Revision: 1ebfa51be40aeb2fa9b1f07e4bfb1cd6f014f83b
Output: host-frames
Checks: PASS

## Evidence

Phase b started on clean main at the revision above, equal to origin/main
at dispatch. The prompt checker selected 6. The driver and public headers
still matched [prompt 4](prompt_4.md) at `0b10fc38`. Only the ledger,
index and report changed since [prompt 5](prompt_5.md) at `e7ff1cef`.
PASS covers the focused checks on the working changes below. The wrapper
checkpoint receipt, phase c review and clean acceptance remain pending.

### Changes on this base

- [SystemAccess.h](../../src/SystemAccess.h) defines a private interface
  for one typed, aligned system DWORD at a time. [SystemAccess.cpp](../../src/SystemAccess.cpp)
  implements it for four-wire SPI with external EEPROM and reset dummy
  counts. Each call uses at most one exchange. A failed operation stays
  closed. The enclosing operation owns field permissions and engine state.
  No general write entry point was added to the public API.
- [HostProbe.cpp](../../src/HostProbe.cpp) uses reads only. The profile,
  exclusive deadline, cumulative wire reservation, maximum of twice the
  poll limit plus one, and [two fault priorities](../host-probe.md#concurrent-faults-and-progress)
  are preserved. No public header changed. The new source and private
  headers are in the [source list](../../cmake/LAN925xSources.cmake),
  CMake target and both package manifests.
- [SystemTiming.h](../../src/SystemTiming.h) uses the register selectors
  across both maps. The default 45 ns after a write conservatively covers
  any affected read. Eleven specific write pairs and the read FIFO to
  read command pair override the defaults. The interval calculator floors
  whole-clock time in nanoseconds using a 64-bit product. The four-wire
  path needs no runtime gap tracking.
- [ChipModel.h](../../tests/support/ChipModel.h) supplies optional address
  and first dummy output. [system_frames](../../tests/test_system_access.cpp)
  exercises the private interface and models INT_EN mask storage. The
  [inventory](../reference/chip-inventory.json) links the five owned rows
  to registered tests. Addressing coverage here is fixed-address single
  DWORD only. Bursts, progression and direct core timing remain separate.

### Independent derivation

All 32 cached PDFs verified offline. Pages below refer to the
[primary editions](../reference/README.md).

| Check | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pin mux, system map and INT_EN | 12–16, 34, 61 | 13–14, 42, 67 | 13–15, 42, 67 |
| READ, FASTREAD and WRITE | 106–108, 113, figures 10-4/5/11 | 146–147, 152–153, 160–161, figures 9-6/7/13 | 167–168, 173–174, 181–182, figures 9-6/7/13 |
| Optional output and upper system window | Unavailable | 66, 166, 323–324 | 66, 187, 345–346 |
| Tables 5-2/3 and pin timing | 35–36, 119 notes 3–5 | 43–44, 178 notes 11–12 | 43–44, 199 notes 11–12 |

The independent INT_EN example writes `4C0A0001`. Its four payload bytes
are `01 00 0A 4C`. The two direct maps use `02 30 5C 01 00 0A 4C`,
`03 30 5C 00 00 00 FF` and `0B 30 5C 04 00 00 00 00 00`. Compatibility
uses high address byte `00`. LAN9252 also uses zero for the last READ
input and omits the FASTREAD length. On 53/54 the configured address
sample `53 59` gives `5953`. The packed status `4B` occupies the dummy
after length. Both samples precede data and require a successful transfer.

The longest wait is 180 ns from writing INT_STS to reading IRQ_CFG.
At 80 MHz, 50 ns inactive plus 24 serial clocks gives 350 ns. Six clocks
with the same idle time give only 125 ns. The [timing guide](../spi.md#pin-and-register-timing)
distinguishes the board owner's certified sampling limit from these waits.
The direct system window still requires the initial dummy clocks.

### Phase b checks and corrections

- Two parallel read-only reviews independently checked sources and rights,
  wire vectors, waits and legacy results. One identified reserved and
  emulation bits in the test stimulus. The corrected values above exclude
  them. The other found the model dropped the first AL byte on CS rise
  after 16 clocks (opcode and first address byte). All 40
  affected cases failed before the fix. The model now records the shifted
  prefix while the executor discards every failed sample.
- Strict GCC 15.1.0 C++17 Debug with workflow warnings, exceptions and
  RTTI disabled, UBSan traps and libstdc++ assertions passed all eight
  CTest suites. The inventory self-test passed with 309 rows, 122 selectors
  and 11 rejected mutations. The unchanged read-only probe suite passed.
  Separate prior regression harnesses passed 1,177,250 probe failure cases
  and the maximum poll run of 131,071 exchanges and 1,179,639 bytes each way.
- All five maps at 20, 30, 30.000001, 40 and 80 MHz used synthetic
  revision `1234`. Checks covered complete MOSI and MISO, 377 early cuts,
  clock and route refusals, omitted dummy after long idle, and all 13 waits
  below, at and above threshold. In isolated copies, reversing write bytes
  failed all 25 complete wire comparisons and a 351 ns wait failed compilation.
- Refusal before CS leaves no device effect. Short transfer, lost reply,
  late return, reset, failed release and unknown progress exercise possible
  writes without replay. Restore ownership for `busNotReleased` and
  verify state for `writePossiblyCommitted`, including possible direct
  DWORD corruption. No retained transfer, CSR, FIFO or buffer obligations
  arise in these INT_EN cases. The recovery table belongs to prompt 14.
- Each archive verified 30 files. PlatformIO native 1.2.1 passed with
  managed Core 6.2.0 and isolated 6.1.19. Both extracted CMake consumer
  modes passed. The frame suite and positional probe caller passed against
  all three extractions with optimization, NDEBUG and UBSan.
  The separate ESP32-S3 example built against the extracted component
  with Xtensa GCC 15.2.0. SDK activation via `idf.cmd` could not access
  esp-clangd. The same 6.1.1 SDK built through its environment helper
  and `idf.py` with process-local paths. SDK HEAD matched pin `051e4c4`
  despite Git ownership warnings.

Hosted GCC, Clang, sanitizer, package and ESP32-S3 jobs remain deferred.
No local Clang or ASan run, hardware access, sampling qualification,
interoperability or conformance evidence. Wire measurements await prompt 66.
