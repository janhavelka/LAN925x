# Prompt 36 — Build named chip test cases with explicit effects

Status: PARTIAL
Revision: 6851c2df3c8e68e4504e9ba53ac11a825a7dfbe2
Output: fixture-cases
Checks: PASS

## Evidence

### Phase b delivery

The dispatch receipt matched main and origin/main at the revision above.
Eligibility selected [36](../prompts/36_fixture-cases.md) with 35 complete.
Checked [portable-client](prompt_35.md), its public calls, model tests and
bus ownership against the checkout. The following focused checks cover
the working changes on that base. Phase c review and phase d acceptance
remain open.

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
All 309 rows retain their prior fields and tests. 53 rows link to named
cases and the registered suite. The other 256 give a safety, silicon or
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

### Local checks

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

The wrapper owns the Release and repository checkpoint receipts, commits
and synchronization. Hosted CI deferred. Clang and ASan unrun.
