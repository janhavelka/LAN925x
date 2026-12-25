# Prompt 12 — Enforce register ownership and read side effects

Status: PARTIAL
Revision: 2b66785767b1f01e784ae756808d123fbcbb6199
Output: field-access
Checks: PASS

## Evidence

Phase b tested the working changes above the dispatch revision. The
wrapper reported clean main equal to origin/main at that base. Eligibility
selected 12 with eleven complete. Checked the [inventory](prompt_3.md)
and [compatibility startup](prompt_11.md) contracts against the current
catalog, session, model and tests. The wrapper's previous acceptance
covers prompt 11 only. This report records focused phase b checks.

### Delivery

- [Registers.h](../../include/LAN925x/Registers.h) appends ten selectors.
  [Inventory](../reference/chip-inventory.json) links and
  [checker](../../scripts/check_inventory.py) cover all 132 selectors.
  The byte bank at `0F80–0FFF` stays one RAM row. User RAM operations
  belong to prompt 13. Reserved `0144–0145` and the digital input overlay
  at `1000` have no SPI core selector. In SPI mode process RAM starts
  at `1000`. The catalog tests check the reserved ranges owned by 12.
- [FieldAccess.h](../../src/FieldAccess.h) and
  [FieldAccess.cpp](../../src/FieldAccess.cpp) assign read and write
  owners separately and grant only an exact passive read. The
  [catalog](../reference/register-catalog.md#passive-reads) lists the
  26 selectors and masks. Network protection and reset fields are
  observation only. GPIO reads establish no pin state. SM Status
  reports both mode-dependent groups and masks reserved bit 2.
  PHY31 has no functional writer despite its reserved write pattern.
- [Controller.h](../../include/LAN925x/Controller.h) adds
  `Controller::FieldRead` and blocking `readField`. Both require Ready
  after four-wire SPI `0x80` startup with external EEPROM. The stepped
  work space is 560 bytes on Windows x86-64 GCC. No allocation or raw
  address input. [ControllerSession.h](../../src/ControllerSession.h)
  and [CoreAccess.cpp](../../src/CoreAccess.cpp) share release handling
  for one system read or one CSR command. Existing startup and private
  CSR tests remain intact. Operation and phase identifiers are appended
  in [OperationResult.h](../../include/LAN925x/OperationResult.h).
  CMake, both export manifests, the change log and support guides agree.
- A system read uses one exchange. A CSR read takes at most N + 3
  exchanges for N polls, at most two per step, under one deadline.
  A lost launch can leave both `writePossiblyCommitted` and
  `csrCommandOutstanding`. Resolve the engine or reset before reuse.
  Never replay the command. A failed DATA read after confirmed completion
  discards the value with no command outstanding. On `busNotReleased`
  stop the entire bus until the owner restores CS and exclusive control.
  No retained transfer, FIFO or buffer obligations arise. The common
  recovery table belongs to prompt 14.

### Primary evidence and review

Verified all 32 cached PDFs offline and checked the PDI columns and notes
in the [pinned manuals](../reference/README.md). Page numbers below
supplement the [catalog evidence](../reference/register-catalog.md#primary-evidence).

| Subject | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pin selection, system map and GPIO mux | 12–16, 34, 201 | 13–14, 42, 267 | 13–15, 42, 288 |
| CSR read flow, FIFO and alignment note 4 | 209 fig. 12-10, 215, 218 | 277 fig. 11-12, 285, 288 | 298 fig. 11-12, 306, 309 |
| Resources, protection, reset, offset and DL versus AL Control note 8 | 227–239 | 297–308 | 318–329 |
| PDI, reserved pair, AL request and counters | 242, 244, 252–255 | 311, 313, 323–326 | 332, 334, 345–348 |
| FMMU start, SM banks and activation acknowledgement | 268, 272–275 | 339, 343–346 | 361, 365–368 |
| PHY interrupt, SYNC and latch hazards | 170, 284, 289 | 230, 355, 360 | 251, 377, 382 |
| Digital data, GPIO, User RAM and host identification | 292–294, 302–304 | 363–365, 376–378 | 385–387, 398–400 |

Two fresh read-only reviews ran in parallel. The source review confirmed
the rights, masks and exclusions. The vector review confirmed 31 targets
on 52 and 40 each on 53/54 including banks. Both found no driver blocker.
Added the suggested positive acknowledgement control in
[chip_model](../../tests/test_chip_model.cpp) and explicit failure phase,
physical offset, logical target and last reliable CMD assertions in
[field_access](../../tests/test_field_access.cpp). The
[model](../../tests/support/ChipModel.h) tracks changes per manager.
Reading +5 leaves +6 untouched. Only the last changed activation read
clears AL bit 4. Core `030C` launches `02 03 04 0C 03 01 C0`. System
`030C`, FIFO aliases, AL Control, SM Activate, watchdog, SYNC, latch and
PHY requests make no callbacks through passive access.

### Focused checks on the working changes

- GCC 15.1 strict C++17 Debug, no exceptions or RTTI, trapping UBSan
  and libstdc++ assertions passed isolated headers and all 14 CTest
  suites with features off and on. Corrected an integer conversion in
  the test model and a reset expectation. A reset after one byte reports
  short length plus generation change. A full return with reset reports
  invalidation. The tests now cover both at each exchange.
- [register_catalog](../../tests/test_registers.cpp) checks five maps,
  all byte casts, owner assignments, exact grants, last legal and first
  invalid banks. Removing the PHY InterruptMask assignment in a temporary
  build failed the class check. Inventory self-test passed with 309 rows,
  132 selectors and 11 rejected mutations.
- Stepped and blocking field tests check 20 MHz READ and 40 MHz FASTREAD,
  exact MOSI, RX lengths, CS counts and effects. With one busy poll a
  CSR read uses five CS sessions and 35 bytes each way at 20 MHz, 39 on
  52 or 43 on 53/54 at 40 MHz. Faults include pre-CS refusal, short
  transfers, accepted commands with lost replies, late return, both
  reset cases, failed release and combined errors. Covered ownership,
  abandonment, two controllers, expiry and generation changes.
- Verified 39 files in each of two PlatformIO extractions and one ESP-IDF
  extraction. Managed Core 6.2.0 and isolated 6.1.19 passed native 1.2.1
  consumers. The isolated tool reported an unavailable upgrade check.
  Both extracted CMake client modes passed. Optimized NDEBUG catalog
  and field suites passed with UBSan on each extraction. A separate
  UBSan harness against the component passed 12 frozen-clock cases at
  80 MHz with 65,535 polls, including success at 65,538 exchanges and
  exhaustion at 65,537 through both APIs on all parts.
- ESP-IDF 6.1.1 at `051e4c4e` matched the workflow pin. The standard
  activation could not locate esp-clangd. Used the side-by-side helper,
  SDK Python, process-local version and tool paths with Xtensa GCC 15.2.
  The ESP32-S3 packaged consumer and both bring-up builds compiled
  FieldAccess.cpp. No installations or global changes.

### Remaining work

Phase c must independently review the full prompt diff and rerun affected
checks. Wrapper checkpoint checks and clean phase d acceptance are pending.
Hosted GCC, Clang, sanitizer, package and target jobs remain deferred.
No local Clang or ASan run, hardware access, timing qualification, master
interoperability or conformance evidence. Physical manager, event, clock
and pin checks belong to prompts 69–72.
