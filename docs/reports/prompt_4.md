# Prompt 4 — Preserve independent operation and transfer outcomes

Status: COMPLETE
Revision: 0b10fc3831d88f99f5aabd6f01f66bb19f864d91
Output: operation-result
Checks: PASS

## Evidence

Phase d accepted the clean revision above on main, equal to origin/main.
The review covers the full diff from the phase b base
`026e4625dfb09a9458de6abc5c51f66ba52dd1ea` through the implementation at
`c8f2a2c01dde8d50c227b66c662f5994a5f2b333` and the phase c correction.
The wrapper's native checkpoint receipt on that base covers the phase b
working changes. Inventory checks, whitespace, Release configure and build,
all six CTest suites, eligibility, reports and both repository checks passed.
At the phase b base the public headers, driver, C++ tests and package
inputs matched the [discovery](prompt_2.md)
checkpoint at `57cf495`. The [inventory](prompt_3.md) passed its self-test
with 309 rows, 122 selectors and 11 rejected mutations. No row belongs to
prompt 4. The prompt checker selected 4 through phase c.

### Phase b implementation

- [OperationResult.h](../../include/LAN925x/OperationResult.h) defines stable
  codes including `Pending`, attempt observations, wire totals and six open
  conditions with caller actions. [HostProbe.h](../../include/LAN925x/HostProbe.h)
  appends default-unknown clock activity and `ProbeResult::detail`.
  [LAN925x.h](../../include/LAN925x/LAN925x.h), the CMake source list and
  target, `library.json` and `idf_component.yml` include the new header.
  The [change log](../../CHANGELOG.md) calls for rebuilding callers and ports.
- [HostProbe.cpp](../../src/HostProbe.cpp) records both counts and errors
  before checking return time and generation. The [precedence table](../host-probe.md#concurrent-faults-and-progress)
  preserves the old status order. The shared code retains the first failed
  stage even when cleanup and the observation after release also fail.
  [Ownership](../architecture.md#driver-contract), the wire format, the
  exclusive deadline and the limit of twice the poll cap plus one remain
  unchanged. Only failed release can leave an open flag on this synchronous
  read-only path. No new register access, retry or application policy.

### Phase b focused checks

- Offline PDF verification passed. The source review checked manual wake
  with SCS# low and SCK high in DS00001909A p. 46 and DS00003421B and
  DS00003422B p. 55. The latter two describe interrupted reads and multiple
  errors on pp. 176 and 197 respectively, including the simultaneous-error
  notes. A positive refusal before CS rules out these effects. Zero known
  bytes alone cannot. An independent review found that contradictory
  `NotStarted` counts could inflate known progress. The correction retains
  both raw counts, excludes both from the totals and rejects the word.
- GCC 15.1.0 strict C++17 Debug with the workflow warnings, exceptions and
  RTTI disabled, UBSan traps and libstdc++ assertions passed all six CTest
  suites. All public headers compiled in isolation. [spi_host_probe](../../tests/test_host_probe.cpp)
  covers the five external-EEPROM four-wire SPI maps across LAN9252/53/54.
  A short READY exchange at deadline equality with reset and failed release
  preserves 14 TX and 11 RX bytes across two calls. The failed word stays
  absent and no third call runs. Other cases include invalid time, a lost
  reply, refusal before CS, unknown activity and contradictory counts.
- The [positional caller](../../tests/test_probe_compat.cpp) compiled and
  ran unchanged against the base sources and both extracted packages.
  It pins both function signatures and all 15 legacy status numbers.
  A separate UBSan run on LAN9254 direct at 40 MHz with a stalled clock
  and maximum poll cap counted 131,071 attempts and 1,179,639 bytes each
  way. An independent temporary harness passed 57,560 fault combinations
  across the five maps at 20 and 40 MHz and all three probe phases.
- `scripts/check_package.py` verified 27 files per archive. Extracted
  PlatformIO native 1.2.1 consumers passed with managed Core 6.2.0 and
  isolated Core 6.1.19. Both CMake consumer modes passed with the extracted
  library. The extracted ESP-IDF component and separate example built for
  ESP32-S3 with Xtensa GCC 15.2.0. SDK activation through `idf.cmd` could
  not access the sandboxed clangd directory. The same side-by-side 6.1.1
  SDK built with its environment helper, process-local paths and `idf.py`.
  The SDK checkout's HEAD file matched the workflow pin `051e4c4` despite
  Git ownership warnings. No toolchain or global settings changed.

### Phase c independent review and corrections

- The source and rights review checked the five maps, the cited wake and
  access-error pages and notes, all six open conditions and the package
  lists. All 32 cached PDFs verified offline. No new dependency or outside
  implementation entered the diff. The review found an inaccurate
  `CleanupError` comment in [HostProbe.h](../../include/LAN925x/HostProbe.h).
  Release failure outranks a short count in the legacy status. The
  operation code instead retains the short count as the first failed stage.
  The comment now agrees with the precedence table.
- A separate admission test reproduced a lost deadline in
  [HostProbe.cpp](../../src/HostProbe.cpp). With a deadline of 100 µs, a
  first sample of 100 and a second of 99 in a new generation, the probe
  recorded reset and invalid time but lost the expired first sample.
  `timely` now considers both samples. The new
  [regression](../../tests/test_host_probe.cpp) failed before the fix and
  passed afterwards. All three flags survive, both outcomes remain
  `Invalidated`, no exchange runs and `lateReturn()` stays false.
  The [probe guide](../host-probe.md#concurrent-faults-and-progress)
  documents this distinction.
- An independent reviewer injected simultaneous faults before and after
  exchanges across all five maps at 20, 30, 30.000001, 40 and 80 MHz.
  The temporary harness passed 393,500 legacy cases on the original base
  and 1,177,250 cases on the phase b checkpoint. It checked the wire frames,
  reset, invalid time, deadline equality, both errors, raw and cumulative
  counts, clock conflicts, possible effects, open flags and no replay.

### Phase c checks on the corrected sources

- Repeated the independent harness against the original base and each
  corrected package extraction under GCC 15.1.0 with UBSan traps.
  All cases passed. A separate comparison of 13,310 admission cases,
  including signed time extremes, matched the original status, phase,
  offset and callback counts. The maximum-poll test repeated the LAN9254
  direct result above. The positional caller passed on the base and both
  extractions. All eight public headers compiled in isolation.
- Strict C++17 Debug with UBSan traps, libstdc++ assertions, workflow
  warnings and no exceptions or RTTI passed all six CTest suites.
  Repacked and verified 27 files per archive. Both PlatformIO Core versions
  above ran the extracted native consumer. Both CMake modes passed.
  The separate ESP32-S3 example built against the extracted component
  with Xtensa GCC 15.2.0. Activation via `idf.cmd` could not find
  `esp-clangd`. The same pinned SDK 6.1.1 environment helper and
  `idf.py` built successfully with process-local tool paths. The SDK
  HEAD file matched the workflow pin despite Git ownership warnings.

### Phase d acceptance

- The wrapper passed the phase c checkpoint checks on the working changes
  above `c8f2a2c`, including inventory checks and all six Release tests.
  Its separate clean acceptance receipt for `0b10fc38` passed whitespace,
  strict C++17 Release configure and build, all six CTest suites, prompt
  eligibility and reports, repository integrity and all 13 repository tests.
  The LAN9253 budget example reported 592 B and 640 B used as expected.
- A fresh source review confirmed that the correction preserves legacy
  precedence and introduces no new device behavior. A separate GCC 15.1
  UBSan harness reproduced the lost deadline in 18 admission cases on
  `c8f2a2c`. All 18 passed on the accepted revision with and without reset.
  Another 16 late READY failures preserved independent observations and
  cleanup obligations without publishing a word or retrying.
- The phase c package extractions match the accepted files, including
  equivalent ESP-IDF manifest content after YAML serialization. Closure
  changes only the ledger, this report and the report index. The prompt
  checker selected [prompt 5](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/5_chip-model.md) after closure.

Hosted GCC, Clang, ASan/UBSan, package and ESP32-S3 jobs remain deferred.
No local Clang or ASan run, hardware access, programming, timing measurement,
interoperability or conformance evidence.
