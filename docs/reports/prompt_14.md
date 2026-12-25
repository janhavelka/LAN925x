# Prompt 14 — Provide chip resets and one recovery table

Status: PARTIAL
Revision: 202864da12586fa71aa28b62b44c87fd0fea0f20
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

The wrapper verified main equal to origin/main at the revision above.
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
strap and NASR effects need [physical confirmation](../prompts/73_load-recovery.md).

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

The wrapper's native and repository receipt for this diff, independent
phase c review and clean phase d acceptance are pending. Hosted GCC,
Clang, sanitizer, package and target jobs remain deferred. No hardware,
physical timing, interoperability or conformance claims.
