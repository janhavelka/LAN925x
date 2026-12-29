# Prompt 12 — Enforce register ownership and read side effects

Status: COMPLETE
Revision: 205b4544eb43ece2e16eea0df4397c8442327821
Output: field-access
Checks: PASS

## Evidence

Phase c reviewed the full diff from the phase b base
`2b66785767b1f01e784ae756808d123fbcbb6199` through
`ddbf4e541ae0bd97be0f477f2dbb820e0ab792cb` and tested the first
correction, committed at `977c872e31c2acf0f3934624ea42a8896f101319`.
The wrapper verified clean main equal to origin/main at dispatch.
The phase b changes passed both inventory checks, whitespace, Release
configure and build, 14 CTest suites, prompt eligibility, reports, repository checks
and 13 repository tests. Eligibility selected 12 with eleven complete.
Checked the [inventory](prompt_3.md) and [compatibility startup](prompt_11.md)
contracts against the current catalog, session, model and tests.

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

Two phase b read-only reviews ran in parallel. The source review confirmed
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

### Phase b checks

- GCC 15.1 strict C++17 Debug, no exceptions or RTTI, trapping UBSan
  and libstdc++ assertions passed isolated headers and all 14 CTest
  suites. Both phase b caches stored literal `$mode` for the feature
  switch. Phase c repeated the matrix with verified values.
  Corrected a test model conversion and a reset expectation.
  A reset after one byte reports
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

### Phase c independent review and correction

Two fresh parallel reviews checked source rights and independent wire
vectors. Both found that reading HW_CFG with READY clear left the
controller ready for an ID or CSR read. The new regression failed against
the phase b library. DS00001909A p. 304, DS00003421B p. 377 and
DS00003422B p. 399 forbid those reads and all writes while READY is low.
Reverified the 32 cached PDFs offline and checked the pin mux, CSR flow,
alignment, PDI columns and acknowledgement notes on the pages above.
The reviewers confirmed the passive masks, bank bounds, adjacent SM
effects and separation of the two `030C` targets.

- [HostProbe.cpp](../../src/HostProbe.cpp) and
  [SystemAccess.h](../../src/SystemAccess.h) share the single-word
  comparison between discovery and field reads. Polling stays with
  discovery. [FieldAccess.cpp](../../src/FieldAccess.cpp) checks the
  original host word before masking. An all-ones HW_CFG or ID_REV
  returns `FloatingBus`, no value and `Uncertain`.
- [StartupRecipe.cpp](../../src/StartupRecipe.cpp) shares the core
  comparison through [FieldAccess.h](../../src/FieldAccess.h).
  [FieldRead](../../include/LAN925x/Controller.h) retains the core selector
  across checks. A successful sample that contradicts host readiness,
  byte order, identity, PDI, DL bit 0 or resources closes the binding
  and preserves the masked diagnostic value. No extra traffic or retry.
  Only fresh startup can restore readiness. Updated the catalog,
  architecture and change log.
- [lostBinding](../../tests/test_field_access.cpp) exercises 14 changes
  per part through both APIs. With two low READY samples scripted,
  the first closes access. Both subsequent field calls make zero callbacks.
  Startup sees the second low sample and then succeeds. Healthy wire
  vectors retain the validated identity and PDI.

### Phase c checks

- Strict GCC 15.1 Debug with the UBSan flags above passed isolated headers
  and all 14 suites in each build. Verified `LAN925X_ENABLE_ALL` OFF and
  ON in the respective caches. Inventory self-test passed all 11 mutations.
  A temporary comparison of the compiled rules with 132 inventory selectors
  across five SPI maps matched 1,874 instances by address, width and
  direction availability, including conditional owners. The 111 passive
  masks matched the defined read bits across all legal banks.
- Verified 39 files in each fresh extraction. Both PlatformIO versions
  above passed the native consumer, with an unavailable upgrade check on
  6.1.19. Both CMake client modes passed against the pinned extraction.
  On each extraction the optimized NDEBUG UBSan catalog and field suites
  and the 12 maximum-poll cases passed. FieldRead remains 560 bytes.
- Temporary UBSan tests per extraction passed 35,520 single-bit changes
  across the 111 targets, both APIs and 20, 30, 30.000001, 40 and 80 MHz.
  All 3,900 contradictions closed access and suppressed further traffic.
  Another 1,350 cases combined a contradictory sample with generation
  change, deadline equality or clock regression at each observation.
  Checked fault precedence, late return, state, counts and open flags.
  The first rollback stimulus subtracted only one microsecond from a
  three-microsecond transfer. Subtracting four produced actual regression.
- The pinned ESP-IDF 6.1.1 toolchain again needed the process-local
  activation described above. The packaged ESP32-S3 consumer built.
  Component Manager stopped during offline bring-up configuration
  without a diagnostic. Reran the offline and declared-board builds
  separately with the same extracted component. Both passed. Verified
  all three targets compiled FieldAccess.cpp and used the intended root.

### Phase d review and correction

The wrapper verified main equal to origin/main at `977c872e`. Its phase c
checkpoint passed both inventory checks and the native checks. The clean
acceptance receipt for `977c872e` passed whitespace, strict C++17 Release
configure and build, all 14 suites, the budget example (592 B and 640 B
used on LAN9253), eligibility, reports, repository integrity and all 13
repository tests. That receipt predates the following change.

Two fresh parallel reviews checked source rights and test vectors. The
source review confirmed the masks, banks, PDI effects and direct field
invalidation. Reverified 32 cached PDFs offline and checked the READY
restriction, alignment, GPIO widths and acknowledgement notes above.
The vector review found that a member probe could observe READY low,
poll until it rose and retain the earlier validated state. A failed
BYTE_TEST followed by a match had the same problem. The
[regression](../../tests/test_field_access.cpp) failed against the
accepted component. A host match cannot validate the loaded configuration.
See manual wake, SPI polling and BYTE_TEST in DS00001909A pp. 46, 104,
303, DS00003421B pp. 55, 145, 376 and DS00003422B pp. 55, 166, 398.

- [Discovery](../../src/SystemAccess.h) retains the observation across
  polls. [HostProbe.cpp](../../src/HostProbe.cpp) runs the existing
  bounded steps on the session's discovery object.
  [Controller.cpp](../../src/Controller.cpp) closes prior readiness
  after a recovered host match. An uninterrupted match preserves it.
  Full startup can validate again. No change to public types, final
  probe results, exchange counts or failure priorities. Updated the
  architecture and change log.
- `probeAfterStartup` covers 24 combinations of wake, low READY, part
  and READ or FASTREAD. After a recovered probe both field APIs refuse
  without callbacks. A second host match leaves access closed. Startup
  with a delayed READY sample can reopen it after full validation.
- The working correction passed all 14 strict GCC UBSan suites and
  isolated headers with features OFF and ON. Each of three fresh
  extractions matched all 39 package inputs, comparing the serialized
  component manifest as YAML. Both PlatformIO native clients and both
  CMake client modes passed.
- Each extraction passed optimized UBSan catalog and field tests, the
  phase c bit, observation and maximum field poll cases, and 24 maximum
  host poll cases with assertions enabled. A further 810 model cases
  per extraction checked exact frames at the five rates above, zero to
  two mismatches at each polling stage, ID refusal, lost reply, failed
  CS release, generation change and publication expiry. After a recovered
  host match, startup rejected a changed PDI at exchange seven.
- ESP-IDF 6.1.1 at the workflow pin used the same process-local setup
  because activation still lacked esp-clangd. The packaged ESP32-S3
  consumer built. The first offline build stopped while archiving
  the SDK SPI driver without further diagnostics. It passed on retry
  with unchanged inputs. The declared-board build also passed. Verified
  the component root and the Controller, HostProbe and FieldAccess
  objects in all three builds.

### Phase d final acceptance

The wrapper verified clean main equal to origin/main at the revision
above, including the recovered probe correction. The native checkpoint
passed both inventory checks. Clean acceptance passed whitespace, strict
C++17 Release configure and build, all 14 CTest suites, the LAN9253
budget example (592 B and 640 B used), eligibility, reports, repository
integrity and all 13 repository tests.

- Two fresh parallel reviews found no blocker. The source review checked
  PDI rights, masks, bank bounds and effects. The vector review checked
  invalid casts, fault flags and the corrected probe. A recovered match
  closes prior access, an uninterrupted match preserves it and only full
  startup can restore it.
- Reverified the 32 cached PDFs offline and checked wake polling, READY,
  alignment and event effects on the pages above. The inventory self-test
  rejected all 11 mutations. Across five SPI maps the 132 selectors matched
  all 1,874 instances by address, width and direction. All 111 passive
  masks matched.
- Each extraction matched the 39 accepted inputs with the component
  manifest compared as YAML. Both PlatformIO clients and both CMake modes
  passed again. Each extraction passed optimized UBSan catalog and field
  tests, 24 maximum host poll cases, 810 probe cases, 12 maximum field
  poll cases, 35,520 single-bit cases and 1,350 observation faults.
  Verified the three preceding ESP32-S3 builds used these same inputs.
- A separate optimized UBSan model test passed 20,480 cases covering
  every SM Status byte in every legal bank on all three parts, through
  both APIs at 20 MHz READ and 40 MHz FASTREAD. Each CSR command read one
  byte at +5 with result mask `0xFB`. The changed manager and AL event
  request stayed pending. An SM Activate request at +6 was then refused
  without another CS session.

Closure changes only the ledger, report and index. Eligibility selected
[prompt 13](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/13_csr-write.md) with twelve complete.

### Verification limits

Hosted GCC, Clang, sanitizer, package and target jobs remain deferred.
No local Clang or ASan run, hardware access, timing qualification, master
interoperability or conformance evidence. Physical manager, event, clock
and pin checks belong to prompts 69–72.
