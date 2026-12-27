# Prompt 53 — Run the existing suites on both SPI modes

Status: PARTIAL
Revision: 879a538ffce94055d7be839c73039db30a51bdb9
Output: direct-parity
Checks: PASS

## Evidence

### Phase b, grouped operations

The first checkpoint started from `033101783a43f7c79d77459e12b6396f662f947f`.
[53](../prompts/53_direct-parity.md) followed completed producers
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

The wrapper verified main equal to origin/main at the revision above.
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

### Remaining work

| Refused or pending | Owner |
| --- | --- |
| Direct example build, cases and console commands | Continue 53 with profile gating and inventory links. |
| SETCFG, WAIT_ACK, higher rates and longer frames | 54 |
| Multiple SPI data lanes and ESP32-S3 port | 55 and 56 |
| Parallel interfaces and target port | 57 through 60 |
| Beckhoff SPI | 61 |
| EEPROM emulation | 62 and 63 |
| LAN9252 direct SPI, indirect engines on 82h | Unsupported by silicon. No enabling prompt. |

Continue phase b. Complete direct fault coverage for remaining operations,
including the named groups currently exercised only by success vectors
or through stack spans. Repeat extracted consumers and target builds with
the example changes. Wrapper checks on this checkpoint, independent
phase c review and clean phase d acceptance remain pending. Hosted CI is
deferred. No fixture, electrical timing, interoperability or conformance
evidence. Direct timing remains preliminary until [78](../prompts/78_direct-capture.md).
