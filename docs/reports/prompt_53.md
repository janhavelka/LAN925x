# Prompt 53 — Run the existing suites on both SPI modes

Status: COMPLETE
Revision: 05f3c7c02e8dce3c687e0e77a13f1d257827cef1
Output: direct-parity
Checks: PASS

## Evidence

### Phase b, grouped operations

The first checkpoint started from `033101783a43f7c79d77459e12b6396f662f947f`.
[53](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/53_direct-parity.md) followed completed producers
[40](prompt_40.md) and [52](prompt_52.md). Checked the example and case
profile gates against 40 and the SPI session, User RAM, window and
posted write paths against 52. This checkpoint tests changes on that base.
It retains the default-off `LAN925X_ENABLE_DIRECT_SPI` flag, external
configuration EEPROM, declared revisions, four wires, reset dummy counts
and continuous 10 to 12 MHz direct clock. Model revisions are synthetic.

- [CoreAccess](../../src/CoreAccess.cpp) dispatches a validated group
  through the existing CSR or direct operation. FieldAccess shares the
  route check. Reserve later frames and write waits under the same
  deadline, including mixed system and core groups. A direct field takes
  one CS. Split 64-bit values at the DWORD boundary. Keep the existing
  transfer and generation checks and retain possible effects on failure.
- Extended AlDl, Mappings, SpanAccess, Events, Watchdogs, Diagnostics,
  DcRead, SyncPulses, LatchCapture, PinFunctions, ClockControls and
  SyncStart. Host IRQ and timer calls use the ready upper system map.
  See [group limits](../architecture.md#grouped-direct-operations),
  [ownership](../reference/events-and-clocks.md#who-acknowledges-each-al-event)
  and [recovery](../architecture.md#recovery).
- Two independent read-only reviews ran in parallel on source rights and
  test vectors. Verified a shared caller error in Diagnostics and SpanAccess.
  Both omitted the selected PDI when checking startup observations, which
  assumed compatibility. Both now check the declared PDI. A changed
  `0140` leaves diagnostic observations stale and the span destination
  untouched. Checked for errors common to both
  paths with literal addresses, manager side effects, peer-visible bytes
  and independent event masks in addition to comparing returned values.
  Fixed the model's missing direct watchdog reload and upper-map IRQ and
  timer decoding. These reviews cover the initial scope only.

### Source audit

Verified cached references against the [index](../reference/README.md).
DS00001909A p. 242 lists only 80h for LAN9252 Microchip SPI. For the
larger parts checked the following paired pages against the
[direct timing limits](../spi.md#direct-timing).

| DS00003421B | DS00003422B | Evidence |
| --- | --- | --- |
| 13, 24, 166-167, 171-176 | 13, 24, 187-188, 192-197 | Shared WAIT_ACK pin, FASTREAD prefetch, write on final lane or CS rise and section 9.4 controller access errors. |
| 64-66, 372-374 | 64-66, 394-396 | Sections 7.3 and 14. Source-specific IRQ handling, timer and free-running counter. |
| 311, 323-324, 327, 329, 345 | 332, 345-346, 349, 351, 367 | PDI selection, AL events, section 11.16.40, PDI watchdog and manager status. |
| 347-349, 352, 356, 359-361 | 369-371, 374, 378, 381-383 | Time snapshots, clock controls, SYNC release and edge capture. |

### Host evidence

The existing suites use [SPI vectors](../../tests/support/SpiVectors.h)
independent of production framing. Check exact requests, receive lengths,
CS counts, target effects and pending sources. Direct frames must address
the selected ESC field, RAM range or upper host word. No indirect CSR or
FIFO transaction is expected. ESC diagnostics at `0300` are valid.
LAN9252 direct and disabled profiles remain silent on rejected requests.

[Stack replay](../../tests/test_stack_access.cpp) uses a 64-byte port,
one 16-byte read and one 112-byte write. Counts include headers and dummy
bytes and exclude startup and mapping setup.

| Device | PDI and test clock | CS assertions | Wire bytes |
| --- | --- | ---: | ---: |
| LAN9252 | 80h, 40 MHz | 14 | 222 |
| LAN9253 and LAN9254 | 80h, 40 MHz | 14 | 230 |
| LAN9253 and LAN9254 | 82h, 12 MHz | 3 | 139 |

- Cutting the last direct write after one data byte commits that byte
  at `116D` on CS rise in the model. Report 61 confirmed and 112 possible,
  an open buffer and a possible write. Withhold the continuation.
  Reconcile ownership with the stack before reuse. No replay or FIFO abort.
- Lost timestamp replies withhold the sample. The low read may already
  have latched time or consumed a single event. An interrupted activation
  sweep likewise retains possible effects. Restore CS, handle outstanding
  writes, invalidate uncertain observations and repeat startup as required.
- [Diagnostics](../../tests/test_diagnostics.cpp) exercises `030E` bits
  2, 1 and 0 by injecting busy at command start, first output and write
  commit, including a partial DWORD at CS release. Verify sequential
  counts, latest reason and network clear. Timing collisions are injected,
  with no assumption that a clean transport result excludes an error.

### Grouped operation checks

Passed 17 focused CTest suites in each strict C++17 Release configuration
with direct SPI alone and with all optional features off. The optimized
build exposed an ambiguous write width in a test vector. Fixed both
single-byte mapping and latch expectations. Updated the lost binding
assertion to expect `NotReady` and retain the no-callback checks.
The all-options Debug build includes CLI maintenance, trapping UBSan
and libstdc++ assertions. Of 56 suites, 55 passed and `mii_management`
timed out at 15.13 seconds with no diagnostic. The unchanged isolated
retry passed in 6.39 seconds. A full rerun passed all 56 suites,
including MII management in 8.69 seconds with the original timeout.
The inventory and all rejection checks passed for 309 rows and 132
public selectors. Whitespace checks passed. Eligibility still selects 53.

### Phase b, services and reset

The wrapper verified main equal to origin/main at `879a538ffce94055d7be839c73039db30a51bdb9`.
Its receipt for the first checkpoint on `0331017` passed inventory,
whitespace, native configure, build and all 56 tests, eligibility,
repository and metadata checks. The following changes are on top of
that checkpoint. Two fresh parallel read-only reviews covered service
rights and independent vectors. Checked the findings against the code,
the diff and the verified primary cache. These scope checks leave the
whole-prompt review for phase c.

| DS00003421B | DS00003422B | Checks |
| --- | --- | --- |
| 13, 24, 40-42, 46-50 | 13, 24, 40-42, 46-50 | WAIT_ACK and PME mux, table 5-1 system map, reset scope and hold. |
| 55-57, 166, 171-175 | 55-57, 187, 192-196 | PMT_CTRL, two clock-disable writes, ignored wake cycle and posted writes. |
| 304, 311, 331-339 | 325, 332, 353-361 | PDI reset byte, 82h selection, EEPROM and MI claims, status and release. |

- Rechecked notes 24-28 and 30-32 on ownership and command effects.
  Keep external EEPROM assignment stable and enforce verified release.
  The emulation event rule does not grant ordinary command rights.
  Retain the conservative busy-to-idle requirement, first-load limits
  on MI detection and the existing bench qualifications.
- [EEPROM read](../../tests/test_eeprom.cpp) takes 24 direct exchanges
  and 171 bytes with two status polls. [Maintenance](../../tests/test_eeprom_maintenance.cpp)
  checks both synthetic 82h images, readback and a lost reload reply.
  [MII](../../tests/test_mii.cpp) needs 41 exchanges and 297 bytes
  for a basic read, 54 and 393 for a masked write with two polls per
  command. Check commands at CS 21 and 38 against actual delayed effects.
  The fault sweeps compare literal frames, claim and release, possible
  effects, poll progress and recovery, including lost consuming reads.
  Only the compatibility path reports an outstanding CSR command.
- PHY observations, maintenance, MMD and signal quality now exercise
  both maps. Checked HW_CFG at `3074` and direct TDR launches. Fixed
  shared accounting across grouped sessions so earlier posted write
  waits stay in the aggregate deadline. Checked time left for cleanup
  after the MI launch and the full two-claim D3 admission boundary.
- [Wake](../../tests/test_wake.cpp) covers retained causes, IRQ ordering,
  filter configuration and interrupted acknowledgement. [Power](../../tests/test_power.cpp)
  checks PMT_CTRL at `3084`, two consecutive disable writes, no indirect
  engine probes and a lost command on the second PHY. Corrected the
  model's FIFO guard on direct sleep, the simulated clock at admission
  and the accepted command count when reset follows the last byte.
- [Reset](../../tests/test_reset.cpp) checks `31F8` or consecutive
  `0041` writes with separate CS and two ticks per posted write.
  Reserve the 80 ms hold and ignored CS before signature and READY.
  Check all three key failures without replay, reset domains, retained
  IRQ sources and timer state. See [limits](../architecture.md#grouped-direct-operations)
  and [recovery](../architecture.md#recovery).

### Service checkpoint checks

Passed 20 focused CTest suites in each strict C++17 Release build
(all options with CLI maintenance, direct only, all options off) and
in Debug with all options, CLI maintenance, trapping UBSan and libstdc++
assertions. An earlier Debug PHY observation timeout passed on isolated
retry and again in the final set in 8.36 seconds. The final Debug set
took 64.62 seconds with unchanged timeouts. Fixed strict conversion
diagnostics in the test vectors before the final runs.

`scripts/check_standalone.py packages` passed the omitted client, public
header checks, both isolated PlatformIO and ESP-IDF extractions, archive
audits and consumer builds with both source settings. The 82h inventory
row now links all ten service and reset suites. Inventory self-tests,
whitespace and eligibility passed. Prompt 53 remains selected.

### Phase b, console and interrupted operations

The wrapper verified main equal to origin/main at `1283fae8afa8ab5948e86f0fd78bee88892b5202`.
Its receipt for the service changes on `879a538` passed inventory,
whitespace, native configure, build and all 56 tests, eligibility,
repository and metadata checks. This checkpoint adds the following
changes on top of that tested work.

Two fresh parallel read-only reviews checked profile admission and
rights, and independently derived expected transfers. Rechecked the
[direct limits](../spi.md#direct-timing), event ownership and cached
Microchip references. DS00003421B pp. 166-167, 171-175 and DS00003422B
pp. 187-188, 192-196 distinguish early read fetch, final write lanes
and CS release. WAIT_ACK stays unused. The host-only 20 and 40 MHz
probes on 82h give no authority to run the exerciser at those rates.

- Added the 82h profile to all 17 [cases](../../examples/common/README.md),
  the [console](../../examples/01_bringup_cli/README.md), runner and
  [inventory](../reference/chip-inventory.json). The direct option
  defaults off. Keep the same ownership, isolated peer, explicit
  maintenance, cancellation and reset gates. Check both direct parts
  at 10 and 12 MHz and reject 52 before CS. Serial profile tests use
  stubs and offline validation only.
- Verified two assumptions in the common case runner. The diagnostic
  filter selected only CSR observations, hiding direct AL requests.
  It now matches the declared path. The old scratch estimate based
  on host reads omitted direct pads and posted write waits. Reserve
  41 wire bytes and four wait ticks. At 10 MHz, exactly 30 us left
  after the first read blocks the write. Tests check restoration,
  lost replies and retained open flags.
- Check independent runner limits, terminal addresses, wire totals
  and absence of a CSR command. Two monitor passes take at most 22
  direct or 46 compatibility exchanges. Verify pending AL sources,
  timer-only acknowledgement and bounded service polls. Check a
  corrupted profile, command, phase, limit or byte total stops the run.
- Extended failure sweeps for field access, AL, mappings, diagnostics,
  SYNC and latch capture. The model rejects a three-byte cycle register
  write on width grounds. The driver still reports a possible write.
  [Buffer handoff](../../tests/test_buffer_handoff.cpp) checks exact
  frames, reader pinning, repeated data, mapping revocation, manager
  deactivation and interrupted mailbox tails. A short FASTREAD missing
  the final data byte can close the modeled mailbox during prefetch.
  Keep closure uncertain and inhibit replay. Check image planning on
  both maps and direct RAM transfers crossing `2000h` without FIFO access.

### Console checkpoint checks

Passed 15 focused suites in each strict C++17 Release build (all options
off, direct only, all options with CLI maintenance) and in Debug with
all options, CLI maintenance, trapping UBSan and libstdc++ assertions.
Fixed strict integer comparisons and made the vector header include
its effect declaration. Corrected initial test expectations for the
short SYNC write and mailbox prefetch against the model above.
Inventory self-tests passed for 309 rows and 132 public selectors.

Both isolated package checks verified 85 files each, the omitted
client, archive audits and consumer builds with both source settings.
The pinned 6.1.1 launcher lacked esp-clangd and could not invoke idf.py.
Used the side-by-side environment helper and SDK Python in the build
process. All eight ESP32-S3 map and binary checks passed including
the [LAN9253 direct image](../../tests/boards/direct10.h). The managed
PlatformIO wrapper built offline, compatibility and LAN9254 direct
Arduino images using installed packages. Only the direct image linked
the direct planner in each matrix. Synthetic inputs are compile-only.

### Phase c independent review and fixes

The wrapper verified main equal to origin/main at `615f181e4c9e823642a0d11c999a2ae0c9f0f07b`.
Its receipt for the console changes on `1283fae` passed inventory,
whitespace, native configure and build, all 56 tests, eligibility,
repository and metadata checks. Two fresh parallel read-only reviews
covered source and access rights and independent transfer vectors across
all three checkpoints since `0331017`. Rechecked the diff, findings and
primary cache. The cyclic counts above agree with the 64-byte port limit.
Rechecked direct map isolation, LAN9252 refusal, ownership of consuming
reads, lost timestamp halves, partial writes and the console case limits.

- Found a common error on both SPI paths. A caller could declare all
  pads free and arm PME on an enabled WAIT_ACK output. The new
  [wake test](../../tests/test_wake.cpp) reproduced this before the fix.
  [Wake](../../src/Wake.cpp) now rejects the conflict before any callback.
  Covered all eight SPI configurations on both paths of both larger
  parts, including disarm. Configuration 4 enables event output alone.
  Checked DS00003421B and DS00003422B table 3-7 p. 24, mux guidance
  p. 52, PMT_CTRL p. 58 and note 15 on pp. 315 and 336 respectively.
  At 10 and 12 MHz the tests also check exclusive deadlines for the
  complete direct arm and observation plans including posted waits.
- The [AL event test](../../tests/test_al_events.cpp) holds AL control and SM2
  pending together and injects a watchdog event during service. A
  64-byte direct image takes two CS and 77 wire bytes. Check withdrawal,
  lost final reply, failed release and the residual event after recovery.
  [Stack access](../../tests/test_stack_access.cpp) now interrupts both
  direct mailbox tails at six fault points. A pre-CS refusal preserves
  the earlier opening. A short read can already have closed the mailbox.
- [Diagnostics](../../tests/test_diagnostics.cpp) now injects busy on
  the second output and the second commit, both full and partial.
  Check sequential counts and the last reason at `030E`. In the model
  five complete write bytes leave a legal tail. Extra clocks into an
  incomplete byte set bit 3 on CS release. Verify deferred release,
  single commit and startup before sampling again. See section 9.4
  and section 11.16.40, DS00003421B pp. 176, 327 and DS00003422B
  pp. 197, 349. These injected conditions establish software behavior.
- Corrected the inventory links for direct buffering and process
  images. The scratch case exercises buffered writes. A process image
  still requires an approved mapping, buffer ownership and isolated peer.

### Phase c checks

Passed 16 focused suites in each strict C++17 Release build with all
options off and with direct alone. All 56 suites passed in Release
and in Debug with trapping UBSan and libstdc++ assertions, both with
all options and CLI maintenance. Inventory self-tests passed for 309
rows, 132 selectors and 21 rejection checks. Whitespace and eligibility
checks passed.

Both package extractions verified 85 files each. The omitted client,
headers, archive audits and both consumer settings passed. Built each
extraction again with direct and wake enabled and ran the wake suite
against each archive. The managed PlatformIO wrapper passed all three
Arduino console builds and selection checks.

The pinned launcher still could not activate esp-clangd. Used the
6.1.1 environment helper and SDK Python locally. The first temporary
example copy omitted `sdkconfig.defaults` and the process lacked the ROM
ELF path. Restored the unchanged defaults and set the path in that
process. The extracted ESP-IDF component compiled with direct and wake
enabled. The LAN9253 ESP32-S3 direct image passed map and binary checks.
This build does not exercise wake on a board.

### Phase d acceptance

The wrapper verified main equal to origin/main at the revision above.
The phase c edits on `615f181` passed the wrapper's inventory, whitespace,
native build, 56 tests and repository checks. The clean acceptance
receipt for `05f3c7c` passed whitespace, strict C++17 Release configure
and build with default options, all 56 suites, the offline budget example,
eligibility, reports, repository integrity and 17 repository tests.
The LAN9253 example used 592 B for 96 B of input and 640 B for 112 B
of input, each with four SyncManagers.

Two fresh parallel read-only reviews covered source and access rights
and independent test vectors across the 89 files changed since `0331017`.
Neither found a closure blocker. Reverified the primary cache and checked
the findings against the diff, direct timing and AL event ownership.

- The direct cyclic exchange uses 21 bytes for the read and 64 and
  54 bytes for the two writes. The compatibility totals remain 14 CS
  and 222 or 230 bytes as tabulated above. Checked the cut at `116D`,
  held IRQ, lost timestamp halves, sequential `030E` errors, LAN9252
  refusal and separation from the indirect engines.
- Matched all 85 inputs in each phase c extraction, comparing the
  reserialized ESP-IDF manifest as YAML. Confirmed the default archives
  omit the direct planner and wake arm symbols. With both options on,
  freshly linked stack access, buffer handoff, AL events, DC reads,
  diagnostics, wake, fixture cases and reset tests passed against
  each archive. The host console passed all 19 offline replay tests
  with each archive. Maintenance was off for the PlatformIO extraction
  and on for the ESP-IDF extraction.
- Rechecked the existing ESP32-S3 direct map, binary and compiler
  definitions, and the offline, compatibility and direct Arduino
  console selections against unchanged inputs. No firmware rebuild
  or hardware access in this phase.

### Refused features and evidence limits

| Refused or pending | Owner |
| --- | --- |
| SETCFG, WAIT_ACK, higher rates and longer frames | 54 |
| Multiple SPI data lanes and ESP32-S3 port | 55 and 56 |
| Parallel interfaces and target port | 57 through 60 |
| Beckhoff SPI | 61 |
| EEPROM emulation | 62 and 63 |
| LAN9252 direct SPI, indirect engines on 82h | Unsupported by silicon. No enabling prompt. |

Closure changes only the ledger, report and index. Eligibility selects
[54](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/54_direct-rates.md) with 53 complete. Hosted CI is
deferred. Clang and AddressSanitizer jobs remain unverified. No fixture,
electrical timing, interoperability or conformance evidence. Direct
timing remains preliminary until [78](../prompts/94_case-78-direct-capture.md).
