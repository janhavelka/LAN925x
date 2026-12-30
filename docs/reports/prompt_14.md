# Prompt 14 — Provide chip resets and one recovery table

Status: COMPLETE
Revision: 34a2ef0efcdc71b02a1148baee72f7f2340218a0
Output: reset-recovery
Checks: PASS

## Evidence

### Phase b · Reset simulation

This earlier slice started from `ab8c8d50cf1def16cc6b39a1f87121a7b19dd5a2`.
Eligibility selected 14 with 13 complete. Compared the [startup](prompt_11.md)
and [write](prompt_13.md) contracts with the controller, core access and
tests. This change extends the [chip model](../../tests/support/ChipModel.h),
the registered [chip_model suite](../../tests/test_chip_model.cpp) and
three register rows in the [inventory](../reference/chip-inventory.json).
Public and package inputs are unchanged.

Verified the 32 cached PDFs offline. Reviewed the [reset scopes](../reference/registers.md#reset-scopes)
and [reset circuit](../hardware.md#oscillator-and-reset) against the
[manuals](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Table 6-1, reset domains, strap notes and RESET_CTL | 38–42 | 46–50 | 46–50 |
| First CS rise, BYTE_TEST and READY | 104 | 145 | 166 |
| PDI reset key and progress | 235 | 304 | 325 |
| Product ID strap fields | 292 note 40 | 363 note 44 | 385 note 44 |

For four-wire SPI 0x80 with a synthetic external EEPROM on each part,
the hand-written frames exercise one RESET_CTL request at a time.
Digital and core reset discard a busy CSR command, reload the PDI and
preserve the sampled straps and PHY settings. Only digital reset invokes
the system register reset hook of these two. The newer Table 6-1 omits
the core column. Pages 49–50 describe the core reset and its self-clearing
bit. The model scripts release through READY and a post-initialization
CS rise. PHY A and B have independent NASR markers. A second write at
101 µs leaves the selected bit due to clear at 102 µs.

The model refuses a PDI write to core 0040. For 0041 it counts consecutive
core commands, allowing system DATA and CMD traffic between keys.
An intervening core read returns prior progress and breaks the sequence
in this simulation. Losing the launch reply after 52, 45 or 53 takes
2, 5 or 8 CS sessions respectively in these raw vectors, which omit
driver idle checks. The final accepted key resets the host without
reporting CMD completion. The caller's generation stays unchanged.
A shared RST# net can restart the MCU as well.

Two parallel read-only reviews found early strap sampling and a stuck
engine fault applied after the final launch. Corrected both. The tests
change strap inputs at 79,999 µs and check the latched value at release,
preserving XTAL_MODE and CLK_25_EN on 53/54. A fault after any prefix
of zero through six bytes of the last CMD leaves BUSY set without a
core write or RST# assertion on all three parts.

### Checks and limits

GCC 15.1 strict C++17 at -O2 with NDEBUG, trapping UBSan, libstdc++
assertions and workflow warnings passed chip_model, compatibility_startup,
csr_write and field_access as focused executables. The inventory self-test
passed 309 rows, 132 selectors and 11 rejected mutations. The wrapper receipt for the
model changes passed inventory, whitespace, the native build and
15 tests, eligibility, repository and repository-test checks.

The 80 ms and 102 µs release points are simulated minimum holds. No
measured timing, hardware, interoperability or conformance evidence.
The model exercises full DWORD compatibility writes. Treat a short
reset transfer as uncertain in the driver. Hosted CI remains deferred.

### Phase b · Public reset operations

This slice started from `202864da12586fa71aa28b62b44c87fd0fea0f20`.
The following changes were tested on top of it. Eligibility still selects
14 with both producers complete. Rechecked the cached pages above, the
SPI pins, timing and write figures and the CSR write flow and width
tables listed in [prompt 13](prompt_13.md#sources-and-independent-review).
The existing four-wire readback timing covers these DWORD exchanges.

- [Controller](../../include/LAN925x/Controller.h) adds `Reset` and
  `notify`. [Reset.cpp](../../src/Reset.cpp) uses the existing field
  assignments, [CSR engine](../../src/CoreAccess.cpp) and
  [system framing](../../src/SystemAccess.cpp). The private session
  retains ownership through publication. No raw reset selector is
  writable through passive reads or User RAM. The network target and
  unknown values are refused without callbacks.
- [Controller.cpp](../../src/Controller.cpp) rejects discovery in a
  revoked generation. After chip, core or digital reset the caller
  advances generation and starts up again. A successful PHY reset
  preserves readiness. The [API and bounds](../architecture.md#resets)
  describe the five scopes and the [recovery table](../architecture.md#recovery)
  covers bus release, unfinished CSR commands, possible writes and
  host-only reboot. Transfer retirement is a synchronous port requirement.
- Appended operation and phase values, updated the CMake source list,
  both package manifests, change log, README, support and verification
  guides, register reference and all five inventory rows owned by 14.
  The registered [reset_recovery suite](../../tests/test_reset.cpp)
  uses public calls against all three compatibility models.

### Independent checks and corrections

Two fresh parallel read-only reviews checked the primary sources and
rights, and independently derived wire vectors and fault outcomes.
Reproduced both findings before correction on all three parts.

1. An asleep model could ignore RESET_CTL and return ready afterwards.
   Start now checks BYTE_TEST then READY before any write. An ignored
   wake or low READY stops the request. The caller must report any
   power transition during the operation.
2. Dropping the scheduled 80 ms hold from the cumulative wire budget
   could admit a late extra poll with a frozen exchange clock. The
   elapsed hold now remains in the total after the wait. Including
   the two admission reads, an extra READY poll at 40 MHz would need
   130 bytes on LAN9252 and 141 on LAN9253/54. Deadlines exactly
   80,026 and 80,029 microseconds from entry stop before that poll.

The chip sequence stages `02 03 00 xx 00 00 00` and launches
`02 03 04 41 00 01 80` for each of `52 45 53`. With immediate first
and second completions, losing the respective launch reply stops at
CS 5, 9 or 13. No final CMD poll. The first CS after the scheduled
hold must not return a live signature. Otherwise a stuck last command
could masquerade as recovery. This conservative check and the simulated
strap and NASR effects need [physical confirmation](../prompts/94_case-73-load-recovery.md).

### Focused results

- Exact MOSI, RX length, CS count and device effects at 20, 30,
  30.000001, 40 and 80 MHz for each scope and part. For N = 2,
  exercised the full 20, 7 and 5 exchanges for chip, core or digital,
  and PHY resets respectively. Injected seven faults at each exchange
  of the basic sequences, 756 cases in total. The initial reset
  injection at byte seven also truncated FASTREAD. Corrected the
  full-frame boundary to isolate generation loss. Separate checks cover
  publication expiry, stale CMD, early checks, abandonment, owner events,
  lost writes, CS recovery and restart with a busy engine.
- GCC 15.1 strict C++17 Debug with workflow warnings, trapping UBSan,
  libstdc++ assertions, no RTTI or exceptions passed standalone headers
  and all 16 CTest suites with LAN925X_ENABLE_ALL OFF and ON. Host
  sizes were 96 bytes for Controller and 672 for Reset. Verified all
  32 cached PDFs offline and the inventory self-test with 11 mutations.
- Verified 40 files per extracted PlatformIO 6.2.0, PlatformIO 6.1.19
  and ESP-IDF component package. Both native 1.2.1 consumers passed.
  The isolated 6.1.19 client initially lacked SCons. Used the cached
  4.40801.0 package. An unavailable upgrade check did not affect the
  build. Both CMake client modes passed on the managed extraction.
  Recompiled and ran the reset suite at -O2 with NDEBUG and trapping
  UBSan against each extraction.
- ESP-IDF 6.1.1 at workflow pin `051e4c4e` with Xtensa GCC 15.2 built
  the packaged consumer, offline and declared compile-only ESP32-S3
  configurations. Wrapper activation could not find esp-clangd.
  Used the side-by-side environment helper, matching SDK Python and
  process-local tool paths. Refreshed the extracted component from
  the corrected package, compared every file and rebuilt all three.

### Phase c independent review and fixes

Reviewed the model and public implementation from `ab8c8d5` through
`9329b0d05c70c9af7488c42e6f3493b567e605a8`. The wrapper reported clean main tracking
origin/main. Its native receipt for the phase b changes passed both
inventory checks. Clean acceptance at `9329b0d` passed whitespace,
Release configure and build, all 16 suites, the LAN9253 budget example
(592 B and 640 B used), eligibility, reports, repository integrity and
13 repository tests. These receipts precede the corrections below.

Two fresh parallel reviews checked primary sources and access rights,
and independently derived wire vectors and fault outcomes. Rechecked
the [startup](prompt_11.md) and [write](prompt_13.md) producers,
the pages above, the network-only write at 0040 (pp. 234/303/324)
and the reset timing and strap notes (pp. 317/391/413). Confirmed
the three separate launches, ignored CS after the 80 ms hold, no
final CMD poll, generation changes and recovery obligations.

- Both reviews found that a request could report success for a
  previous PHY reset. RESET_CTL ignores writes to an asserted bit
  (pp. 42/50/50). Reproduced on A and B on all three parts with
  one microsecond left in the original hold. [Reset.cpp](../../src/Reset.cpp)
  now reads RESET_CTL immediately before the write. A busy target
  ends at CS 3 without writing. An idle target gets one write at
  CS 4 and at most N polls. Admission reserves the extra read.
- The vector review also found that a digital or core reset bit
  could pass as a completed PHY reset. Reproduced both words on
  both ports of all three parts. Either now revokes the generation
  before or after launch. The driver also rejects a clear bit if the
  entire write and poll took less than 102 µs. The
  [workspace](../../include/LAN925x/Controller.h)
  records time just before writing. Rebuild consumers with the new
  header. The [recovery guide](../architecture.md#resets) distinguishes
  host readiness from PHY configuration (pp. 135/194/215) and clarifies
  bus recovery for a known unaffected second controller.
- The [model](../../tests/support/ChipModel.h) accepted impossible
  Product ID strap bits. With all inputs high the low strap byte was
  `FF` on all three parts. Notes 40 and 44 require `3F` on 52 and
  `FB` on 53/54. [chip_model](../../tests/test_chip_model.cpp) checks
  reserved zeros and the NAND of `EE_EMUL[2:1]` at external and
  commanded reset release. The newer chips retain the clock straps.

### Phase c checks

- [reset_recovery](../../tests/test_reset.cpp) checks the selected
  and opposite PHY bits, contradictory samples, floating bus, early
  clear, the extended wire budget and all seven faults at each basic
  exchange (798 cases). With N = 2 the maximum PHY count is now six.
  GCC 15.1 strict C++17 Debug with the phase b trapping UBSan flags
  passed ten isolated headers and all 16 suites with features OFF and
  ON. Verified all 32 cached PDFs offline and all 11 inventory mutations.
- Repacked with both PlatformIO versions and ESP-IDF. All 40 files
  matched per extraction, comparing the component manifest as YAML.
  Both native clients and both CMake modes passed. The managed client
  unpacked cached SCons 4.41101.0. The isolated 6.1.19 client initially
  failed to obtain 4.40801.0. Used its own verified local copy and
  restored the previous managed package. The upgrade check was unavailable.
- On each extraction the optimized NDEBUG reset suite and a temporary
  UBSan harness passed. With N = 65,535 the harness exercised success
  and exhaustion for all five scopes on each part (30 cases). The
  respective limits were 262,152 exchanges for chip, 131,073 for
  core or digital and 65,539 for PHY. Another 5,130 cases injected
  generation loss, deadline equality or clock rollback at every
  observation of the basic sequences at the five rates above. Corrected
  the harness to keep CMD outstanding through poll publication and
  to roll time back past the previous observation even after a wait.
- ESP-IDF 6.1.1 at `051e4c4e` with Xtensa GCC 15.2 built the packaged
  consumer, offline and declared compile-only ESP32-S3 configurations.
  Activation still lacked esp-clangd. Used the side-by-side helper
  and process-local paths. Verified the SDK revision directly and
  all ten packaged sources and target objects in each build.

### Phase d review and timing correction

The wrapper verified main equal to origin/main at
`7daaa8de30f9e6b86f61e294fe6e8d43369d4539`.
Its phase c checkpoint passed both inventory checks. Clean acceptance
at `7daaa8d` passed whitespace, strict C++17 Release configure and build,
all 16 suites, the LAN9253 budget example (592 B and 640 B used),
eligibility, reports, repository integrity and 13 repository tests.
This receipt predates the following correction.

Two fresh parallel reviews covered source rights and failure vectors.
Verified all 32 cached PDFs offline and rechecked Table 6-1, the reset
chapters, command rights, CS initialization and Product ID notes on
all three parts. The source review flagged conflicting Wake-on-LAN
retention rules. Confirmed the sticky bit text and NASR notes on
pp. 179/242/263. The [register guide](../reference/registers.md#reset-scopes)
now calls for verification before relying on those settings.

The vector review found that a one-microsecond delay before write
admission or after poll completion could make a clear bit at 101 µs
pass the 102 µs minimum. The expanded [reset suite](../../tests/test_reset.cpp)
reproduced 12 false successes on the previous package, one for each
delay on each port and part. [SystemAccess](../../src/SystemAccess.cpp)
now returns the write admission sample in the private
[reply](../../src/SystemAccess.h). [Reset.cpp](../../src/Reset.cpp)
uses the poll completion sample before checking time and generation
again at publication. No extra callbacks or exchanges. An impossibly
early clear retains `writePossiblyCommitted` and leaves access uncertain.
The [timing check](../architecture.md#resets) cannot prove pulse width.

### Checks on the correction

- Both GCC 15.1 Debug builds with the phase c UBSan flags passed ten
  isolated headers and all 16 suites. The inventory self-test rejected
  all 11 mutations.
- All 40 files matched in each fresh extraction. PlatformIO 6.2.0 and
  6.1.19 used separate cached SCons packages. Both native clients and
  both CMake modes passed. ESP-IDF 6.1.1 at `051e4c4e` with Xtensa GCC
  15.2 built the packaged, offline and declared compile-only ESP32-S3
  configurations. Activation still lacked esp-clangd. Used the pinned
  helper and process-local paths. Verified application inputs and all
  ten component sources and objects per build.
- Each extraction passed optimized NDEBUG UBSan reset and system access
  suites, 30 maximum-poll cases and 5,130 observation faults. A temporary
  harness passed 56,160 more cases per extraction across both PHYs,
  all three parts and the five clock rates. It swept 0 through 103 µs
  with independent 0, 1 and 120 µs delays before admission and after
  completion, at ordinary times and near the signed 64-bit clock limit.

### Phase d final acceptance

The wrapper verified main equal to origin/main at the accepted revision
`34a2ef0`. The timing correction passed both inventory checks. Clean
acceptance passed whitespace, strict C++17 Release configure and build,
all 16 CTest suites, the LAN9253 budget example (592 B and 640 B used),
eligibility, reports, repository integrity and 13 repository tests.

Two fresh parallel reviews found no blocker. Rechecked Table 6-1,
RESET_CTL self-clearing and ignored writes, PDI rights, the clock strap
exceptions and the conflicting wake notes on the pages above. The
timing correction excludes both delays from the PHY hold check and
preserves the publication checks. All 32 cached PDFs verified offline.
The inventory self-test rejected all 11 mutations.

- Reran all 16 UBSan suites with features OFF and ON. All 40 files per
  extraction matched the accepted tree, comparing the component manifest
  as YAML. Both PlatformIO native clients and both CMake modes passed.
  Verified the SDK pin, application inputs and ten library sources and
  objects in each of the three ESP32-S3 builds from the correction.
- Each extraction again passed the optimized reset and system access
  suites, 30 maximum-poll cases, 5,130 observation faults and 56,160
  PHY timing cases.
- A separate temporary UBSan test passed 1,680 interrupted writes per
  extraction across the three chips and five clock rates. Each key launch
  and RESET_CTL request saw zero through seven clocked bytes, with and
  without failed CS release. The adapter reported zero known progress
  and the same native error throughout. Only the 210 complete frames
  took effect. All cases preserved possible writes, outstanding commands
  where applicable and separate cleanup status. No replay occurred.
  Startup succeeded after bus restoration and simulated external reset.
- The registered model vector changes strap inputs at the simulated
  release timestamp to test latch ordering. It cannot establish physical
  setup or hold. Another 15 cases per extraction kept inputs stable for
  1 µs on each side of release and confirmed the same sampled values.
  The manuals specify 200 ns setup and 10 ns hold on pp. 317/391/413.

Closure changes only the ledger, index and this report. Eligibility
selected [prompt 15](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/15_al-dl.md) with 14 complete.
Hosted GCC, Clang, sanitizer, package and target jobs remain deferred.
No local Clang or ASan run, hardware, physical timing, interoperability
or conformance evidence. Physical reset checks remain with
[prompt 73](../prompts/94_case-73-load-recovery.md).
