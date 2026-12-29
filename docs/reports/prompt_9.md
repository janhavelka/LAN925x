# Prompt 9 — Introduce the controller object and its access states

Status: COMPLETE
Revision: bf5db38c2c8051d2f949286854c9f4f5ef14653e
Output: access-state
Checks: PASS

## Evidence

Phase d accepted the clean revision above on main, equal to origin/main
at dispatch. Review covered the full diff from the phase b base
`3bfbb9de9f17232e9bb8817fd9004a9a64a8fd7a` through the implementation at
`1c5c2cda7bdf15baee2809adf3d8494f130bc698` and the phase c test changes.
The wrapper's phase b receipt covers
the working changes on that base. Both inventory checks, whitespace,
Release configure and build, all 11 CTest suites, eligibility, reports
and both repository checks passed. Before closure the checker selected 9 with
eight prompts complete. [Prompt 5](prompt_5.md) still supplies the shared
bus, per-device generation, fault scripts and independent wire decoder.
The intervening model changes add interrupt samples and startup fields.
Only closure records changed between [prompt 8](prompt_8.md) acceptance
at `c63b3c27` and the phase b base.
Its ordered recipe and explicit board checks remain intact. No inventory
row belongs to prompt 9.

### Controller and ownership

- [Controller.h](../../include/LAN925x/Controller.h) binds the copied port,
  SPI profile and board declaration without callbacks. Copy and move are
  disabled. The [lifetime contract](../architecture.md#controller-lifetime)
  covers the borrowed context, owner serialization, reset notifications
  and retiring references before generation reuse. A change from the
  maximum count to zero is visible. A full cycle back to the same value
  cannot be detected by equality.
- [Controller.cpp](../../src/Controller.cpp) and the private
  [session](../../src/ControllerSession.h) keep discovery, validation
  and publication under one instance guard. A nested probe returns
  `Busy`. A ready state carries its last time and generation into the next
  operation. `invalidate()` closes before a simulated reset with zero
  exchanges. Driver-issued resets belong to prompt 14.
- [HostProbe.cpp](../../src/HostProbe.cpp) and
  [SystemAccess.cpp](../../src/SystemAccess.cpp) share identification,
  wire reservations and fault priorities. The member probe checks the
  startup declaration for external EEPROM and four-wire SPI `0x80`.
  The free probe keeps all five maps. Both allow at most twice the poll
  limit plus one exchanges. Neither accepts a saved result to open access.
  The private test feeds model fields to the actual recipe without
  issuing CSR commands. Live reads and startup belong to prompts 10 and 11.
- A confirmed refusal before the first CS preserves readiness. A failure
  after possible clocks closes access. A generation change returns to
  closed. Failed cleanup leaves the state uncertain even with reset.
  Only `busNotReleased` can remain open on this retired read-only path.
  The owner stops traffic to every chip sharing that bus until CS and
  exclusive ownership are restored. No general writes or application policy.
- One controller occupies **88 bytes** with Windows x86-64 GCC 15.1
  and **72 bytes** with ESP32-S3 Xtensa GCC 15.2. The host test printed
  `sizeof(Controller)`. The cross-compiled object contained a byte array
  of that size measured with decimal `nm -S`. These exclude the borrowed
  context and per-call stack.

### Source and focused checks

- Verified all 32 cached PDFs offline. Reviewed the existing read path,
  manual wake, READY restrictions, design revision and possible effects
  of interrupted reads against [the pinned editions](../reference/README.md).
  DS00001909A pp. 34, 46, 302–304, DS00003421B pp. 42, 55, 176, 376–377
  and DS00003422B pp. 42, 55, 197, 398–399. No new register or timing rule.
- The [access_state suite](../../tests/test_controller.cpp) uses the
  [chip model](../../tests/support/ChipModel.h) with an observation hook.
  It checks exact 40 MHz FASTREAD frames for LAN9252/53/54, frozen time,
  ignored wake, bounded polling, silent rejection, nested callers, equal
  generations, shared CS failure and stale results. Reset, rollback and
  deadline equality were injected around all three exchanges, between
  discovery and validation and just before publication.
- An independent source review identified a timely exchange reported as
  late when only the later check reached the deadline. After correcting
  the rollback stimulus to exceed elapsed time, six deadline cases failed
  before the fix. [AttemptResult](../../include/LAN925x/OperationResult.h)
  now distinguishes `deadlineAfterReturn` from `lateReturn()`. Both
  suppress stale words. Tests retain earlier native and cleanup errors.
  Rebuild adapters and clients together as described in the changelog.
- Fresh parallel source and vector reviews found no remaining blockers.
  An independent assertion-enabled UBSan harness passed 65,376 cases per
  extraction across the three chips at 20, 30, 30.000001, 40 and 80 MHz.
  It checked every TX prefix and available RX prefix at each command,
  reset, release failure, late exchange and publication expiry, with
  closed and privately validated controllers and an independent peer.
- GCC 15.1 strict C++17 Debug, workflow warnings, no exceptions or RTTI,
  trapping UBSan and libstdc++ assertions passed all 11 CTest suites and
  isolated public headers with features off and on. Optimized NDEBUG
  controller tests passed with UBSan against each extraction.
- Verified 35 files per archive including the new source, public and
  private headers and updated source list. Managed PlatformIO 6.2.0 and
  isolated 6.1.19 ran the native 1.2.1 consumer. Both extracted CMake
  consumer modes passed. The packaged consumer, offline app and declared
  compile-only app built for ESP32-S3 with the extracted ESP-IDF component.
  The 6.1.1 SDK matched the workflow pin `051e4c4e`. Activation through
  `idf.cmd` could not locate esp-clangd. The side-by-side environment
  helper, SDK Python and process-local paths ran the build list.

### Phase c independent review

The source and rights review and the independent vector review ran in
parallel. Neither found a driver defect. The lead checked the full diff,
producer contracts, lifetime, wrap and publication rules. All 32 cached
PDFs verified offline. The pin tables, initialization polling, instruction
figures and clock notes supplement the register pages above.

| Check | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Four-wire pins and startup polling | 12–16, 104 | 13–14, 145 | 13–15, 166 |
| READ and FASTREAD | 106–108, figures 10-4/5 | 151–153, figures 9-6/7 | 172–174, figures 9-6/7 |
| Clock limits, PDI and Product ID | 119, 242, 292 | 178, 311, 363 | 199, 332, 385 |

Manual wake and interrupted reads can have effects. The probe polls
BYTE_TEST before HW_CFG and requires READY bit 27 before ID_REV. The
host design revision and Product ID silicon revision remain separate.
Only the private seam can supply the recipe observations in this phase.

- Extended [access_state](../../tests/test_controller.cpp) on all three
  parts after the vector review identified missing direct clock regression
  coverage in `state()`. A ready observation rejects reentry and refreshes
  the clock. A rollback relative to that sample closes access without CS.
  After a lost reply a successful host match leaves access uncertain until
  fresh validation. Two temporary mutations, dropping the clock update and
  restoring readiness on a host match, each failed on all three parts.
- GCC 15.1 strict C++17 Debug with the phase b UBSan flags passed all 11
  suites and isolated headers with features off and on. A separate frozen
  clock harness passed 24 cases at 20 and 40 MHz with 65,535 polls per
  phase. It checked the exact frames, samples and byte totals for success,
  publication expiry and reset at 131,071 exchanges and READY exhaustion
  at 131,070.
- All 35 files in each phase b extraction matched the checkout, comparing
  the serialized component manifest as YAML. Both PlatformIO consumers
  and both CMake client modes passed again. Rebuilt and ran the extended
  NDEBUG controller suite and the 65,376 assertion-enabled UBSan vectors
  per extraction. The controller still measures 88 bytes on the host and
  72 bytes in the phase b Xtensa object. The three ESP32-S3 builds used
  those unchanged package inputs in phase b.

### Phase d acceptance

- The wrapper passed the phase c checkpoint including both inventory
  checks. Its clean acceptance receipt for `bf5db38c` passed whitespace,
  strict C++17 Release configure and build, all 11 CTest suites, eligibility,
  reports, repository integrity and all 13 repository tests. The offline
  LAN9253 example reported 592 B and 640 B used.
- Fresh parallel source and vector reviews found no blockers. All 32
  cached PDFs verified offline. The caller must keep the port context
  alive, serialize access and retire old references before generation reuse.
  The shared bus owner must stop all traffic after a failed CS release.
- The optimized NDEBUG controller suite passed with UBSan. A separate
  assertion-enabled UBSan harness passed 252 publication cases across all
  three parts at 20 and 40 MHz. It combined a match or six response failures
  with reset, deadline equality, clock rollback and nested calls. The first
  failure survived and every invalidated or expired word was suppressed.
  All 24 maximum-poll cases passed again.
- All 35 files in each phase b extraction matched the accepted checkout,
  comparing the serialized component manifest as YAML. The 65,376 vectors
  passed again per extraction. Closure changes only this report, the index
  and the ledger. The checker selected [prompt 10](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/10_csr-read.md).

Hosted GCC, Clang, sanitizer, package and ESP32-S3 jobs remain deferred.
No local Clang or ASan run, hardware access, live startup, interoperability
or conformance evidence.
