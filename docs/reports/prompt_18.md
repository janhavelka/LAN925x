# Prompt 18 — Control FIFO launch, credits, completion and abort

Status: COMPLETE
Revision: c6ac804d57067295cae582e1e747a499d764bf46
Output: pram-engine
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`06b464262c37c36f8a322027dfe32a086f5d232b`.
Eligibility selected 18 with 17 complete. Rechecked the [write executor](prompt_13.md),
[reset and recovery](prompt_14.md) and [image window](prompt_17.md)
against the controller, system executor, model and registered tests.
Results below cover the working changes on that base.

- The [private engine](../../src/PramEngine.cpp) shares the validated
  window, session and SPI executor across directions. It stores the
  original address and byte count, checks idle before staging, launches
  once and checks a fresh command sample before each full DWORD.
  Ignore reserved status bits. Reject impossible counts, conflicting
  availability, abort, regressing progress or early loss of BUSY.
  [SystemAccess](../../src/SystemAccess.cpp) checks the mapping epoch
  alongside generation while a RAM operation is active.
- [PramReply](../../src/PramEngine.h) separates confirmed host words
  and valid bytes from core progress. Read credits add to host pops.
  Occupied write slots subtract from pushes. A lost read launch can
  still prefill 16 words. Keep the possible first and last manager
  accesses and discard the destination on failure. A failed system
  write can set the write flag independently of payload progress.
- [Controller::FifoAbort](../../include/LAN925x/Controller.h) takes one
  explicit attempt on the unresolved direction, including abandonment.
  A verified idle clears only the FIFO obligation. The [recovery table](../architecture.md#recovery)
  requires bus restoration first and a fresh startup afterwards. The
  same generation cannot bypass an outstanding engine or failed abort
  through startup. A second controller stays independent.
- Extended both engines in the [model](../../tests/support/ChipModel.h),
  the [raw model suite](../../tests/test_chip_model.cpp) and the four
  owned [inventory rows](../reference/chip-inventory.json). Updated
  CMake, both package manifests, change log and support and verification
  guides. The private test seam follows real model startup. Public burst
  operations and manager simulation remain for prompts 19–21.

### Source and rights review

Verified all 32 cached PDFs offline. Reviewed the [Microchip editions](../reference/README.md)
for four-wire compatibility SPI `0x80` with an external configuration
EEPROM. Revisions in the tests are synthetic.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pin selection and PDI | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| Tables 5-2 and 5-3, CS timing | 35–36, 119 | 43–44, 178 | 43–44, 199 |
| Read effects, write figures 10-11 and 9-13 | 106, 113 | 151–152, 160–161 | 172–173, 181–182 |
| FIFO procedures and final DWORD notes | 210–212 | 279–280 | 300–301 |
| Address, length, command and status | 219–222 | 289–292 | 310–313 |
| Manager interrupt status | 274 | 345 | 367 |

The [system timing proof](../spi.md#pin-and-register-timing) gives
350 ns at 80 MHz from 50 ns CS inactive and 24 clocks, covering the
50 ns FIFO-to-command and 45 ns default write readback requirements.
The manager's pending cause can clear on the first byte. The last
byte can release the buffer before any host pop. Physical timing and
notification behavior remain for [prompt 69](../prompts/94_case-69-manager-capture.md).
The 53/54 procedure notes still disagree with the address registers.
The optional upper region requires explicit selection and remains
unverified pending [prompt 68](../prompts/94_case-68-ram-capture.md).

### Independent review and corrections

Two fresh parallel read-only reviews checked source rights and
independent vectors. Reproduced both findings on the host. A restart
at the mailbox base after a one-byte span lost the previous open
buffer warning before the first push. Carry that obligation through
refusal, abandonment and abort. A previously closed image stays clear.
Reusing an abort object for the opposite direction exposed an old
command sample. Each admitted abort now starts with an empty result.
The new regressions failed before the fixes and passed afterwards.

### Focused checks

- [pram_engine](../../tests/test_pram_engine.cpp) checks exact MOSI,
  CS, RX, lanes and effects at 20, 40 and 80 MHz on all three parts.
  A 72-byte read drains 16 credits from `0x80001001`, waits at zero,
  then observes two more and finishes in 41 exchanges. An aligned
  64-byte read lost at launch reports zero payload with possible open
  and close. A write lost on the first push leaves four committed
  bytes after abort. Tested both window limits, reentry, remap,
  refusal, short, lost, late, reset, failed release and combined
  faults across every exchange of one-word transfers and recovery.
- For W words and N polls per wait, count three setup exchanges,
  W data exchanges and at most N polls for each word and completion.
  Writes have space for the first 16 pushes. The tighter write ceiling
  is `3 + 2W + (N - 1) * max(W - 16, 0) + N`. With a frozen clock
  and N = 3 a stalled read stops at 6 and a full write FIFO at 38.
  One-word transfers with stuck completion reach 10 and 8 respectively.
  A stuck abort takes 4 more. No automatic replay.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 20 suites with
  features off and on. Inventory checks passed 309 rows, 132 selectors
  and 11 rejected mutations.
- Verified 46 files per corrected extraction. PlatformIO 6.2.0 and
  6.1.19 passed native clients with separate cached SCons. The offline
  upgrade check was unavailable. Both CMake client modes passed.
  Optimized NDEBUG UBSan runs on both packages and the SDK extraction
  with the upper option off and on passed the registered engine suite
  and a temporary byte enumeration. Each of six runs passed 1,440
  spans at five rates and three frozen-clock maximum cases. With
  N = 65,535 the last permitted credit followed by stuck completion
  took 131,074 exchanges, then stuck abort took 65,536.
- ESP-IDF 6.1.1 at the workflow pin could not activate esp-clangd.
  Used the side-by-side helper, process-local paths, SDK Python and
  Xtensa GCC 15.2 with caching off. The first target compile exposed
  mismatched integer types in a minimum calculation. Validate the
  credit count before subtracting and convert the bounded queue size
  explicitly. Repacked and verified all 15 component source paths and
  objects, application ELFs and binaries for the ESP32-S3 consumer,
  offline and declared compile-only builds.

### Phase c independent review and correction

Phase c began with main equal to origin/main at
`df42059a1f23c67b62dde9864d002c3df673dca3`.
Its phase b working-tree receipt passed both inventory checks, whitespace,
Release configure and build, all 20 suites, eligibility, reports and
both repository checks. Reviewed the full change from the phase b base
against the three producer contracts and the prompt. Eligibility still
selected 18 with 17 complete.

Two fresh parallel read-only reviews checked source rights and independent
vectors. Verified all 32 cached PDFs offline and rechecked the pages
above. The write lane tables and abort instructions continue on pp. 213,
281 and 302. Process RAM requires a loaded EEPROM on pp. 294, 365 and
387. For short reads the model uses the shift-start effect on 52 p. 106.
On 53 p. 166 and 54 p. 187 the non-core register discussion in the direct
mode section refers back to compatibility behavior. Treat shift-start
consumption as possible and verify it on the bench. No outside code,
fixtures or dependencies were added.

The source review found that an unexpected BUSY or ABORT at entry
allowed a new abort for a command this binding never launched. An
unexpected ABORT after launch could also lead to a second abort.
[PramEngine::publish](../../src/PramEngine.cpp) now offers recovery
only after a possible launch with no observed ABORT. Otherwise it keeps
the FIFO obligation and blocks discovery in that generation. The
[recovery table](../architecture.md#recovery) requires external reset
when ownership is unknown.

The expanded [engine suite](../../tests/test_pram_engine.cpp) reproduced
36 failures on the phase b component. Both directions on each part
received `0x101`, `0x80000000`, `0xC0000000` or `0xFFFFFFFF` at entry
and the last two samples also during transfer. With the correction,
abort and startup issue no further CS. A simulated reset permits
startup again. Abandoning an admitted abort before idle confirmation
also prevents another attempt.

The vector review led to three further checks on all parts.

- A lost first pop at `0x1001` lets the model fetch byte 64. The host
  has zero confirmed bytes, the core has 63 confirmed and 64 possible.
  The possible last access and buffer obligation survive recovery.
- A read count of one after a three-word prefill and one pop, or 14
  write slots after two pushes and one confirmed delivery, would undo
  known progress. Both stop before another FIFO exchange.
- With a frozen clock and three polls per wait, 17 words reach the
  tight bounds above. Reads use three setup, 51 credit, 17 data and
  three completion exchanges, totalling 74. Writes use 16 immediate
  grants and three polls for the final slot, totalling 42. A stuck
  abort costs at most four additional exchanges.

### Phase c checks

- Strict GCC 15.1 C++17 Debug with the phase b trapping UBSan flags
  passed isolated headers and all 20 suites with features off and on.
  The inventory self-test passed 309 rows and 132 selectors and rejected
  all 11 mutations.
- Repacked with PlatformIO 6.2.0, 6.1.19 and ESP-IDF. All 46 inputs
  matched each extraction, comparing the component manifest as YAML.
  Both native clients and both CMake consumer modes passed. The offline
  PlatformIO upgrade check was unavailable.
- Optimized NDEBUG UBSan runs on each extraction with the upper window
  off and on passed the registered suite, 1,440 spans and three maximum
  poll cases per run. Each run also tested 495 clocked prefixes across
  launch and the first data exchange at five rates. With identical
  zero-byte reports and unknown clocks, the model recorded 75 FIFO
  pushes or pops and 165 cases with core activity. The reported bounds
  covered every case. One explicit abort preserved RAM and outstanding
  effects. A second attempt issued no traffic.
- ESP-IDF 6.1.1 activation still lacked esp-clangd. The sandbox account
  could not query SDK Git metadata. Checked the detached HEAD against
  the workflow pin directly. After supplying the missing SDK version
  to the side-by-side environment helper's process, SDK Python and
  Xtensa GCC 15.2 built the ESP32-S3 consumer, offline and declared
  compile-only applications with caching disabled. Verified all 15
  component source paths and objects, ELFs and binaries in each build.

### Phase d acceptance

The wrapper passed the phase c correction checkpoint, including both
inventory checks. It verified clean main equal to origin/main at the
accepted revision above. The acceptance receipt passed whitespace,
strict C++17 Release configure and build, all 20 suites, eligibility,
reports, repository integrity and all 13 repository tests. The offline
LAN9253 example used 592 B and 640 B with four SyncManagers each.

Two fresh parallel read-only reviews checked source rights and independent
vectors across the full prompt diff. Neither found a blocker. Verified
all 32 cached PDFs offline and rechecked the FIFO procedures, including
LAN9253 p. 279, register fields, final DWORD notes, manager effects and
timing. Read completion follows the last FIFO drain. Write completion
requires the last core transfer. The independent exchange counts agreed
with both bounds above. The inventory self-test passed all 309 rows and
132 selectors and rejected all 11 mutations.

- Both strict UBSan configurations passed all 20 suites. All 46 inputs
  matched each phase c extraction, comparing the component manifest as
  YAML. Both PlatformIO clients and both CMake modes passed again. The
  offline upgrade check was unavailable. Verified the pinned SDK and
  all 15 component source paths and objects, ELFs and binaries in the
  three existing ESP32-S3 builds.
- Rebuilt the optimized UBSan harness against each extraction with the
  upper option off and on. Each of six runs passed the registered
  engine suite, 1,440 spans, three maximum-poll cases and 495 cutoffs.
- Each run also passed 723 frozen-clock schedules. Tested both directions
  at five rates on all three parts with 1, 16, 17 and 32 words and
  limits of 1, 2 and 4 polls. The first 16 write slots were available
  immediately. Every other grant arrived on the last permitted poll.
  Completion on the last poll succeeded. Stuck completion required a separate
  abort, which succeeded on its last poll and preserved RAM and the
  buffer and write obligations. Compared exchange counts and wire
  bytes in both directions. With 65,535 polls on each part, a 17-word
  write reached 131,106 exchanges and abort took another 65,536.

Closure changes only the ledger, index and this report. Eligibility
selected [prompt 19](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/19_fifo-read.md) with 18 complete.
Hosted CI remains deferred. No local Clang or ASan, hardware, timing
measurement, interoperability or conformance run. The upper window
and physical FIFO and manager effects remain bench-unverified.
