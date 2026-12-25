# Prompt 9 — Introduce the controller object and its access states

Status: PARTIAL
Revision: 3bfbb9de9f17232e9bb8817fd9004a9a64a8fd7a
Output: access-state
Checks: PASS

## Evidence

Phase b tested the working changes above the dispatch revision on main,
equal to origin/main at dispatch. The prompt checker selected 9 with
eight prompts complete. [Prompt 5](prompt_5.md) still supplies the shared
bus, per-device generation, fault scripts and independent wire decoder.
The intervening model changes add interrupt samples and startup fields.
Only closure records changed since [prompt 8](prompt_8.md) at `c63b3c27`.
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

Phase c independent review and phase d acceptance remain open. The wrapper
owns the Release and repository checkpoint checks and Git writes. Hosted
GCC, Clang, sanitizer, package and ESP32-S3 jobs remain deferred. No local
Clang or ASan run, hardware access, interoperability or conformance evidence.
