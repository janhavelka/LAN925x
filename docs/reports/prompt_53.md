# Prompt 53 — Run the existing suites on both SPI modes

Status: PARTIAL
Revision: 033101783a43f7c79d77459e12b6396f662f947f
Output: direct-parity
Checks: PASS

## Evidence

### Phase b, grouped operations

The wrapper reported main equal to origin/main at the revision above.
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

### Checks and remaining work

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

| Refused or pending | Owner |
| --- | --- |
| Direct EEPROM services, MII, PHY, wake, power and reset | Continue 53 with service ownership, failure and reset tests. |
| Direct example build, cases and console commands | Continue 53 with profile gating and inventory links. |
| SETCFG, WAIT_ACK, higher rates and longer frames | 54 |
| Multiple SPI data lanes and ESP32-S3 port | 55 and 56 |
| Parallel interfaces and target port | 57 through 60 |
| Beckhoff SPI | 61 |
| EEPROM emulation | 62 and 63 |
| LAN9252 direct SPI, indirect engines on 82h | Unsupported by silicon. No enabling prompt. |

Continue phase b. Complete direct fault coverage for remaining operations,
including the named groups currently exercised only by success vectors
or through stack spans. Run extracted consumers and target builds with
the example changes. Wrapper checks on this checkpoint, independent
phase c review and clean phase d acceptance remain pending. Hosted CI is
deferred. No fixture, electrical timing, interoperability or conformance
evidence. Direct timing remains preliminary until [78](../prompts/78_direct-capture.md).
