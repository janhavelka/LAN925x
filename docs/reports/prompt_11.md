# Prompt 11 — Validate the loaded configuration before opening SPI 0x80

Status: COMPLETE
Revision: 69c9c0fe1c1efe1620304ce5dd783c841ffea7ab
Output: validated-compatibility
Checks: PASS

## Evidence

Phase d accepted the clean revision above. Review covered the full diff
from the phase b base `d40cc6d649387821e939e1731a6f389b9edd8fb5`
through the implementation at `94acc3cec5db3b8ec672db22c6ad9e28f1c4af97`
and the phase c test changes.
The wrapper verified main equal to origin/main at dispatch. Its native
receipt on the phase b working changes passed both inventory checks,
whitespace, strict C++17 Release configure and build, all 13 CTest
suites, eligibility, reports, repository integrity and all 13 repository
tests. Only closure records changed between prompt 10 acceptance and
the phase b base. The checker selected 11 with ten complete.
Rechecked the [recipe](prompt_8.md),
[access state](prompt_9.md) and [CSR read](prompt_10.md) reports against
the current sources and tests. No inventory row has owner 11. The
existing field and command entries retain their producer tests.

### Delivery

- [Controller.h](../../include/LAN925x/Controller.h) and
  [CompatibilityStartup.cpp](../../src/CompatibilityStartup.cpp) expose
  caller-owned `Controller::Startup` and blocking `Controller::startup`.
  [HostProbe.cpp](../../src/HostProbe.cpp) shares one discovery step
  with both existing probes. The session keeps one generation, deadline
  and ownership interval through the final time and generation sample.
  The work space occupies 544 bytes on Windows x86-64 GCC 15.1.
  The private session fits inline, checked at compile time. No heap.
- [StartupRecipe.cpp](../../src/StartupRecipe.cpp) counts the minimum
  fields remaining. [SystemAccess.cpp](../../src/SystemAccess.cpp)
  reserves their wire time across host and CSR polls. Start takes at
  most one exchange and check at most two. The [contract](../architecture.md#compatibility-startup)
  gives the total bound and the cumulative byte limit. The source list,
  both package manifests, README, change log and support guides reflect
  the new operation.
- The [core seam](../../src/CoreAccess.cpp) permits only the next
  validation read after host match. The result distinguishes the last
  physical phase, indirect target and first failed comparison, including
  both words when DL and EEPROM fail together. Inspect the operation
  code even with a matching transcript. No general write or PRAM command.
- Preserve `csrCommandOutstanding` on ambiguous launch or unresolved
  completion. Resolve the engine or reset before reuse. An uncertain
  launch can also set `writePossiblyCommitted`. Never replay it blindly.
  After confirmed completion a failed DATA read discards the sample.
  For `busNotReleased` stop the entire bus until the owner restores CS
  and exclusive control. No transfer retention, FIFO or buffer obligations
  arise. The recovery table belongs to prompt 14.

### Source and trace review

Verified all 32 cached PDFs offline. Reviewed the [startup order](../spi.md#cold-start-and-register-spaces)
and [field list](../reference/registers.md#offline-read-order) against
the [pinned manuals](../reference/README.md). Synthetic revisions only.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pins, straps, host map and wake | 12–16, 26, 34, 46 | 13–14, 26–29, 42, 55 | 13–15, 26–29, 42, 55 |
| Read flow and alignment note 4 | 209 fig. 12-10, 218 | 277 fig. 11-12, 288 | 298 fig. 11-12, 309 |
| Core identity, resources and DL | 227–228, 238–239 | 297–298, 307–308 | 318–319, 328–329 |
| PDI, configuration and EEPROM | 242–243, 261–262 | 311–312, 314–315, 332–333 | 332–333, 335–336, 354–355 |
| Product ID notes 40 or 44 and host ID through READY | 292, 302–304 | 363, 376–377 | 385, 398–399 |

Two independent parallel reviews checked source rights and ordered
vectors. PDI reads here have no acknowledgement effect. The DL event
clears on the network side. Compare DL bit 0 and idle EEPROM mask
`98A0`, then exact resources `03 04 04` or `08 08 08`. Only 53/54
compare `0150[2:0]`. Strap masks are `0007` and `00EB` respectively.
The host design revision and Product ID silicon revision are independent.

After `0064 0074 0050`, each field uses idle, one CMD write, a matching
clear poll and DATA. Order in hex is `0140 0141`, then `0150` on 53/54,
`0110 0502` repeated while busy, then `0000 0001 0002 0004 0005 0006
0E00 0E04`. At 40 MHz with no waits the independent totals are 51 CS
sessions and 396 bytes each way on 52, 55 and 469 on 53/54. With an
ignored wake, one extra READY read, one busy poll per command and one
extra DL/EEPROM pair the totals are 75 and 586 or 80 and 690.
Wrong PDI stops at frame 7. A wrong address strap stops at 51 or 55.

Both reviews identified a pre-CS clock regression during revalidation.
Reproduced on all three parts before the fix. Restoring time could
restore prior readiness. [Controller.cpp](../../src/Controller.cpp)
now closes on that observation while preserving readiness for a confirmed
first refusal with valid time and generation. Also corrected a test
expectation after a clear CMD poll. The second sample there admits
DATA, so expiry has zero requested bytes and no late return.

### Phase b checks

- Strict GCC 15.1 C++17 Debug, workflow warnings, trapping UBSan,
  libstdc++ assertions, no RTTI or exceptions, features off and on.
  All 13 CTest suites and isolated headers passed in each build.
  Inventory self-test passed with 309 rows, 122 selectors and 11 rejected
  mutations. Whitespace passed.
- [compatibility_startup](../../tests/test_compatibility.cpp) checks
  literal READ and FASTREAD frames, effects, full-duplex counts, all
  field bit flips, both address sizes, all eight SPI settings on 53/54,
  silent refusals, bounded waits and equivalent stepped and blocking
  outcomes. The [model](../../tests/support/ChipModel.h) can delay
  EEPROM completion and DL readiness. Faults at every baseline exchange
  include refusal, short, lost response, late return, reset, failed
  release and combined errors. Covered nested calls, two controllers,
  abandonment, publication expiry, clock rollback and generation changes.
- Verified 37 files per extraction. Managed PlatformIO Core 6.2.0 and
  isolated 6.1.19 passed the native 1.2.1 consumer. The latter reported
  an unavailable upgrade check. Both extracted CMake client modes passed.
  On both PlatformIO extractions and the ESP-IDF component, optimized
  NDEBUG startup tests passed with UBSan. A separate assertion-enabled
  frozen-clock peer passed 30 cases per extraction at 80 MHz. Exercised
  65,535 polls for BYTE_TEST, READY, the first CSR command and EEPROM,
  including success after 720,925 or 720,929 exchanges.
- ESP-IDF 6.1.1 matched the workflow pin `051e4c4e`. Activation through
  `idf.cmd` could not locate esp-clangd. The side-by-side environment
  helper, SDK Python and process-local paths built the packaged consumer
  and both bring-up configurations for ESP32-S3 with Xtensa GCC 15.2.
  Each compiled the new source. No installation or global change.

### Phase c independent review and coverage

Two fresh reviews ran in parallel. The source review confirmed the
pin mux, read rights, alignment, effects and masks above. The vector
review independently reproduced the ordered traces and totals. Neither
found a driver defect. All 32 cached PDFs verified offline. Rechecked
the cited CSR flow diagrams, notes 4 and 40 or 44, and the 45 ns CMD
readback delay in table 5-2 on 52 p. 35 and 53/54 p. 43. Polling uses
one BYTE_TEST read per CS after wake (52 p. 104, 53 p. 145, 54 p. 166).

The vector review identified cases covered only in the offline recipe.
Extended [compatibility_startup](../../tests/test_compatibility.cpp)
on top of the phase b implementation. Production and package inputs are
unchanged. Both stepped and blocking calls now exercise these cases.

- `wrongInterface` rejects all 255 other PDI bytes per part at exchange
  7 with the raw byte and decoded name. On 53/54 a matching PDI with
  missing event output stops at 15 before any status poll.
- `idleAfterBusy` starts with busy `9F20`. The next idle sample reports
  incomplete loading, a checksum error, emulation, the wrong address
  size or simultaneous DL and checksum faults. With one poll left,
  validation stops at 27 exchanges on 52 or
  31 on 53/54. Both fresh words survive. No obligation remains open.
  Trace checks now require full duplex and release on the last DATA
  read of a mismatch or exhausted EEPROM poll.
- Two temporary driver mutations accepted PDI `95` or ignored the
  loading bit after a busy poll. Each passed the previous wire suite
  and failed the extended one on all three parts through both APIs.

### Phase c checks

- GCC 15.1 strict C++17 Debug with the phase b UBSan flags passed all
  13 suites and isolated headers with features off and on.
- All 37 files in each phase b extraction matched the checkout, comparing
  the serialized component manifest as YAML. Reran both PlatformIO native
  consumers and both CMake client modes successfully. The three phase b
  ESP32-S3 builds used these unchanged inputs.
- On each extraction the optimized NDEBUG compatibility suite and 30
  maximum-poll cases passed with UBSan. A separate assertion-enabled
  UBSan harness passed 31,080 revalidation cases per extraction at 20,
  30, 30.000001, 40 and 80 MHz. Injected generation change, deadline
  equality and rollback at every observation with and without waits.
  Checked the exact phase, counts, late return and all open conditions.
  Rollback before CS revoked prior readiness even after clock recovery.
  A fault at final publication left a matching transcript diagnostic.

### Phase d acceptance

- The wrapper passed the phase c checkpoint including both inventory
  checks. The clean acceptance receipt for `69c9c0fe` passed whitespace,
  strict C++17 Release configure and build, all 13 CTest suites, prompt
  eligibility, reports, repository integrity and all 13 repository tests.
  The LAN9253 budget example reported 592 B and 640 B used.
- Fresh parallel reviews confirmed the register rights, command order,
  failure boundaries, recovery flags and final readiness check. Neither
  found a blocker. Verified all 32 cached PDFs offline and rechecked
  the CSR flow, alignment, resources, DL and EEPROM effects and strap
  notes on the pages above.
- All 37 files per phase b extraction matched the accepted checkout,
  comparing the serialized component manifest as YAML. Reran the
  optimized compatibility suite, 31,080 observation fault cases and
  30 maximum-poll cases successfully on each extraction.
- A separate assertion-enabled GCC UBSan test passed 5,360 ordered
  traces against the chip model. Both APIs exercised every valid chip
  mode strap, all eight `0150[2:0]` settings on 53/54, both EEPROM
  address sizes and the five clock rates above in SPI mode 3.
  Each run checked MOSI, RX length, CS count, effects
  and open conditions for success, wrong PDI, wrong address strap or
  exhausted EEPROM polls. At 40 MHz with all three limits set to three
  and every poll used, a match took 103 CS sessions and 808 bytes each
  way on 52 or 109 sessions and 947 bytes each way on 53/54.
- Closure changes only this report, the index and the ledger. The
  checker selected [prompt 12](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/12_field-access.md).

Hosted GCC, Clang, sanitizer, package and target jobs remain deferred.
No local Clang or ASan run, hardware access, timing qualification,
interoperability or conformance evidence. Physical startup readback
belongs to prompt 67.
