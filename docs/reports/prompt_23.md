# Prompt 23 — Service one bounded pass of pending AL events

Status: COMPLETE
Revision: 170e5f8d168daaa6a8f26f4bb87ec20fa073e202
Output: event-service
Checks: PASS

## Evidence

### Phase b delivery

Phase b started on main at `8e156cad882f45dfad144439261084f0689f503a`,
matching origin/main.
Eligibility selected [23](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/23_al-events.md) with 22 complete.
Checked the [AL Control](prompt_15.md), [mapping](prompt_16.md),
[buffer](prompt_21.md) and [host IRQ](prompt_22.md) producers against the
controller, access rules, tests and packaging. These focused results cover
the working changes on that base for four-wire Microchip SPI `0x80`,
external configuration EEPROM and synthetic revisions of all three parts.

- [EventRegisters and EventPass](../../src/Events.cpp) share the existing
  CSR session, field rights, deadline and polling logic. The [public
  API](../architecture.md#al-event-service) keeps raw AL words, implemented
  causes and routed pending bits separate from ECAT observations. The
  mask write requires readback. A lost or mismatched verification keeps
  the write obligation. The three source and package lists include the file.
- One caller-driven pass allows a poll, individual explicit actions and
  one recheck. Each call uses at most three exchanges. With N polls per
  wait and M managers the CSR bound is `(5 + M) * (N + 3)`. One approved
  buffered read adds at most `3 + W + (W + 1) * N` for W padded words.
  Separate stack actions have their own bounds under the same deadline.
  [Controller startup](../../src/Controller.cpp) invalidates paused passes.
  No SPI runs in an ISR. There is no task, handler or stack dispatch table.
- Extended [ChipModel](../../tests/support/ChipModel.h) first for ECAT
  observations and AL mask routing including pin deassertion. Updated
  all four [inventory](../reference/chip-inventory.json) rows with
  `al_events` and the [generic write refusals](../../tests/test_csr_write.cpp).

### Source and effect review

Verified all 32 cached PDFs offline and checked these [Microchip
editions](../reference/README.md), including the register notes.

| Evidence | LAN9252 DS00001909A | LAN9253 DS00003421B | LAN9254 DS00003422B |
| --- | --- | --- | --- |
| CSR command | 218 | 288 | 309 |
| AL Control note 8 | 239 | 308 | 329 |
| Event masks and requests | 250–253 | 321–324 | 343–346 |
| Manager status and Activate | 274–275 | 345–346 | 367–368 |

Only 0204 permits a PDI write among these four event registers. Its
32-bit reset mask `00FFFF0F` leaves activation, EEPROM emulation and
watchdog off the line. Enable or poll them. The 16-bit ECAT mask at
0200 is read-only to the PDI. Neither request read acknowledges events.

- Bit 0 uses [AlDl](../../src/AlDl.cpp) for one 0120 word. Reading
  either byte can release the request.
- Bit 4 uses [Mappings](../../src/Mappings.cpp) to consume +6 once per
  implemented manager under continuous ownership. The chip supplies
  one shared bit. Compare defined bits `C3` against caller-supplied
  previous levels. A toggle back can hide a change. Retain manager
  bitmaps for differences, completed reads, captured replies and
  possible reads, including partial sweeps.
- For bit 8 + n, a permitted buffered PDI read goes through
  [BufferTransfer](../../src/PramEngine.cpp). The first byte can
  consume a write notification before host data arrives. Other transfers
  and [other causes](../reference/events-and-clocks.md#who-acknowledges-each-al-event)
  remain with their owners. No acknowledgement through host INT_STS.

Two fresh parallel read-only reviews checked source rights and independent
vectors. Both confirmed the rights and consumption paths. The vector
review distinguished a masked event from a dropped routed edge and
requested a second controller. Added both cases. Documented net changes
and the destination lifetime through retirement as the source review advised.

### Phase b checks

- [al_events](../../tests/test_al_events.cpp) compares exact wire bytes,
  CS and RX counts at 20, 30, 30.000001, 40 and 80 MHz. With one poll,
  writing `81324567` stages `02 03 00 67 45 32 81`, launches
  `02 03 04 04 02 04 80` and takes eight exchanges including readback.
  Checked reset routing, reserved bits, readback mismatch, abandonment,
  frozen time, reentry, restart and a timer poll after a dropped edge.
- At `0401` consumed AL Control once and raised bit 6 during the SM2
  launch while IRQ stayed asserted. Withdrew the image immediately after
  launch. A clean drain rejected the image and the eight-exchange
  recheck found `0040`. A lost launch reply or failed CS release stopped
  access. Restored bus ownership where needed, aborted the owned FIFO,
  revalidated and polled without another SM2 read. Verified a new
  activation during clear and a lost AL Control reply.
- Seven faults at each frame covered 504 register pair and 560 grouped
  activation cases. Refusal, short, lost, late, reset, failed release
  and combined errors preserved progress and separate native and cleanup
  results. Checked `csrCommandOutstanding`, `writePossiblyCommitted`,
  `busNotReleased`, `fifoEngineActive` and `bufferPossiblyOpened`
  against [recovery](../architecture.md#recovery). The synchronous port
  leaves `transferNotRetired` clear. Retained possible handshakes and
  withheld failed samples.
- GCC 15.1 strict C++17 Debug, trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed all 25 suites and isolated headers with
  all options off and on. Inventory passed 309 rows, 132 selectors and
  11 rejection cases.
- Verified 49 files per extraction. Managed PlatformIO 6.2.0 and
  isolated 6.1.19 native clients passed with cached tools. Both CMake
  consumer modes passed. Six optimized NDEBUG UBSan runs on the two
  PlatformIO and one ESP-IDF extractions passed the event suite and
  a temporary sweep of all 528 manager subsets each, options off and on.
- The ESP-IDF wrapper lacked esp-clangd during activation. Used the
  side-by-side 6.1.1 environment helper, process-local paths, SDK Python
  and Xtensa GCC with the workflow pin. Set the SDK version for Component
  Manager after the first invocation failed. Verified 18 component
  objects, ELF and binary in each ESP32-S3 consumer, offline bring-up
  and declared compile-only build.

### Phase c independent review and fixes

Reviewed all 22 changed files through
`eb069d40a4e7e05dff04cc50fc51ae9ab5d8d855`. The wrapper
verified main equal to origin/main and reported a native pass on the
phase b working tree. Inventory, whitespace, Release configure and build,
25 suites, prompt eligibility and both repository checks passed there.
The following corrections are on top of that published revision.

Two fresh parallel read-only reviews covered source rights and independent
vectors. Verified the 32 cached PDFs offline and checked the three original
editions at the pages above. Traced every acknowledgement through its owner,
including the possible launch, completed command and missing DATA cases.
Mask verification preserves an unresolved write. A discarded image can
drain and recheck once. A bus failure stops the pass with its original
obligations. No interrupt handler or SPI dispatch from an ISR was added.
Both reviewers flagged the IRQ wording. The model checks logical assertion.
IRQ_CFG `0x100` selects active-low open drain on all three devices
(52 p. 58, 53 and 54 p. 65). Corrected the test and guide.

The vector review found that each action could spend the full wire budget
again when the clock stopped. Reproduced five failing checks per part on
the phase b code. At 20 MHz a 56-byte poll fit in 24 µs and a second one
also succeeded despite the combined 44.8 µs minimum. The
[pass](../../src/Events.cpp) now shares a private budget across register,
AL Control, mapping and FIFO sessions. [SPI admission](../../src/SystemAccess.cpp)
checks prior bytes plus the new action's progress and minimum remaining
traffic. Each result still reports just its own action. A further test
exposed a pause followed by a frozen clock. Once elapsed time covers the
earlier traffic, the next action counts wire time from its own entry.

### Phase c checks

- [passBudget](../../tests/test_al_events.cpp) covers all three devices
  at 20 MHz. When time runs short the pass refuses a recheck, Control,
  the full Activate sweep or a buffered read before CS. Two polls need
  an exclusive deadline of at least 46 µs. With Control and a drained
  16-byte image the pass takes 194 bytes, failing at 78 µs and passing
  at 79 µs. A 1 ms pause leaving 13 µs admits Control but stops after one
  BUSY poll, retaining possible consumption and the outstanding CSR.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 25 suites with
  all options off and on.
- Verified 49 files in each of three fresh package extractions.
  Managed PlatformIO 6.2.0 and isolated 6.1.19 native clients and both
  CMake consumer modes passed. Six optimized NDEBUG UBSan runs across
  those packages with options off and on each passed the event suite,
  all 528 activation subsets and 90 temporary deadline cases covering
  the five SPI rates above, zero to two BUSY replies and both sides of
  the cumulative wire limit.
- ESP-IDF wrapper activation still lacked esp-clangd. Used the pinned
  side-by-side 6.1.1 tools with process-local paths. Verified the SDK
  revision, 18 component objects per build, ELF and binary for the
  ESP32-S3 consumer, offline bring-up and declared compile-only builds.
  Whitespace passed and eligibility still selects 23.

### Phase d correction

The wrapper passed the phase c working changes and verified main equal
to origin/main at `e2eb877edecf310af7c45f408d75d035a6d934d3`.
Clean acceptance there passed
whitespace, strict C++17 Release configure and build, all 25 suites,
prompt eligibility, reports, repository checks and 13 repository tests.
The LAN9253 budget example used 592 and 640 bytes with four SyncManagers.
Those receipts precede the following changes.

Two fresh parallel read-only reviews checked rights and failure vectors.
Verified 32 cached PDFs offline and rechecked the three original mask
and request tables. Traced Control, Activate and buffer acknowledgements
to their owners. Unhandled events remain pending. The simulated ISR
records a wakeup without bus access. Clarified logical IRQ assertion in
the [race description](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

The vector review found that the driver could admit too many polls after
a pause within an action. Reproduced on all three devices at 20 MHz. After launching
AL Control, a 1 ms pause left 7 µs. With time frozen the driver still
clocked 21 bytes (8.4 µs) and returned success. The shared
[SPI admission check](../../src/SystemAccess.cpp) now accounts for elapsed
wire time before each exchange. It keeps a separate count of successful
bytes since the clock last covered all preceding traffic. Operation
progress remains cumulative. Both counters have independent overflow
checks. Explicit reset holds retain their original time budget.

- [pendingPause](../../tests/test_al_events.cpp) failed four checks per
  chip on the accepted base. After correction a 7 or 9 µs remainder
  allows just the first BUSY poll, retaining possible consumption and an
  outstanding CSR. At 10 µs the read completes. A paused mask update
  with insufficient verification time preserves the write obligation.
  A pause inside the initial pair leaves 98 bytes including recheck,
  which fails at 40 µs and succeeds at 41 µs.
- Rebuilt the strict GCC 15.1 C++17 Debug configurations with trapping
  UBSan, libstdc++ assertions, no RTTI or exceptions. All 25 suites passed
  with options off and on, including system frames and reset recovery.
- Verified 49 files per fresh extraction. Native clients passed under
  managed PlatformIO 6.2.0 and isolated 6.1.19 with cached tools. Both
  CMake consumer modes passed. Six optimized NDEBUG UBSan runs across
  the two PlatformIO packages and the ESP-IDF component with both feature
  settings each passed the event suite, 528 activation subsets, 90 wire
  limit cases and 3,060 pause cases. The temporary sweep paused between
  calls throughout a poll, Control, activation sweep and recheck. It
  tested both sides of the deadline at five SPI rates with zero to two
  BUSY replies per command.
- The SDK wrapper still lacked esp-clangd. Used the pinned 6.1.1 tools
  with process-local settings. Verified 18 component objects, ELF and
  binary for each ESP32-S3 consumer, offline bring-up and declared
  compile-only build. Whitespace passed and eligibility still selects 23.

### Phase d correction before the first exchange

The wrapper passed the previous correction and accepted clean revision
`06cc346798c7820f88d47e1fd3bf195e616c6e74`.
Main and origin/main matched with zero ahead or behind.
Whitespace, strict C++17 Release configure and build, all 25 suites,
prompt eligibility, reports, repository integrity and 13 repository
tests passed. The LAN9253 example used 592 and 640 bytes with four
SyncManagers. These receipts precede the changes below.

Verified all 32 cached PDFs offline and checked mask rights, reset values
and acknowledgement notes in the three editions above. The source review
confirmed event ownership. Both fresh parallel read-only reviews identified
the same timing gap between entry and admission of the first frame.

- Reproduced on all three devices. At 20 MHz a 1 ms pause before the
  first exchange left 27 µs. With one BUSY reply per command and time
  frozen, the initial poll succeeded despite needing 28 µs. The next
  admission had counted the pause against the first frame.
- [SPI admission](../../src/SystemAccess.cpp) now starts an empty wire
  budget at the successful admission sample. Earlier traffic carried
  across actions and explicit reset holds keep their existing rules.
  [firstAdmission](../../tests/test_al_events.cpp) failed four checks
  per chip before the fix. At 23 µs the first exchange is refused.
  At 27 and 28 µs the pass stops after eight exchanges with an outstanding
  CSR and no sample. At 29 µs all ten exchanges complete.
- Both strict GCC 15.1 C++17 Debug UBSan configurations passed all 25
  suites after the fix, including reset recovery. Both native PlatformIO
  clients and both CMake consumer modes passed on fresh extractions.
- Six optimized NDEBUG UBSan runs on the three packages with options
  off and on each passed the event suite, 528 activation subsets, 90
  wire limits and 3,060 pauses between calls. Each also passed 22,830
  temporary cases pausing at individual clock observations. These covered
  mask updates, network and AL polls, and a pass with Control, activation,
  SM2 image and recheck across five SPI rates and zero to two BUSY
  replies. Checked both sides of the remaining wire time limit.
- Matched 49 files per extraction. The SDK wrapper still lacked esp-clangd.
  Used the pinned 6.1.1 tools with process-local settings. Rebuilt the
  ESP32-S3 consumer, offline bring-up and declared compile-only examples.
  Verified the SDK revision, 18 component objects, ELF and binary per
  build. Whitespace passed and eligibility still selects 23.

### Phase d final acceptance

The wrapper passed the first-admission correction on the preceding base,
including both inventory checks. Main and origin/main then matched at
`170e5f8d168daaa6a8f26f4bb87ec20fa073e202` with zero ahead or behind.
Clean acceptance on that revision passed whitespace, strict C++17 Release
configure and build, all 25 suites, eligibility and reports, repository
integrity and 13 repository tests. The offline LAN9253 example used four
SyncManagers in both cases. With 96 input bytes it used 592 bytes and
left 7,600 free. With 112 input bytes it used 640 and left 7,552 free.

Two fresh parallel read-only reviews found no blockers. Reverified all
32 cached PDFs offline and checked the three editions' event tables
and acknowledgement notes against the implementation. The simulated
ISR only signals the owner. The held IRQ case consumes Control once,
drains a withdrawn image once and finds bit 6 on recheck. A transport
fault preserves possible consumption and stops access until recovery.
The independent timing model matched 296,802 admission decisions,
including pauses before the first exchange and between calls.

Both strict Debug UBSan configurations again passed all 25 suites.
Matched 49 files in each of the three existing extractions to the
accepted tree. Both PlatformIO clients and both CMake consumer modes
passed again. Each of six optimized UBSan reruns passed the event suite,
528 activation subsets, 90 wire limits, 3,060 pauses between calls and
22,830 clock observation cases. Reverified the pinned SDK and the
18 component objects, ELF and binary in each of the three ESP32-S3
builds from the correction.

Only the report, index and ledger changed for closure. Eligibility
selects [24](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/24_watchdogs.md) next. Hosted CI deferred.
No Clang, ASan, physical, interoperability or conformance evidence.
[Prompt 69](../prompts/94_case-69-manager-capture.md) covers physical buffer
handoff and [70](../prompts/94_case-70-interrupt-capture.md) covers IRQ timing.
