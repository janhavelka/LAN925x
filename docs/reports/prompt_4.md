# Prompt 4 — Preserve independent operation and transfer outcomes

Status: PARTIAL
Revision: 026e4625dfb09a9458de6abc5c51f66ba52dd1ea
Output: operation-result
Checks: PASS

## Evidence

Phase b started on clean main at the revision above, equal to origin/main.
The preceding acceptance receipt covers prompt 3 only. The public headers,
driver, C++ tests and package inputs matched the [discovery](prompt_2.md)
checkpoint at `57cf495`. The [inventory](prompt_3.md) passed its self-test
with 309 rows, 122 selectors and 11 rejected mutations. No row belongs to
prompt 4. The prompt checker selected 4 before and after the changes.

### Changes above the revision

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

### Focused checks on the working changes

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

### Remaining evidence

PASS covers the focused checks above. The wrapper owns the checkpoint
checks, strict native Release run and Git writes. Phase c must independently
review the complete diff and phase d requires a fresh clean acceptance
receipt. Hosted GCC, Clang, ASan/UBSan, package and ESP32-S3 jobs remain
deferred. No local Clang or ASan run, hardware access, programming, timing
measurement, interoperability or conformance evidence.
