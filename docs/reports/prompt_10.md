# Prompt 10 — Read one core field through a shared access seam

Status: PARTIAL
Revision: 16112087303dd015685eb1a5f3ca17e86d22f124
Output: csr-read
Checks: PASS

## Evidence

Phase b tested the changes below on the dispatch revision, then equal
to origin/main. Only the ledger, index and previous report changed after
[prompt 9](prompt_9.md) acceptance at `bf5db38c`. Checked the private
session, generation and exclusive ownership contract and the
[prompt 6](prompt_6.md) system executor against their current callers.

### Private operation

- [ControllerSession.h](../../src/ControllerSession.h) and
  [CoreAccess.cpp](../../src/CoreAccess.cpp) provide one field request,
  start and check calls and a reply with the field, last CMD sample,
  optional value and session progress. The [access contract](../architecture.md#private-core-reads)
  limits an N-poll read to N + 3 exchanges and at most two per call.
  An idle check precedes the single launch. A busy poll yields or ends
  at the limit. A clear sample must retain direction, width and address
  before DATA is usable. Reserved bits are ignored. This guard cannot
  detect replacement by an identical command. Exclusive ownership and
  reset notification remain necessary.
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

The checker still selects 10. Phase c independent review and phase d
acceptance remain open. The wrapper owns the Release suite, repository
checks and Git checkpoint. Hosted CI is deferred. No local Clang or ASan,
hardware access, timing qualification, interoperability or conformance
evidence. Physical startup readback belongs to prompt 67.
