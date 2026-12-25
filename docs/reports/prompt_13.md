# Prompt 13 — Execute checked system and indirect register writes

Status: PARTIAL
Revision: 53d0b72b31eb1bb7aec43cf6004a1acbfebcbff6
Output: checked-writes
Checks: PASS

## Evidence

Phase b tested the working changes on the revision above. The wrapper
verified main equal to origin/main at dispatch. The prompt checker
selected 13 with twelve complete. Rechecked the [CSR read seam](prompt_10.md),
[compatibility startup](prompt_11.md) and [ownership rules](prompt_12.md)
against the controller, chip model, registered tests and package inputs.
PASS covers the focused local checks below. Wrapper verification of
this checkpoint, phase c review and clean acceptance remain open.

### Access and recovery

- [Controller.h](../../include/LAN925x/Controller.h) adds
  `Controller::UserRam`, `readUserRam` and `writeUserRam`.
  [FieldAccess](../../src/FieldAccess.cpp) grants only naturally aligned
  groups of 1, 2 or 4 bytes in the User RAM bank after startup. Masks
  must fit the width and select every supplied one bit. A partial mask
  uses a read and a write under one deadline and one exclusive session.
  Both ECAT and PDI can write this region. The caller excludes other
  writers and initializes assigned bytes. No other selector permits
  this merge. See the [API and limits](../architecture.md#user-ram).
- [CoreAccess](../../src/CoreAccess.cpp) checks idle before DATA, stages
  only low bits, issues CMD once and checks direction, width, address
  and BUSY. [SystemAccess](../../src/SystemAccess.h) reserves the later
  writes as well as reads. Each command takes at most N + 3 exchanges
  with N polls, at most three per call. A masked update yields between
  commands with no outstanding engine and reserves the entire second
  command. A single poll per command costs 28 bytes each way for a
  full write with READ, 30 on 52 or 32 on 53/54 with FASTREAD.
- [OperationResult](../../include/LAN925x/OperationResult.h) separates
  DATA staging from launch. A failed stage may have written system DATA
  only. A refusal before CMD leaves no new command. Prior busy reports
  `csrCommandOutstanding` without staging. An unconfirmed write launch
  or completion retains both that flag and `writePossiblyCommitted`.
  Resolve the engine or reset before reuse. Verify device state before
  another write. No automatic replay. On `busNotReleased` first stop
  the whole bus until CS and exclusive control are restored. Native
  and cleanup errors remain separate. No retained transfer, FIFO or
  buffer obligations arise. The recovery table belongs to prompt 14.
- Updated the [inventory](../reference/chip-inventory.json) for User RAM,
  CSR DATA and CMD with the new CTest suite. All production changes
  use existing files in the CMake and package source lists.

### Sources and independent review

Verified all 32 cached PDFs offline and checked the [primary editions](../reference/README.md).
The profiles use four-wire Microchip SPI `0x80`, an external configuration
EEPROM and synthetic revisions. The default 45 ns CMD readback interval
fits the existing four-wire proof of at least 350 ns at 80 MHz.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pin selection and PDI | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| Timing and SPI write | 35–36, 113 | 43–44, 160–161 | 43–44, 181–182 |
| Write flow | 210 fig. 12-11 | 278 fig. 11-13 | 299 fig. 11-13 |
| DATA and CMD, note 4 alignment | 217–218 table 12-14 | 287–288 table 11-17 | 308–309 table 11-17 |
| Shared User RAM, undefined initial contents | 293 | 364 | 386 |

Two parallel read-only reviews checked rights and independent wire
vectors. Both found that losing the second idle reply discarded the
last reliable CMD sample for the same masked operation. Reproduced on
all three models. Reset the stored sample at each new field and replace
it only on a trustworthy CMD read. The regression retains `40010F80`
after a failed second idle check. A new startup field inherits nothing.

For index 127, stage `02 03 00 35 00 00 00` and launch
`02 03 04 FF 0F 01 80`. Six CMD frame bytes leave the old byte `A7`.
Seven let the model commit `35` without another exchange. Both reports
have zero known bytes on that call, native error -5 and clean CS release.
Both close access with both write and command obligations. A separate
lost reply on the final poll also hides an actual commit. After a startup
PDI mismatch, a host match leaves User RAM closed. The next startup's
first write is `02 03 04 40 01 01 C0` for a PDI read. Only complete
revalidation permits DATA staging.

### Phase b checks

- [csr_write](../../tests/test_csr_write.cpp) exercises stepped and
  blocking access, exact MOSI, RX and CS counts, last-byte readback,
  crossing and alignment refusals, masks, stale BUSY, mixed and clear
  field exclusions, generation changes, two controllers and abandonment.
  Each exchange of full and masked writes has refusal, short, late,
  reset, release and combined faults. Checks cover publication failure
  and expiry between DATA and CMD. The [model](../../tests/support/ChipModel.h)
  changes its RAM pattern on reset. An initial reentry test incorrectly
  checked a finished operation during another object's launch. Scoped
  that callback to its own operation.
- GCC 15.1 strict C++17 Debug with workflow warnings, no RTTI or
  exceptions, trapping UBSan and libstdc++ assertions passed isolated
  headers and all 15 CTest suites with `LAN925X_ENABLE_ALL` OFF and ON.
  Inventory self-test passed 309 rows, 132 selectors and 11 mutations.
- Verified 39 files in each of two PlatformIO extractions and one
  ESP-IDF component. Managed Core 6.2.0 and isolated 6.1.19 passed
  native 1.2.1 clients. Both CMake modes passed. On each extraction
  the optimized NDEBUG UBSan write suite and a temporary harness
  passed 3,360 full-write, masked-update and readback cases spanning
  every legal offset and width at 20, 30, 30.000001, 40 and 80 MHz,
  900 short or lost prefixes and 24 maximum-poll cases. A frozen clock
  and 65,535 polls reached 65,538 exchanges for a write and 131,076
  for a masked write, including exhaustion on the last poll.
  The stepped work space measured 560 bytes on Windows x86-64.
- ESP-IDF 6.1.1 at `051e4c4e` matched the workflow pin. Activation
  could not find esp-clangd. Used the side-by-side environment helper,
  process-local paths, SDK Python and Xtensa GCC 15.2. The packaged
  consumer, offline bring-up and declared compile-only ESP32-S3 builds
  passed. Verified all nine library sources came from the corrected
  component in each build.

Hosted CI remains deferred. No local Clang or ASan run, hardware,
timing measurement, master interoperability or conformance evidence.
Physical RAM checks belong to [prompt 68](../prompts/68_ram-capture.md).
