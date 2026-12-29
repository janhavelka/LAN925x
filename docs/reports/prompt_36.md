# Prompt 36 — Build named chip test cases with explicit effects

Status: COMPLETE
Revision: f34172e8881dd6cc329e655d5e36d8d18aa7dd75
Output: fixture-cases
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`6851c2df3c8e68e4504e9ba53ac11a825a7dfbe2`.
Eligibility selected [36](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/36_fixture-cases.md) with 35 complete.
Checked [portable-client](prompt_35.md), its public calls, model tests and
bus ownership against the checkout. The following focused checks cover
the working changes on that base.

The [runner](../../examples/common/FixtureCases.h) and [usage notes](../../examples/common/README.md)
provide 11 named cases for a serialized caller. The caller selects the
effect explicitly. Discovery of case names and cached resource lookup
are silent. One active case per bus uses one deadline through cleanup.
A fixed-size record retains the result, total exchanges, generation,
last operation including open flags, AL read progress and scratch
restoration status. No public driver, package list, stack or product
policy changed. [CMake](../../CMakeLists.txt) registers the
[fixture_cases test](../../tests/test_fixture_cases.cpp) in full checkouts.

Checked the [verification levels](../verification.md), [fixture selection](../reference/boards.md#selecting-a-fixture)
and [prompt 3](prompt_3.md) against the [inventory](../reference/chip-inventory.json).
All 309 rows retained their prior fields and tests. Phase b linked 53 rows
to named cases and the registered suite. The other 256 gave a safety, silicon or
equipment reason. Links identify the selected observation or action only.
For example, observing IRQ status does not exercise clearing it. Optional
operation owners still need to add their cases.

### Source and rights review

Verified 32 cached PDFs offline and checked these printed pages in the
[pinned Microchip manuals](../reference/README.md).

| Subject | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI framing and first SCS# rise | 103–104 | 142, 145 | 163, 166 |
| PDI Control note 10 and Product ID notes 40/44 | 242, 292 | 311, 363 | 332, 385 |
| CSR command and AL Control note 8 | 218, 239 | 288, 308 | 309, 329 |
| PDI error detail | 256 | 327 | 349 |
| User RAM and digital reset | 293, 42 | 364, 50 | 386, 50 |
| IRQ configuration, countdown and free-running counter | 57, 298, 300 | 64, 373–374 | 64, 395–396 |

Two fresh parallel read-only reviews checked source rights and independent
vectors. Confirmed and corrected the following findings.

- Reject unknown evidence sources before callbacks. Model observations
  remain simulated. A cached capacity lookup accompanies the actual
  startup check on the RAM-size row.
- A completed AL Control read can release a pending request when Device
  Emulation is off. Checked both a pending and an empty mailbox.
- Require a fresh declaration of initialized, exclusive User RAM for each
  scratch run. Verified that startup after digital reset cannot restore
  an old reservation. The owner advances the generation after reset.

### Model evidence

The model uses LAN9252, LAN9253 and LAN9254 with synthetic design 1234h
and silicon 5678h, CHIP_MODE 00, four-wire SPI 0x80 mode 3, 20 MHz READ
and 40 MHz FASTREAD, 40 MHz ceiling and external EEPROM with one address
byte. SPI configuration is zero on 53/54. Verified exact MOSI, CS counts,
RX lengths and effects against independent vectors at both rates.

| Outcome | Evidence |
| --- | --- |
| Simulated | Cold startup took 52 exchanges on 52 and 56 on 53/54. Passive diagnostics took 114 and 118. Checked IRQ, countdown, free-running ticks, link, AL Control, RAM inversion and restoration, and digital reset. |
| Skipped | LAN9252 reserves 030Eh. The 53/54 PDI error case skipped before callbacks on 52 and returned 28h on 53/54. Unknown names also skip. |
| Blocked | Missing identity, wrong PDI, absent external EEPROM declaration, conflicting or unverified pins, unknown scratch, missing equipment, wrong effect, reentry and stopped bus. |
| Measured | None. No hardware access, fixture, live sweep, physical timing, interoperability or conformance evidence. |

The maximum startup cost is 57 exchanges with two host polls per phase,
one EEPROM pair and one CSR poll. A three-port snapshot allows 130.
Digital reset allows seven. Those snapshots and reset have a 4 ms budget.
Other live cases have 2 ms. These are example limits, without board
qualification. Scratch at 0FFCh takes five four-exchange operations.
Cancellation after the confirmed write skips pattern verification and
restores and checks the original in 16 total exchanges.

Per feature setting, 174 interruptions covered first refusal, short
transfer, late completion, lost reply, generation change and failed
release across applicable live cases. Another 30 scenarios exercised
cancellation, lost effects, failed restoration and peer exclusion.
Only a confirmed first refusal before CS permitted continued traffic
after transfer failure. Retain the original on failed restore. Follow
the [recovery table](../architecture.md#recovery) for outstanding CSR,
possible writes, possible consumption and unreleased CS. No replay.

### Phase b checks

- GCC 15.1 strict C++17 Debug with trapping UBSan, libstdc++ assertions,
  exceptions and RTTI disabled passed 40/40 suites with features off
  and on. Both optimized NDEBUG fixture replays passed using extracted
  headers and the corresponding UBSan libraries.
- [Inventory checker](../../scripts/check_inventory.py) self-test passed
  309 rows, 132 selectors and 15 negative checks. In a disposable copy
  the unmodified checker passed, then removing the public readFreeRun
  declaration, implementation and free-run registration and dispatch
  together failed on the independent system 0x009C row.
- Verified 62 files each from PlatformIO 6.1.19, managed 6.2.0 and
  ESP-IDF component extraction. Both native PlatformIO consumers and
  both extracted CMake consumer modes passed. Managed PlatformIO installed
  tool-scons 4.41101.0 during the build. The pinned run used an isolated
  copy of its matching build tools.
- ESP-IDF 6.1.1 at `051e4c4e` could not activate esp-clangd through
  the wrapper. Used installed tools with process-local paths. Packaged,
  offline and compile-only declared ESP32-S3 builds produced 31 component
  objects, ELF and binary each. Separately compiled the checkout runner
  against extracted headers for ESP32-S3 in strict C++17 with record and
  runner bounds of 256 and 512 bytes. No target execution.

### Phase c independent review

Phase c began with main equal to origin/main at
`b674e35739eee5a96b10858185ce03802cda2a33`.
Its phase b native receipt on `6851c2d` covered the working changes.
Both inventory checks, whitespace, Release configure and build, all 40
suites, eligibility, reports and both repository checks passed.

Two fresh parallel read-only reviews covered source rights and independent
vectors. Checked the full ten-file diff against [prompt 36](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/36_fixture-cases.md),
the producer contract, fixture selection, verification levels and recovery
rules. Verified 32 cached PDFs and rechecked the pages above. For the
wire vectors also checked Table 10-1 and Figures 10-4, 10-5 and 10-11
in DS00001909A (pp. 103, 107–108, 113), Table 9-1 and Figures 9-6,
9-7 and 9-13 in DS00003421B (pp. 142–143, 151–153, 161) and
DS00003422B (pp. 163–164, 172–174, 182).

Confirmed and corrected these issues in the [runner](../../examples/common/FixtureCases.h),
[usage notes](../../examples/common/README.md), [tests](../../tests/test_fixture_cases.cpp)
and [inventory](../reference/chip-inventory.json).

- Reproduced a reset between case entry and cold discovery, a clock
  regression before CS and stale restoration verdicts at final publication.
  The controller now shares the entry observation and the runner checks
  its final observation against the controller's last sample. A change of
  generation or invalid time stops traffic and invalidates restoration.
- A slow original read left 16 µs for four remaining RAM operations.
  Check the full wire budget and recheck before writing. The runner now
  stops after the four original exchanges in that scenario. A pattern
  mismatch stops after 12. A failed CS release during cancellation retains
  the original, cleanup error and outstanding command and write flags.
  Also checked negative time, deadline overflow and silent refusal of a
  port too narrow for FASTREAD.
- Preserve the indirect target and last reliable CMD separately from the
  host failure offset. Dropped DATA after confirmed command completion in
  startup, link, diagnostics, AL Control and scratch on each chip.
- Port 2 counters at 0304h, 030Ah and 0312h already participate in
  three-port diagnostics. Linked all three rows. Checked the descriptor
  and counters in DS00001909A pp. 229, 254–255, 257, DS00003421B
  pp. 299, 325–326, 328 and DS00003422B pp. 320, 347–348, 350.
  With CHIP_MODE 10 binary at 40 MHz, the model used 126 exchanges on
  LAN9252 and 130 on LAN9253/54. A low first READY sample brought cold
  startup to 53 and 57 respectively and digital reset to seven on each.

### Phase c checks

- Both GCC 15.1 strict C++17 Debug configurations with trapping UBSan
  and libstdc++ assertions passed 40/40 suites. Optimized NDEBUG replays
  with extracted headers passed in both settings. A temporary sweep per
  setting injected 1,180 resets or clock regressions across startup and
  scratch observations, 60 scratch cancellations and 360 transfer faults.
  No further exchange followed an observed reset or clock regression.
- Compared all 309 original rows and test links. 56 now link to cases
  and 253 give reasons. The self-test passed with 132 selectors and 15
  rejections. In a disposable copy, removing the public `readFreeRun`
  declaration, implementation, case ID, registration and dispatch together
  changed a passing inventory check to a missing `free-run` at system 009Ch.
- Matched all 62 package inputs in each phase b extraction, comparing
  the ESP-IDF manifest as YAML. Reran both PlatformIO native clients and
  both CMake consumer modes. Verified unchanged application inputs and
  all three ESP32-S3 builds with 31 component objects, ELF and binary
  each. No application rebuild. Recompiled the updated runner separately
  with the ESP-IDF 6.1.1 Xtensa GCC 15.2 toolchain and extracted headers.
  Record and runner still fit 256 and 512 bytes respectively.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. Both inventory checks passed on the phase c changes. The clean
acceptance receipt passed whitespace, strict C++17 Release configure and
build, all 40 suites including `fixture_cases`, the budget example,
eligibility, reports, repository integrity and 13 repository tests.
The LAN9253 example used 592 and 640 bytes with four SyncManagers.

Two fresh parallel read-only reviews found no blocker. Rechecked the
runner and test changes against the fixture selection and recovery rules.
Verified 32 cached PDFs and rechecked the cited SPI, CSR, AL Control,
PDI error, port counter, User RAM and reset pages for all three parts.

- Both Debug UBSan builds passed 40/40 suites. Each optimized replay
  passed the phase c sweep again. The three-port baseline also passed
  at 20 MHz. At both rates all three models refused stale scratch after
  external reset, cancelled before traffic and refused startup in the
  revoked generation after digital reset. Cached lookup stayed silent
  on the stopped bus.
- Verified 309 preserved rows, 56 linked rows, 253 reasons, 11 cases,
  132 selectors and 15 negative checks. Repeated the paired deletion in
  a fresh disposable copy. The checker rejected the missing `free-run`
  case at system 009Ch even with the public operation removed.
- Matched 62 inputs in each of the three extractions and reran both
  PlatformIO native clients and both CMake consumer modes. Verified
  unchanged application inputs and the presence of 31 component objects,
  ELF and binary per ESP32-S3 build. Recompiled the runner against
  extracted headers with Xtensa GCC 15.2. No application rebuild.

Only the ledger, index and this report changed at acceptance. Hosted CI
deferred. Clang and ASan unrun. No hardware access, target execution,
measurements, interoperability or conformance evidence.
