# Prompt 33 — Provide a bounded passive chip snapshot

Status: COMPLETE
Revision: 918d8152f95859bc6d7be255fca78abbfc91be68
Output: diagnostic-view
Checks: PASS

## Evidence

### Phase b delivery

Phase b started on clean main at `4c3aef819d8a27b198c2cd9be9b826da2029aedb`,
matching origin/main. The retry resumed the uncommitted changes on that base.
Eligibility selected [33](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/33_diagnostics.md) with 32 complete.
Checked the [AL/DL](prompt_15.md), [mapping](prompt_16.md),
[host IRQ](prompt_22.md), [watchdog](prompt_24.md),
[clock](prompt_25.md) and [PHY](prompt_30.md) contracts, register
ownership, startup, grouped reads, model, tests and export lists. Results
cover the working changes on this base for four-wire Microchip SPI
`0x80`, external configuration EEPROM and synthetic revisions of all
three chips.

- Extended the [chip model](../../tests/support/ChipModel.h) first.
  [Raw commands](../../tests/test_chip_model.cpp) check denied PDI writes,
  the reserved LAN9252 code, saturation, replacement and the network clear.
- Added [Controller::Diagnostics](../../src/Diagnostics.cpp) and
  [result types](../../include/LAN925x/Controller.h), appended the
  operation identifier and registered the source and suite in CMake
  and the source in both manifests. The existing session checks command
  continuity and cumulative wire time. Diagnostics reuses the
  [startup masks](../../src/StartupRecipe.cpp) for the revision and straps
  in the two Product ID DWORDs. Startup still reads two 16-bit pairs.
  The part number must match the validated host ID.
- Documented [slot order and recovery](../architecture.md#passive-diagnostics),
  [error layouts](../reference/registers.md#side-effects-and-diagnostics)
  and support limits. All 17 owned [inventory rows](../reference/chip-inventory.json)
  name the test, including the three port 3 exclusions. There is no
  PHY management request, event service, retry or health decision.

### Primary sources and independent reviews

Verified all 32 cached PDFs offline and checked the original
[Microchip editions](../reference/README.md) including the register notes.

| Printed pages | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Host ID and INT_STS | 302, 59–60 | 376, 66 | 398, 66 |
| CSR DATA and CMD | 217–218 | 287–288 | 308–309 |
| Identity, limits, port descriptor and features | 227–230, 292 note 40 | 297–300, 363 note 44 | 318–321, 385 note 44 |
| DL, AL and loaded PDI | 238–242 | 307–311 | 328–332 |
| Events, error counters and PDI watchdog | 250–258 | 321–329 | 343–351 |
| PDI code and replacement | 256 reserved | 176, 327–328 | 197, 349–350 |

Two fresh parallel read-only reviews checked rights and independent
vectors. Both found no blockers. Rechecked that the ECAT-side DL and AL
status events clear on network reads. The PDI reads here leave them
pending. The operational bit continues on pp. 239/308/329. The first
DL sample follows PDI Control and can already show a reloaded watchdog.
Added the suggested deadline test at final publication and checked a
loss of PDI readiness on that last DL sample.

### Focused checks

- [diagnostic_view](../../tests/test_diagnostics.cpp) compared exact
  MOSI, CS, RX length, deadline, raw values, sample order and exchange
  counts at 20, 30, 30.000001, 40 and 80 MHz across all eleven chip
  and strap combinations. With two ports and one poll at 40 MHz the
  minimum is 884 bytes on 52 and 1,004 on 53/54. A frozen clock with
  177 or 201 microseconds left respectively refused before CS. One more
  microsecond admitted the corresponding model pass.
- Pending AL Control, SM changes and buffer events, watchdog, SYNC,
  LATCH and PHY indications survived. Compared the full core and PHY
  arrays, IRQ state, timer and latch effects. Only DL bit 1 changed in
  the core from the PDI watchdog reload. A separate race dropped port 1
  between DL samples and replaced the PDI code after reading the count.
  Formatting a saved copy after reset made no callbacks. Exercised all
  196,608 device, PDI and raw code combinations offline.
- Injected refusal, short transfer, lost reply, late return, reset,
  failed CS release and combined errors at every exchange of the
  three-port one-poll passes. Checked generation, failed and stale
  slots, native and cleanup errors, no replay, abandonment, exclusion,
  two controllers and revalidation. Follow [recovery](../architecture.md#recovery).
  Restore CS first for `busNotReleased`. Resolve `csrCommandOutstanding`
  before reuse. An ambiguous launch can set `writePossiblyCommitted`
  for CMD only. No unretired transfer, buffer, FIFO, EEPROM or MII
  obligations arose.
- The first test run exposed insufficient startup polls after model
  reset. Allowed the wake exchange, guarded the empty log and corrected
  the start bound and reentry hook scope in the test. Strict GCC C++17
  Debug with trapping UBSan, libstdc++ assertions, no exceptions or RTTI
  passed isolated headers and all 35 suites with features off and on,
  including the final publication cases. Inventory passed 309 rows and
  132 selectors.
- Verified 61 files in each PlatformIO 6.2.0, PlatformIO 6.1.19 and
  ESP-IDF extraction. Both native PlatformIO clients and both CMake
  integration modes passed. Optimized NDEBUG UBSan runs of the diagnostic
  suite passed against each extraction with features off and on.
- ESP-IDF 6.1.1 matched the workflow pin `051e4c4e`. SDK wrapper activation
  failed to locate esp-clangd. Used the installed side-by-side helper,
  process-local paths, SDK Python and Xtensa GCC 15.2. The consumer,
  offline and declared compile-only ESP32-S3 builds each produced 30
  component objects including Diagnostics, an ELF and a binary.

### Phase b Release correction

The first wrapper run passed inventory, whitespace and configuration,
then GCC 15.1 stopped at the return from `decodePdiError` under
`-O3 -Werror=maybe-uninitialized`. The decoder now constructs the selected
variant directly in each return, including the raw-only case. Compiling
the translation unit with the original strict Release flags passed.
No warning was disabled.

Two fresh parallel read-only reviews checked the source rights and
independent vectors again. Neither found a blocker. Clarified the two
startup reads and the reserved LAN9252 bits at 030E. Seeded both DL and
AL status events alongside the ECAT latch event before every exact pass.
The tests check the captured request and the unchanged pending bits
against DS00001909A p. 251, DS00003421B p. 322 and DS00003422B p. 344.

On the corrected changes, the optimized raw model tests and inventory
self-test passed. Both Debug UBSan configurations passed all 35 suites.
Repacked all three 61-file archives and reran the native consumers and
both CMake modes. The optimized diagnostic tests passed with features
off and on for each extraction. PlatformIO 6.2.0 used the strict Release
flags without sanitizers to reproduce the original build conditions.
PlatformIO 6.1.19 and ESP-IDF used trapping UBSan. All three ESP32-S3
examples rebuilt with the verified component using the same SDK fallback.
Each build produced 30 component objects including Diagnostics, an ELF
and a binary.

### Phase c independent review

The wrapper verified main equal to origin/main at `ccdddb70`. Its native
receipt for the phase b changes on `4c3aef81` passed both inventory checks,
whitespace, Release configure and build, all 35 suites, eligibility,
reports and both repository checks. That receipt covers the pre-commit
tree. Clean acceptance followed in phase d.

Reviewed the full 24-file change against the six producer contracts and
the primary pages above. Verified all 32 cached PDFs offline. Two fresh
parallel read-only reviews checked register rights and independent test
vectors. Neither found a blocker. Rechecked the part-specific decoder
limits, ECAT-only event clearing, watchdog reload, reserved offsets and
the two- and three-port access lists. Capture leaves PHY management and
consuming reads to their owners. No health decision is made.

- Clarified the [inventory](../reference/chip-inventory.json) at 0E00.
  The snapshot reads two aligned DWORDs. Startup uses two narrower
  reads. See CSR CMD note 4 on pp. 218, 288 and 309 respectively.
- Strengthened [diagnostic_view](../../tests/test_diagnostics.cpp).
  Check both SYNC requests and SM buffer interrupts in the initial state,
  plus the feature word and Vendor ID against independent constants.
  All 2,702 injected failures now check phase, physical offset, attempted
  and cumulative byte counts and possible effects. Losing the first
  completion poll leaves the PDI sample failed even though the model
  executed the read and reloaded the watchdog. No driver change was needed.

### Phase c checks

- Both strict C++17 Debug configurations with trapping UBSan and
  libstdc++ assertions passed all 35 suites. Inventory self-test passed
  309 rows, 132 selectors and 11 rejection cases.
- Matched all 61 package inputs in each phase b extraction, comparing
  the component manifest as YAML. Reran both PlatformIO native clients,
  both CMake modes and the updated optimized diagnostic tests with features
  off and on against each of the three packages. All passed. Rechecked
  the pinned SDK, target, example sources, 30 component objects including
  Diagnostics, ELF and binary for each unchanged phase b ESP32-S3 build.
- A temporary optimized UBSan test against the extracted component
  passed with features off and on. With frozen time, all 55 strap and
  clock combinations refused the rounded minimum wire time before CS
  and completed with one extra microsecond. At 80 MHz with three ports
  and every CSR completing on poll 65,535, LAN9252 used 2,031,680
  exchanges and LAN9253/54 each used 2,097,218. Exhausting the first
  command stopped at 65,539 exchanges on each chip with only
  `csrCommandOutstanding` open.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. Both inventory checks passed on the phase c changes. Clean
acceptance passed whitespace, strict C++17 Release configure and build,
all 35 suites, eligibility, reports, repository integrity and 13 repository
tests. The LAN9253 budget example used 592 and 640 bytes with four
SyncManagers.

Two fresh parallel read-only reviews found no blocker. Verified all
32 cached PDFs and rechecked the three error layouts, LAN9252 exclusion,
event clearing and watchdog notes against the pages above. The phase c
diff preserves the driver and strengthens the checks for pending events,
failed frame progress and a watchdog reload despite a lost reply.

- Both Debug UBSan runs passed all 35 suites. Inventory self-test passed
  309 rows, 132 selectors and 11 rejection cases.
- Matched the 61 package inputs in each extraction to the accepted tree.
  Both native clients, both CMake modes, six optimized diagnostic runs
  and both phase c poll and deadline sweeps passed again. Verified the SDK
  pin, example inputs, ESP32-S3 target, 30 component objects, ELF and
  binary for each unchanged phase b firmware build.
- An additional temporary optimized UBSan test passed on all 11 chip
  and strap combinations with features off and on. A network clear after
  sampling a count of one left that sample intact and yielded a zero code
  on LAN9253/54. A reset at the same boundary in a second pass stopped
  traffic before the next CS and marked the count stale. Reusing the
  workspace after startup captured the new generation and left the saved
  first snapshot unchanged.

Closure changes only this report, the index and the ledger. Eligibility
selects [prompt 34](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/34_stack-access.md) with 33 complete.
Hosted CI deferred. Clang and ASan unrun. No hardware, interoperability
or conformance evidence. Verify physical
side effects and recovery under [bench 72](../prompts/94_case-72-services-capture.md)
and [bench 73](../prompts/94_case-73-load-recovery.md). Interface-specific
fault generation remains with the corresponding transport prompts.
