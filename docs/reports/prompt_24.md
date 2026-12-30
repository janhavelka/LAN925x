# Prompt 24 — Distinguish PDI and process data watchdogs

Status: COMPLETE
Revision: e887a10fcf5d05f0c6d8e0d53fcb78d0332e47bf
Output: watchdog-status
Checks: PASS

## Evidence

### Phase b delivery

Phase b started on main at `31d507cd32b0775815b1163cc06d00022e84c64d`,
equal to origin/main.
Eligibility selected [24](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/24_watchdogs.md) with 23 complete.
Checked [checked-writes](prompt_13.md), the [CSR read seam](prompt_10.md)
and [event service](prompt_23.md) against the current implementation,
tests and package inputs. The following focused checks cover working
changes on that base for four-wire Microchip SPI `0x80` with external
configuration EEPROM and synthetic revisions of all three parts.

- Extended [ChipModel](../../tests/support/ChipModel.h) first with
  independent 25 MHz clock stimulus, qualifying access reloads, expiry,
  saturation and paired peer clear. The model samples DL before reloading
  the PDI timer. Tests inject zero-count status directly.
- [Controller::Watchdogs](../../src/Watchdogs.cpp) shares the existing
  field ownership checks, CSR session, absolute deadline and poll limit.
  The [snapshot](../architecture.md#watchdog-diagnostics) reads 0110,
  0400, 0410, 0420, 0442 and 0443. It never reads 0440. Both calls
  can reload the PDI watchdog. Neither indicates process data freshness.
  Network settings, counter clears, application deadlines and reactions
  stay with their owners.
- The explicit status read launches `02 03 04 40 04 01 C0`. It returns
  `Expired` or `ActiveOrDisabled` on success. A possible launch and a
  confirmed completion without DATA remain distinct in `statusRead`.
  The snapshot takes at most `6 * (N + 3)` exchanges and the status
  read at most `N + 3`, with two per call at most.
- Updated all six [inventory](../reference/chip-inventory.json) rows,
  the source list and both export lists. [Generic writes](../../tests/test_csr_write.cpp)
  to the watchdog fields and passive status reads fail before CS.

### Source and rights review

Verified the 32 cached PDFs offline and checked these [Microchip
editions](../reference/README.md), including the register notes.

| Evidence | LAN9252 DS00001909A | LAN9253 DS00003421B | LAN9254 DS00003422B |
| --- | --- | --- | --- |
| SPI pins and PDI | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| CSR read flow and alignment note 4 | 209 fig. 12-10, 218 | 277 fig. 11-12, 288 | 298 fig. 11-12, 309 |
| DL bit 1 and AL event bit 6 | 238, 252 | 307, 324 | 328, 346 |
| Watchdog fields and SM trigger | 257–259, 273 | 329–330, 344 | 351–352, 366 |

On p. 258 section 12.14.43, p. 329 section 11.16.44 and p. 351
section 11.16.44 the process timer note names **Watchdog Time PDI**
for disable by zero. The preceding PDI section names the same field.
The [public result](../../include/LAN925x/Controller.h) retains both
counts. With zero at 0410 it withholds both nominal intervals. Zero
at 0420 alone withholds only the process interval. The tick ranges
from 80 to 2,621,480 ns. Widening before multiplication gives a
maximum interval of 171,798,691,800 ns. Divider 2498 and count 1000
give 100 ms.

Two fresh parallel read-only reviews checked source rights and independent
vectors. The source review confirmed the CSR byte access and identified
the limits of the register-level acknowledgement note. Confirm low-byte
clearing, zero behavior and DL sampling relative to reload in
[prompt 70](../prompts/94_case-70-interrupt-capture.md). The vector review
independently identified the failed deadline expectation below. Added
the lost acknowledgement case to [recovery](../architecture.md#recovery).

### Phase b checks

- [watchdogs](../../tests/test_watchdogs.cpp) checks exact MOSI, CS,
  RX and effects at 20, 30, 30.000001, 40 and 80 MHz. Exercised
  unequal periods in both orders, identical writes across enabled
  managers, a manager without a trigger, saturation at 255, peer
  clear via each counter and a new expiry between CSR completion and
  DATA retrieval. A passive recheck found both SM0 and AL bit 6.
- Seven faults at each exchange covered 588 cases. Refusal, short,
  lost and late replies, reset, failed release and combined errors
  preserved separate native and cleanup outcomes. Checked
  `busNotReleased`, `csrCommandOutstanding` and `writePossiblyCommitted`
  on uncertain CMD writes. `transferNotRetired`, `fifoEngineActive`
  and `bufferPossiblyOpened` stayed clear. Revalidated and inspected
  events without replay. Checked frozen time, reentry, abandonment,
  DL contradiction and a second controller.
- The initial 20 MHz snapshot test expected success at 68 µs. It failed
  on all three parts. The shared admission check rounds 67.2 µs up
  before comparing the exclusive deadline. Corrected the test to check
  refusal at 68 and success at 69 µs, and 12 versus 13 µs for status.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 26 CTest suites
  with all options enabled. Inventory passed 309 rows, 132 selectors
  and 11 rejection cases.
- Verified 50 files in each of three extractions. Managed PlatformIO
  6.2.0 and isolated 6.1.19 native clients and the CMake source
  consumer passed. Six optimized NDEBUG UBSan runs across those packages
  with both option settings each passed the watchdog suite and temporary
  sweeps of every divider and count against the opposite maximum,
  180 deadline cases and 240 interrupted CMD prefixes.
- The ESP-IDF wrapper lacked esp-clangd during activation. Used the
  side-by-side 6.1.1 helper and process-local paths with SDK Python
  and Xtensa GCC. Verified the workflow pin, 19 component objects,
  ELF and binary for each ESP32-S3 consumer, offline bring-up and
  declared compile-only build.

### Phase c independent review and corrections

The wrapper receipt for phase b working changes on `31d507c` passed both
inventory checks, whitespace, strict C++17 Release configure and build,
all 26 suites, eligibility, reports, repository integrity and 13 repository
tests. Phase c started with main and origin/main at
`3bca5022f43ba1b539c676369049dc5607f44d60`.

Reviewed all 21 changed files since the phase b base against the prompt,
the [CSR contract](prompt_13.md) and [recovery table](../architecture.md#recovery).
Two fresh parallel read-only reviews covered source rights and independent
test vectors. Neither found a production defect. The changes on this
revision address their findings in the inventory and registered tests.

- Verified all 32 cached PDFs offline. Rechecked the SPI pin tables,
  compatibility selection, CSR figures and notes, DL and AL bits and
  watchdog fields on the pages above. All three process timer notes
  name the PDI count. The SyncManager length notes on pp. 272, 343 and
  365 allow a trigger alone at length one. The tests use two-byte images.
  The inventory now records the DL sampling order gap for each part
  at 0410 and distinguishes modeled low-byte clearing at 0440 from the
  register-level note. Inventory passed 309 rows, 132 selectors and
  11 rejection cases.
- Extended `faults()` in [watchdogs](../../tests/test_watchdogs.cpp).
  In all 60 possible or completed status reads without usable data,
  checked the original event after revalidation, triggered a fresh
  process expiry and took an ordinary snapshot. It reported one process
  expiry and zero PDI expiries. Bit 6 and SM0 remained pending. Checked
  every recovery frame from startup onward for a repeated 0440 command.
- Corrected the phase b evidence above. Both Debug caches and both
  consumer caches had stored a literal `$flag`, enabling the same setting
  twice in each pair. Fresh builds checked the cache and compile commands.
  Strict GCC 15.1 C++17 Debug with trapping UBSan and libstdc++ assertions
  passed isolated headers and all 26 suites with features off and on.
  The packaged CMake linked target and source consumer both passed.
- Matched 50 files in each phase b extraction. Reran both PlatformIO
  client binaries and reverified the pinned SDK, 19 component objects,
  ELF and binary per existing ESP32-S3 build. Package inputs are unchanged.
- Six optimized NDEBUG UBSan runs on the three extractions with both
  feature settings passed the revised suite and phase b sweeps. Each
  also passed 1,395 generation changes at individual clock observations
  across five SPI rates and 12 cases at 65,535 polls, including exhaustion.
  The longest successful snapshot used 393,228 exchanges and 3,539,040
  bytes per direction on LAN9253 and LAN9254.

### Phase d final acceptance

The wrapper passed the phase c changes on `3bca502`, including both
inventory checks. Clean acceptance passed on the revision above, with
main and origin/main equal and zero ahead or behind. The receipt covers
whitespace, strict C++17 Release configure and build, all 26 CTest suites,
eligibility, reports, repository integrity and 13 repository tests.
The offline LAN9253 example used four SyncManagers. With 96 input bytes
it used 592 bytes and left 7,600 free. With 112 input bytes it used
640 bytes and left 7,552 free.

Two fresh parallel read-only reviews checked the sources and independent
vectors. Verified all 32 cached PDFs offline and reproduced the conflicting
zero-count notes on pp. 258, 329 and 351. The source review flagged the
meaning of acknowledgement in the API description. Treat the 0440 read
as potentially consuming the event. `Completed` confirms CSR completion
only. Recheck AL events separately even on success. The register note
does not establish the clearing granularity on silicon.

The 60 recovery cases included 39 possible and 21 completed reads without
usable status. The model cleared 48 original events, retained three and
reset nine times. All cases preserved the subsequent expiry through an
ordinary snapshot without replaying 0440.

Both Debug UBSan feature settings again passed all 26 suites. Matched
50 files in each of the three extractions and reran both PlatformIO
clients and the linked and source CMake consumers. Six optimized UBSan
runs passed the updated watchdog suite, all 65,536 divider and count
values against the opposite maximum, 180 deadline cases, 240 interrupted
launches, 12 maximum-poll cases and 1,395 generation changes each.
Reverified the SDK pin, 19 component objects, ELF and binary for each
of the three existing ESP32-S3 builds.

Only the ledger, report and index changed for closure. Eligibility selects
[25](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/25_clock-observations.md) next. Hosted CI deferred.
No Clang, ASan, physical, interoperability or conformance evidence.
Zero-count behavior, DL reload order and byte-specific acknowledgement
remain open for [bench 70](../prompts/94_case-70-interrupt-capture.md).
