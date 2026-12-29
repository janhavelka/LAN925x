# Prompt 10 — Read one core field through a shared access seam

Status: COMPLETE
Revision: 29c87ece11139ebf70fd92be27088a333ae67f0f
Output: csr-read
Checks: PASS

## Evidence

Phase d accepted the clean revision above on main, equal to origin/main
at dispatch. Review covered the full diff from the phase b base
`16112087303dd015685eb1a5f3ca17e86d22f124` through the implementation at
`151c18632084bc8fa2c02c6caaf9bac57190caf3` and the phase c correction.
The wrapper receipt on the phase b
working changes passed both inventory checks, whitespace, Release configure
and build, all 12 CTest suites, eligibility, reports and both repository
checks. Only the ledger, index and previous report changed after
[prompt 9](prompt_9.md) acceptance at `bf5db38c`. Checked the private
session, generation and exclusive ownership contract and the
[prompt 6](prompt_6.md) system executor against their current callers.

### Private operation

- [ControllerSession.h](../../src/ControllerSession.h) and
  [CoreAccess.cpp](../../src/CoreAccess.cpp) provide one field request,
  start and check calls and a reply with the field, last CMD sample,
  optional value and session progress. The [access contract](../architecture.md#private-core-reads)
  limits an N-poll read to N + 3 exchanges and at most two per call.
  An idle check precedes the single launch. Every poll must retain
  direction, width and address. A matching busy poll yields or ends at
  the limit. Only a matching clear sample permits DATA. Reserved bits
  are ignored. This guard cannot detect replacement by an identical
  command. Exclusive ownership and reset notification remain necessary.
- [Controller.cpp](../../src/Controller.cpp) holds the same session through
  validation. Only the next observation can advance the recipe. A supplied
  write value, invalid width, misalignment, crossing, process RAM, direct
  route or zero poll limit gets no callbacks. The post-validation test
  injects readiness privately. Public startup belongs to prompt 11 and
  field rights and writes to prompts 12 and 13.
- [SystemAccess.cpp](../../src/SystemAccess.cpp) shares the publication
  check with discovery and reserves the remaining mandatory read and
  write frames at the actual clock. [OperationResult.h](../../include/LAN925x/OperationResult.h)
  appends read and phase identifiers. The source list and both package
  manifests include the new implementation. The two
  [inventory](../reference/chip-inventory.json) entries at system
  `0300` and `0304` now name the registered `csr_read` suite.
- A failed launch with possible clocks can leave both
  `writePossiblyCommitted` and `csrCommandOutstanding`. The latter also
  covers prior busy and missing or inconsistent completion. After confirmed
  completion a DATA failure suppresses the value. Never replay a possible
  acknowledgement. Resolve the command or reset before reuse. Stop the
  shared bus for `busNotReleased` until the owner restores CS and exclusive
  control. No transfer retention, FIFO or buffer obligations arise here.
  The recovery table belongs to prompt 14.

### Independent reconstruction

All 32 cached PDFs verified offline. Checked the
[primary editions](../reference/README.md) for four-wire SPI, external
configuration EEPROM and PDI `0x80`. The tests use synthetic revisions.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Pin mux and PDI | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| SPI instructions and timing | 35–36, 106–108, 113, 119 | 43–44, 152–153, 160–161, 178 | 43–44, 173–174, 181–182, 199 |
| Read sequence, DATA and CMD | 209 figure 12-10, 217–218 table 12-14 | 277 figure 11-12, 287–288 table 11-17 | 298 figure 11-12, 308–309 table 11-17 |
| DL Status, AL Control note 8, event and User RAM | 238–239, 253, 293 | 307–308, 324, 364 | 328–329, 346, 386 |

Note 4 requires natural alignment. All four DATA bytes update even
for a single byte. Keep only the low requested bytes. The 45 ns default
CMD readback interval fits the existing four-wire proof of at least
350 ns at 80 MHz. Board timing remains unmeasured.

| Frame | LAN9252 | LAN9253 and LAN9254 |
| --- | --- | --- |
| Idle and wait, READ | `03 03 04 00 00 00 00` | `03 03 04 00 00 00 FF` |
| DATA, READ | `03 03 00 00 00 00 00` | `03 03 00 00 00 00 FF` |
| Idle and wait, FASTREAD | `0B 03 04 00 00 00 00 00` | `0B 03 04 04 00 00 00 00 00` |
| DATA, FASTREAD | `0B 03 00 00 00 00 00 00` | `0B 03 00 04 00 00 00 00 00` |

For each part, send `02 03 04` then the low byte first. PDI Control
`C0010140` gives `40 01 01 C0`, DL Status `C0020110` gives `10 01 02 C0`
and the last aligned User RAM DWORD `C0040FFC` gives `FC 0F 04 C0`.
One successful poll costs four CS sessions and 28, 31 or 34 bytes
each way depending on the read frame.

### Phase b checks and correction

- Parallel independent source and vector reviews found that a failed
  validation read left the earlier host match available from `finish()`.
  The reset regression failed on all three parts before the fix and
  passed after revoking the stored match and ID word. The core reply
  retains the actual failure and open flags.
- [csr_read](../../tests/test_csr_read.cpp) uses literal wire vectors and
  the [model](../../tests/support/ChipModel.h), extended to record the
  completed core offset and width. It covers READ and FASTREAD at 20, 30,
  30.000001, 40 and 80 MHz, poisoned upper bytes, stale busy, mismatched
  completion, dropped replies, ambiguous launch, deadline equality,
  generation change, clock rollback and shared CS faults. The
  [AN1995 interruption](../reference/implementations.md#stack-boundaries)
  on DS00001995A pp. 8–9 acknowledges AL Control before DATA. A nested
  AL Event request stays silent through retrieval or timeout.
- Strict GCC 15.1 C++17 Debug with workflow warnings, no exceptions or
  RTTI, trapping UBSan and libstdc++ assertions passed all 12 CTest
  suites and isolated headers with features off and on.
- Verified 36 files per archive. Managed PlatformIO 6.2.0 and isolated
  6.1.19 passed the native 1.2.1 consumer. The isolated run initially
  selected an incompatible SCons cache. Reusing cached 4.40801.0
  resolved it. Both extracted CMake client modes passed.
- The packaged consumer, offline app and declared compile-only app
  built for ESP32-S3 from the verified component. The SDK HEAD matched
  `051e4c4e`. Activation through `idf.cmd` could not find esp-clangd.
  The side-by-side 6.1.1 environment helper, SDK Python and process-local
  tool paths ran the build list.
- Optimized NDEBUG `csr_read` passed against all three extractions with
  UBSan. Temporary assertion-enabled harnesses passed 20,664 AL Control
  prefix cases and 45 maximum-poll cases per extraction. The former
  varied TX and RX cuts, reset, late completion and failed release at
  every stage. An independent peer exercised 65,535 polls, up to 65,538
  exchanges, with success, exhaustion or wire budget expiry. At 80 MHz
  two successive nine-byte frame totals can round to the same microsecond.
  The initial harness expected one extra poll. Computing whole-frame
  capacity from the exclusive deadline confirmed the earlier refusal.

### Phase c independent review and correction

Two fresh parallel reviews checked primary sources and access rights,
and reconstructed the wire vectors independently. The lead verified all
32 cached PDFs offline and checked the cited read flow diagrams, CMD
tables, alignment notes, SPI framing, timing, mux and AL acknowledgement.
With two busy polls and a third clear poll, the six sessions use one
seven-byte write and five reads, or 42, 47 or 52 bytes each way. The
deadline reserves the write and minimum remaining reads at admission,
then charges each additional poll while retaining room for DATA.

Both reviews found that `checkCore()` ignored a conflicting command
while BUSY was set. For example, after a PDI Control launch a poll
returning `C0020110` identified DL Status. A subsequent `40010140`
could still permit DATA. The new `busyAndStale` regression failed for
four conflicting replies on each part before the fix. [CoreAccess.cpp](../../src/CoreAccess.cpp)
now checks the command fields before handling BUSY. A conflict at the
first poll ends after three exchanges with `Invalidated`, the sampled
CMD and `csrCommandOutstanding`. The controller becomes uncertain.
The [contract](../architecture.md#private-core-reads) and tests cover
the refusal to poll again, read DATA or launch a second command.
Changing only reserved bits still permits a later matching completion.

### Phase c checks on the corrected sources

- The focused optimized NDEBUG regression passed. GCC 15.1 strict C++17
  Debug with the phase b UBSan flags passed all 12 suites and isolated
  headers with features off and on.
- Verified 36 files per fresh extraction. Both PlatformIO versions ran
  the native consumer and both CMake client modes passed. The packaged
  consumer, offline app and declared compile-only app built for ESP32-S3
  with Xtensa GCC 15.2. The SDK HEAD file matched the workflow pin
  despite Git ownership warnings. `idf.cmd` could not find esp-clangd.
  The pinned 6.1.1 environment helper, SDK Python and process-local paths
  ran the build list.
- On each extraction the optimized UBSan `csr_read` suite, 45 maximum-poll
  cases and 20,664 prefix trials passed. A temporary assertion-enabled
  harness passed 3,720 validation cases per extraction. It flipped each
  bit below BUSY on busy and clear samples at the first or third poll,
  both at the limit and with a poll left. It checked reentry at observation
  callbacks, exact counts, reserved bits, suppression of stale host matches
  and that only successful reads advanced the recipe.

### Phase d acceptance

- The wrapper passed the phase c checkpoint including both inventory
  checks. Its clean acceptance receipt for `29c87ece` passed whitespace,
  strict C++17 Release configure and build, all 12 CTest suites, prompt
  eligibility, reports, repository integrity and all 13 repository tests.
  The LAN9253 budget example reported 592 B and 640 B used.
- Two fresh parallel reviews found no blockers. The source review
  confirmed field rights, timing and command identity on busy and clear
  samples. The vector review independently reconstructed the seven
  launch frames and six read templates. All 32 cached PDFs verified
  offline. Rechecked the CSR read sequence and AN1995 interruption case.
- All 36 files in each phase c extraction matched the accepted checkout,
  comparing the serialized ESP-IDF manifest by YAML content. Reran the
  optimized CSR suite, 3,720 validation cases, 45 maximum-poll cases and
  20,664 prefix trials successfully on each extraction.
- A temporary GCC UBSan harness checked every naturally aligned byte,
  pair and DWORD in User RAM (`0F80`–`0FFF`) on all three parts at the
  five rates above. With a frozen clock and the maximum signed 64-bit
  deadline, 3,360 reads passed with one microsecond beyond rounded wire
  time. All 3,360 equality cases stopped before CS and 8,610 invalid
  spans made no callbacks. Each successful read matched the independently
  constructed four frames, low bytes, effect and cumulative counts.
- Closure changes only this report, the index and the ledger. The checker
  selected [prompt 11](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/11_verify-compatibility.md).

Hosted GCC, Clang, sanitizer, package and target jobs remain deferred.
No local Clang or ASan,
hardware access, timing qualification, interoperability or conformance
evidence. Physical startup readback belongs to prompt 67.
