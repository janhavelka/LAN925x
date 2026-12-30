# Prompt 37 — Add one bounded test console shared by all examples

Status: COMPLETE
Revision: 7d73350f82e67f416ccdec9dfc060d627cdd2264
Output: console
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`8355ecea9f45f048f3dec4a5c38f911b058b8c4f`.
Checked the [prompt 36 report](prompt_36.md), closure receipt, case
registry, model and tests. Eligibility selected [37](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/37_console.md)
with 36 complete. The following local results cover the working changes
on that base.

The [line processor](../../examples/common/Lan925xCli.h) takes bytes,
a synchronous sink, boot and firmware identifiers, the owner's generation
and one [case runner](../../examples/common/FixtureCases.h). The
[host program](../../examples/01_bringup_cli/main.cpp) connects standard
streams and a scripted SPI model. [Protocol](../../examples/01_bringup_cli/README.md)
and [owner notes](../../examples/common/README.md#console-bindings) document
all commands, declarations, effects, refusal conditions and bounds.
[CMake](../../CMakeLists.txt) registers both console suites and keeps
maintenance separate from library feature selection. No driver, public
header, package list, stack or product policy changes.

One LF ends a request. Up to 96 bytes and four 16-byte tokens fit before
LF or CRLF. Positive 32-bit request numbers increase within one boot.
Reject duplicates and older IDs before dispatch. Include both IDs on
every line and one terminal result with generation and exchange count.
The host uses a timestamp for its simulated boot and firmware ID 1.
An actual target must supply its own fresh boot and firmware identity.
The local self-test checks declarations, capacity and registry consistency.
It skips all 16 live cases. Construction and local commands are bus-silent.

### Source and rights review

Checked the [ownership boundary](../architecture.md#what-belongs-in-this-repository),
[peer conventions](../library-comparison.md#which-conventions-carry-over)
and [register effects](../reference/register-catalog.md#side-effects-to-account-for).
Verified 32 cached PDFs offline and checked these printed pages of the
[pinned Microchip editions](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI read and write instructions, host identity and READY | 103, 107–108, 113, 302, 304 | 142, 151–152, 161, 376–377 | 163, 172–173, 182, 398–399 |
| CSR alignment note 4, AL Control note 8, PDI and Product ID | 218, 239, 242, 292 | 288, 308, 311, 363 | 309, 329, 332, 385 |
| AL mask and request, SM Status, System Time latch | 250, 252–253, 274, 278 | 321, 323–324, 345, 349 | 343, 345–346, 367, 371 |
| EEPROM ownership, command and data window | 260–263 | 331–334 | 353–356 |
| Integrated PHY ID MSB and MI assignment | 148, 264–267 | 210, 335–338 | 231, 357–360 |

SM Status excludes Activate. System Time latches on the low byte.
Only `consume-al` reads AL Control and can release a mailbox with
Device Emulation off. The generic case command refuses this operation.
PHY register 2 avoids the link and interrupt latches. Require an isolated
peer, stable management assignment and verified wiring for the MI claim
(notes 25 and 33 on 52, 29 and 37 on 53/54). EEPROM reads also require
stable assignment, fitted capacity and readback of release. Retained
the [prompt 28](prompt_28.md) limits on disputed command rights
(52 notes 19–22 and 53/54 notes 22–25). Verify with an independent reader
under bench 72. No EEPROM data write or general register write.

### Simulation and reviews

The [wire suite](../../tests/test_console.cpp) compares direct public
calls against console dispatch on separate models of LAN9252, LAN9253
and LAN9254. Synthetic design 1234h, silicon 5678h, CHIP_MODE 00, four-wire
SPI 80h mode 3, 20 MHz READ or 40 MHz FASTREAD, ceiling 40 MHz, external
EEPROM with one address byte, SPI configuration zero on 53/54. Compared
MOSI, MISO, RX length, CS count, release and model state. The [fixture
suite](../../tests/test_fixture_cases.cpp) also exercises the six new
registrations under refusal, short, late, lost, reset and failed-release
injections.

| Operation | Model evidence |
| --- | --- |
| Probe and validation | Four cold probe exchanges followed by 51 on 52 or 55 on 53/54 for validation. |
| Reads | SM Status took 4, AL events and 64-bit time each took 8, diagnostics took 114 or 118, and AL consumption took 4. |
| Managed reads | PHY B took 164 exchanges with restoration. Word 60 took 92 or 96 exchanges and returned all 4 or 8 bytes. |
| Batch | Eight counter samples took 8 exchanges and eight SM0 reads took 32. Each batch shared a 2 ms deadline. No partial samples on failure. |
| Recovery | Lost AL DATA retained completed consumption. A late EEPROM claim on exchange 19 retained outstanding CSR, possible write and unresolved claim. CS failure during stress stopped at 6. No replay. |

[Executable transcripts](../../tests/test_console.py) check fragmented
and binary input, lengths, overflow, excess arguments, invalid indices,
recovery at LF, one terminal line, version identity, busy and unwired
owners, repeated IDs and maintenance gates. Corrected the late injection
to target cold CSR launch at exchange six. Both CSR outstanding and
possible host write remain open. Initialized the full scratch DWORD in
the model. With maintenance enabled and literal `CONFIRM`, scratch took
20 exchanges and digital reset took six, advancing generation to 6.
The disabled build refused both with zero port callbacks.

Two fresh parallel read-only reviews covered sources and rights, and
independent vectors. Reproduced and fixed a truncated request prefix
that reserved the maximum ID. Suppressed spurious operation details on
a closed controller. Reject inconsistent EEPROM capacities before callbacks
and allow later validation. Enforce and report the full exchange bound
for batches separately from the per-sample case limit.

Compared all 309 [inventory rows](../reference/chip-inventory.json)
with the base. Updated 20 rows, preserving earlier test links and
selectors. Of 171 operation rows, 29 link to selected cases and 142 have
exclusions. Across all rows 69 link to cases and 240 give reasons.
Links cover the selected direction only. For example, observing PHY ID
does not test replacing it. The checker passed 132 selectors and all
15 rejection tests. A separate optimized replay checked every one of
the 17 names and stale repeats on each model with maintenance off and on.

### Phase b checks

- GCC 15.1 strict C++17 Debug with trapping UBSan, libstdc++ assertions,
  exceptions and RTTI disabled passed 42/42 suites with both switches
  off and both on. Reran the three focused suites in both configurations
  after adding the transcript inventory check. Optimized NDEBUG wire
  and executable replays against extracted headers also passed with
  library features and maintenance set oppositely in both directions.
- Verified 62 packaged files each with PlatformIO 6.1.19, managed 6.2.0
  and ESP-IDF component extraction. Both native PlatformIO clients and
  both extracted CMake client modes passed. Used isolated matching tools
  for 6.1.19. Cases, console and tests stayed outside the packages.
- ESP-IDF 6.1.1 wrapper activation failed on the inaccessible esp-clangd
  directory. Used process-local paths to installed tools. The extracted
  component built for ESP32-S3 in packaged, offline and compile-only
  declared apps with 31 component objects, ELF and binary each. Separately
  compiled the console against extracted headers with Xtensa GCC 15.2
  in both settings. Record, runner and parser fit 256, 512 and 192 bytes
  respectively. No target execution or console integration into those apps.

### Phase c independent review

Phase c began with main equal to origin/main at
`6ed703c41ecf16974735676f608c7bdd0206aa09`.
The phase b native receipt covered the working changes on `8355ece`.
Both inventory checks, whitespace, strict Release build, 42/42 tests,
eligibility, reports, repository integrity and 13 repository tests passed.
Reviewed all 13 paths against [prompt 37](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/37_console.md),
the fixture contract, peer conventions, recovery rules and package lists.
Two fresh parallel read-only reviews covered source rights and independent
vectors. The following changes and checks are on top of `6ed703c`.

Verified the 32 cached PDFs offline and rechecked the pages above.
Additional references in the same editions follow.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI and external EEPROM pins, RESET_CTL | 12–16, 42 | 13–14, 50 | 13–15, 50 |
| READ, FASTREAD and WRITE figures | 10-4, 10-5, 10-11 | 9-6, 9-7, 9-13 (152–153, 161) | 9-6, 9-7, 9-13 (173–174, 182) |
| CSR read and write flows | 209–210 figs. 12-10/11 | 277–278 figs. 11-12/13 | 298–299 figs. 11-12/13 |
| EESCL and EESDA timing | 295 table and fig. 13-1 | 366 table and fig. 12-1 | 388 table and fig. 12-1 |

Confirmed and corrected these findings in the [runner](../../examples/common/FixtureCases.h),
[owner notes](../../examples/common/README.md), [protocol](../../examples/01_bringup_cli/README.md)
and both console suites.

- The old two-poll limit left a command and claim open after a second
  busy sample. At the typical 148.8 kHz EESCL, four or eight data bytes
  with acknowledge clocks alone take about 242 or 484 µs. At 40 MHz,
  two SPI status polls take only 12.4 or 13.6 µs of wire time.
  Allow 256 EEPROM polls and 32 MI polls within the original 4 ms
  deadline. These are example limits. BUSY visibility, command rights
  and timing still need [bench 72](../prompts/94_case-72-services-capture.md).
- Digital reset cleared EEPROM assignment in the model. Revalidation
  previously let a stale declaration cause 16 exchanges and a stopped
  bus. Withdraw both managed assignments on reset or generation change.
  After revalidation both command forms now refuse with zero exchanges
  and the clock remains usable. A denied reset preserves assignments.
- Cancelling an eight-sample field batch during the second read left
  that value in the record. The runner now withholds the partial result
  and leaves the caller's array untouched.
- Linked the external serial EEPROM function to the assigned read in
  the [inventory](../reference/chip-inventory.json). Compared every row
  to `8355ece`. All previous cases, tests and selectors remain. Of 171
  operation rows, 30 link to cases and 141 give exclusions. Across all
  309 rows, 70 link to cases and 239 give reasons. The inventory self-test
  passed with 132 selectors and 15 rejection cases.

### Phase c checks

- On the same three model profiles, the [wire suite](../../tests/test_console.cpp)
  compared console SPI traffic and effects with direct API calls at
  20 and 40 MHz. At 40 MHz final-poll success took 284 exchanges for
  PHY and 1,108 or 1,112 for EEPROM. Still busy at the limit stopped
  at 212 or 1,080 respectively. Lost READ and release launches preserved
  the open flags and possible effects. Advanced the model's CSR after
  reply loss to verify one accepted read and the actual claim state.
  No sample or replay on failure.
- A temporary optimized sweep at both rates covered 1,552 lost replies
  across every exchange of the nominal managed reads, 12 slow deadline
  failures and 240 batch cancellations. Each cancelled batch stopped
  after the current operation with no partial output.
- Both GCC 15.1 Debug UBSan builds passed 42/42 suites and the three
  focused reruns. Phase d found a literal `$setting` in both CMake
  caches. Both enabled all library features and maintenance. The
  optimized runs varied maintenance against the same enabled library.
  The corrected four combinations are verified below.
- Matched 62 inputs in each phase b extraction, checking the component
  manifest as YAML. Reran both PlatformIO native clients and both
  extracted CMake client modes. Verified unchanged application inputs,
  31 component objects, ELF and binary per ESP-IDF 6.1.1 ESP32-S3 build.
  No application rebuild. Recompiled the updated console separately
  with Xtensa GCC 15.2 and extracted headers in both settings. The
  record, runner and parser still fit 256, 512 and 192 bytes.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. The edit receipt on `6ed703c` passed both inventory checks and
the native and repository checks. The clean acceptance receipt on
`7d73350` passed whitespace, strict C++17 Release configure and build
with both switches off, 42/42 tests, the offline budget example,
eligibility, reports, repository integrity and 13 repository tests.
The LAN9253 example used 592 and 640 bytes with four SyncManagers.

Two fresh parallel read-only reviews covered source rights and
independent vectors. Rechecked the eight changed paths, ownership,
peer conventions and register effects. Verified 32 cached PDFs and
rechecked the cited SPI and CSR figures, reset, AL, SM, clock, EEPROM
and MI pages in all three editions. No source correction was required.

- Rebuilt GCC 15.1 strict C++17 Debug with trapping UBSan, libstdc++
  assertions, exceptions and RTTI disabled. Checked CMake cache values,
  compiler definitions and the console version reply. Both switches off
  and both on each passed 42/42 suites. Optimized NDEBUG builds against
  extracted headers passed the wire suite and all six [transcript
  tests](../../tests/test_console.py) with each opposite combination.
  Each optimized build also passed the 1,552 lost replies, 12 deadline
  failures and 240 cancellations described above.
- At 20 and 40 MHz, 24 additional model comparisons covered final-poll
  completion and exhaustion for both managed reads on all three chips.
  MOSI, MISO, receive lengths, CS counts, deadlines and effects matched
  the direct calls with 32 MI or 256 EEPROM polls.
- In 12 further comparisons an external reset followed validation.
  An immediate `probe` or `validate` on that stale binding matched the
  [controller generation check](../../tests/test_controller.cpp) and
  returned invalidated before CS. The fixture stops the shared bus,
  withdraws both assignments and still permits cached lookup. Follow
  the [recovery table](../architecture.md#recovery) and replace the
  bindings before resuming. Kept this conservative response because
  a generation change can also indicate lost bus ownership.
- Verified all 309 inventory rows and previous links, 132 selectors
  and 15 rejection cases. Of 171 operation rows, 30 link to cases
  and 141 give exclusions. All four builds replayed 17 routes,
  duplicate IDs, ten truncated numeric prefixes and recovery on each part.
- Matched 62 inputs in each of the three extractions and reran both
  native PlatformIO clients and both CMake consumer modes. Verified
  unchanged app inputs, 31 component objects, ELF and binary per
  ESP32-S3 build. Recompiled the console separately with the ESP-IDF
  6.1.1 Xtensa GCC 15.2 toolchain and extracted headers in both
  maintenance settings. No application rebuild or target execution.

Only the ledger, index and this report changed at closure. Hosted CI
deferred. Clang and ASan unrun. No hardware access, measurements,
interoperability or conformance evidence.
