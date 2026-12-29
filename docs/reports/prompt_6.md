# Prompt 6 — Share system register framing and timing checks

Status: COMPLETE
Revision: 611aee133f08ec7568993dedda9c7c989fdc7b93
Output: host-frames
Checks: PASS

## Evidence

Phase d accepted the clean revision above on main, equal to origin/main
at dispatch. The review covered the full diff from the phase b base
`1ebfa51be40aeb2fa9b1f07e4bfb1cd6f014f83b` through the implementation at
`de3fcc22680a0ae2d50040b7e3878e012e19f2e3` and the phase c corrections.
At that base the driver and public headers matched [prompt 4](prompt_4.md)
at `0b10fc38`. Only the ledger, index and report had changed since
[prompt 5](prompt_5.md) at `e7ff1cef`. The wrapper receipt on the phase b
working changes passed both inventory checks, whitespace, Release configure
and build, eight CTest suites, eligibility, reports and both repository
checks. The prompt checker selected 6 through phase c.

### Phase b implementation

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
| Optional output and upper system window | Unavailable | 66, 166, 315, 323–324 | 66, 187, 336, 345–346 |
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

### Phase c independent review and fixes

Two fresh parallel reviews checked the primary sources and access rights,
and independently derived wire and interval vectors. The lead checked
the cited tables, figures, timing notes, five maps, package inputs and
probe fault priorities. All 32 cached PDFs verified offline. On 53/54
PDI Configuration bit 2 enables both optional outputs. With one FASTREAD
length byte, AL low and high finish at clocks 16 and 24, and packed INT_STS
at clock 40. A cut at 16 clocks preserves only the first AL byte on the
wire. The executor publishes neither sample on failure.

- The vector review found that the reservation in `SystemAccess.cpp`
  widened the byte count after arithmetic. With 16-bit `size_t` and
  `int`, one read plus 65,535 following reads could wrap to zero.
  An isolated simulation of the old unsigned 16-bit result admitted ten
  reads at deadline equality. The executor now widens before multiplying
  and adding. Discovery reserves at most two later reads and is unchanged.
- The new `reservations` cases in `system_frames` freeze time after a
  seven-byte write. Including the write, 65,536 reads need 183,504 µs
  at 20 MHz or 104,859 µs on 52 and 117,967 µs on 53/54 at 40 MHz.
  All 20 cases rejected equality or admitted the next read with one extra
  microsecond as expected. No 16-bit target build was run.
- Following the source review, `SystemTiming.h` shares the default
  45 ns wait between the calculator and compile-time proof. Raising this
  default to 351 ns in an isolated copy failed the assertion as expected.

### Phase c checks on the corrected sources

- Strict GCC 15.1.0 C++17 Debug with the phase b warning and UBSan settings
  passed all eight suites. The inventory self-test passed again. The probe
  harnesses repeated the 1,177,250 failure trials and maximum poll counts.
  A separate UBSan harness passed 7,200 read-then-write cases on all five
  maps and rates. It varied every write cut and received prefix with reset,
  late completion and failed release. Checks covered changed AL samples,
  exact wire bytes, cumulative progress, accepted writes, possible direct
  corruption, all six open flags and no traffic after failure.
- Repacked and verified 30 files per archive. Both PlatformIO Core versions
  ran the native consumer, and both extracted CMake modes passed. The frame
  suite and positional probe caller passed on all three extractions with
  optimization, NDEBUG and UBSan. The separate ESP32-S3 example built
  against the extracted component with Xtensa GCC 15.2.0. Activation via
  `idf.cmd` could not find esp-clangd. The pinned 6.1.1 environment helper
  and `idf.py` succeeded with process-local version and tool paths.
  The SDK HEAD file matched the workflow pin despite Git ownership warnings.

### Phase d acceptance

- The wrapper passed the phase c checkpoint checks above `de3fcc22`,
  including both inventory checks and eight Release suites. Its separate
  clean acceptance receipt for `611aee13` passed whitespace, strict C++17
  Release configure and build, all eight CTest suites, prompt eligibility,
  reports, repository integrity and all 13 repository tests. The LAN9253
  budget example reported 592 B and 640 B used.
- Two fresh independent reviews confirmed the access rights, wire vectors,
  all 13 wait rows, deadline arithmetic and read-only probe behavior.
  All 32 cached PDFs verified offline. Each of the three phase c package
  extractions matched all 30 accepted files, comparing the ESP-IDF manifest
  by YAML content.
- A temporary GCC UBSan harness checked every count of following reads
  from 0 to 65,535 on each of the five maps at all five rates. With the
  deadline at the maximum signed 64-bit time, equality rejected the read
  before CS and one extra microsecond admitted exactly one frame. All
  3,276,800 cases passed, including frame and optional sample checks.
  The 7,200 mixed transfers, 1,177,250 probe failure trials and maximum
  poll run also passed again on the accepted sources.
- Closure changes only this report, the index and the ledger. The checker
  selected [prompt 7](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/7_idf-port.md) after closure.

Hosted GCC, Clang, sanitizer, package and ESP32-S3 jobs remain deferred.
No local Clang or ASan run, hardware access, sampling qualification,
interoperability or conformance evidence. Wire measurements await prompt 66.
