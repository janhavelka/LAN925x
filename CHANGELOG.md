# Changelog

All notable changes are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

Development version `0.1.0-dev.1`. Host tests and firmware builds provide
software evidence. No physical profile or end-to-end EtherCAT cycle has
been qualified.

### Added

- A portable C++17 driver for LAN9252, LAN9253 and LAN9254 with a typed
  register catalog, explicit part profiles, checked sample and RAM
  arithmetic, and offline FIFO burst planning.
- A read-only SPI host probe with exact design revision checks and a
  separate startup recipe for the loaded PDI, EEPROM status, silicon
  revision, resources and straps. Compatibility SPI supports stepped
  and blocking startup on all three parts.
- A caller-owned `Controller` with reentry and reset generation checks,
  absolute deadlines, exchange limits and explicit recovery obligations.
  `OperationResult` and `ProbeResult::detail` preserve byte counts, native
  failures, cleanup failures and possible device effects.
- Checked field reads, User RAM reads, writes and masked updates, plus
  link and AL operations. Station alias and paired AL status writes
  preserve progress if interrupted.
- SyncManager and FMMU snapshots, revocable mapping tokens, explicit
  activation handling and process RAM window checks. `FifoRead` and
  `FifoWrite` use current FIFO credits and distinguish host and core
  progress. `FifoAbort` provides explicit recovery.
- `BufferTransfer` for mailbox spans and buffered process images.
  `readSpan`, `writeSpan` and stepped `SpanAccess` let a stack request
  classified address ranges. Reads that consume events require explicit
  acknowledgement of their effects.
- Host IRQ and timer operations, bounded AL event passes, watchdog
  snapshots and a separate process watchdog acknowledgement. Passive
  diagnostics preserve pending requests and expose PDI error codes.
- Distributed clock observations, SYNC pulse configuration and selective
  acknowledgement, LATCH edge modes and timestamp reads. Optional clock
  controls cover LAN9253/54. A separate 64-bit SYNC start option applies
  to all three parts.
- Routed GPIO and LED control, LAN9253/54 LED polarity, an optional
  crystal clock test on an isolated IRQ pin, and stepped chip, core,
  digital and PHY resets.
- External EEPROM reads under a checked assignment. Optional features
  cover single-word writes, reloads and the offline configuration codec
  for words 0–7, including digital I/O pin mapping.
- LAN9253/54 EEPROM emulation for bootstrap selectors `000` through `101`,
  with checked images, stepped port handoff and caller-owned content.
  Use `supplyConfiguration` with the complete image for boot and reload
  replies and `supply` for ordinary EEPROM reads.
- MII management, PHY status and interrupt handling, and port counters.
  Optional modules cover extended registers, energy detection, LAN9253/54
  EEE writes, alternate interrupts, identifier writes, maintenance,
  signal quality, power transitions, wake sources and PME routing.
- Optional LAN9253/54 direct SPI startup, register operations and process
  RAM through `0x2FFF`. The static four-wire profile uses 10–12 MHz.
  Rate options add long commands, higher clocks, SETCFG and held-CS
  transfers with timed pauses or WAIT_ACK. With reset dummy counts,
  continuous single-lane FASTREAD has a calculated upper bound of
  14,754,098 Hz. Physical timing remains open.
- Optional dual, quad and SQI transport for compatibility SPI on all
  parts and direct SPI on LAN9253/54. Optional Beckhoff SPI on LAN9253/54
  includes address-phase event samples and direct RAM access.
- Optional compatible parallel HBI on all three parts and direct HBI on
  LAN9253/54 with native byte and word cycles, fixed waits or WAIT_ACK.
  The caller supplies the port and handles external reset after an
  uncertain transfer counter.
- CMake, PlatformIO and ESP-IDF integration, a source list, version
  metadata and offline measurement examples. Standalone checks cover
  individual headers, simulated faults, archive contents, extracted
  package consumers and builds that omit the library.
- Checkout-only examples for a simulated bus, a host console and ESP32-S3
  firmware. The offline compatibility campaign tools prepare profiles,
  simulate trials, compare independent records and replay retained
  evidence. Run `python3 tools/lan925x_hil.py --campaign-plan` in a checkout
  to inspect the plan without contacting a device.
- Host regressions for FIFO boundaries, lost read launches on all four
  starting lanes, direct SPI sample timing, grounded wake pads and late
  ESP-IDF transaction completion.

### Changed

- Rebuild adapters and consumers together. The layouts of `Controller`,
  operation workspaces, `SpiTransfer`, `ProbeResult`, `AttemptResult`,
  `FifoResult`, `MiiResult`, `EepromMaintenanceResult` and `OpenConditions`
  have changed. Existing positional SPI initializers and probe status
  values remain supported.
  Use `ClockActivity::NotStarted` only for a proven refusal before CS.
  Check `deadlineAfterReturn` and `handshakePossiblyConsumed` even if no
  payload was delivered.
- Rename `ConfigArea::interface` to `ConfigArea::pdiConfig` in clients
  built against early development snapshots to avoid a Windows macro.
  `ExternalPhy::medium` defaults to copper. Select LAN9252 fiber explicitly.
- Compile-time checks require `LAN925X_ENABLE_DIRECT_SPI` for
  `LAN925X_ENABLE_DIRECT_RATES` and `LAN925X_ENABLE_PHY_MMD` for
  `LAN925X_ENABLE_PHY_EEE_WRITE`. Apply the same definitions to all clients
  and library sources.
- Standalone reads of ASIC Configuration at `0x0142` now expose the
  documented bits under mask `0x8080` on LAN9252 and `0xC0C0` on
  LAN9253/54. LED routing still checks the full reply.
- Consolidated the physical procedures into one attended campaign with
  separate evidence per case. Keep earlier format 3 bundles for replay.
  To [freeze a new bundle](docs/campaign-rehearsal.md#rehearse-and-freeze),
  supply all three provenance files and set `fixture_scope` for a nonempty
  catalogue. Use `--synthetic` for test fixtures. Verify the new seal and
  its build receipts offline with `--campaign verify`.

### Fixed

- S3 declaration controls now exercise the host probe and EEPROM
  emulation guards. Replay rejects placeholder refusals and checks
  measured clock and load intervals against frozen limits.
- Campaign admission refuses a direct SPI profile whose clock tolerance
  and declared uncertainty leave no passing FASTREAD interval. The
  capture comparison uses the same bounds.
- The case 72 refusal of GPIO1 sends a well-formed request, so only the
  missing connection can refuse it on profiles with output pair 0 enabled
  and no MII. It runs on a port without a bus. The worksheet names the
  other reason where one applies.
- External EEPROM maintenance can repeat the verification READ up to
  15 times after an idle acknowledge error while the memory is storing.
  WRITE and RELOAD remain single-attempt. Case 76 now requires the
  repeat count at the end of each `word` line. If the time left is too
  short for another READ, the write goes to the checked release and ends
  with `NotReady` and `writePossiblyCommitted`. `Deadline` with the open
  claim remains when even the release does not fit. A clock that stands
  still for 65,535 checks of the wait before another READ also ends in
  the checked release and `NotReady`. On SPI 82h a stopped clock cannot
  confirm that release, so `releaseFailure` and `eepromClaimUnresolved`
  are set.
- Discovery keeps its first sample of time and generation on a revoked
  direct SPI binding and on a host bus after an external reset. Startup
  with EEPROM emulation on direct SPI keeps the generation that served
  the load, even after a direct write without a confirmed end. A reset
  or a clock that steps back in between now closes access instead of
  starting traffic.
- The chip reset recovery waits one more microsecond, so that the time
  between the last key and the first BYTE_TEST stays at 80 ms or more
  with a clock that rounds down.
- The documented startup limit for HBI counts all 12 reads of the
  validation in addition to two per EEPROM poll.
- An 8-bit direct host bus reads only the low byte of AL Control, so one
  consume cannot release two network requests. Bits 15:8 are reserved
  and read as zero there.
- Next-pulse reads on a direct host bus sample the lower word twice and
  return `Invalidated` if a pulse advanced between native cycles.
- With `EmulationPorts`, one generation advance after a completed RELOAD
  keeps the loaded endpoint, so polling and startup can continue. Count
  a later reset separately or report it with `notify`.
- PHY maintenance keeps the original refusal in `detail.code` if the
  final MI release fails and reports that failure in `releaseFailure`.
- The ESP32-S3 console yields for one tick after each input line.
  Senders must wait for the matching `end` before the next request.
- Manual serial issuance rechecks the persisted admission before
  confirmation. Campaign firmware parks after the final flush. Capture
  checks the PC queue at the response deadline and rejects trailing output.
- Equipment import requires one external sleep access and includes
  supervisor uncertainty at setup and restoration. Regenerate external
  MII declarations with `refclk` on MII_CLK25 and omit `mii-txclk`.
- Interrupted attended report publication can resume from retained
  evidence without repeating a request. The aggregate is rebuilt until
  the claim is released, and status shows a `serial-stop` request until
  then. A closed session keeps its status after another session claims
  the fixture. Repeat rehearsal and freeze the changed campaign inputs
  before attended work.
- Campaign waits and decisions use `time.perf_counter`. With the coarse
  Windows `time.monotonic` before Python 3.13 about one wait in three
  stopped the session. The approval prompt and a separate permit now leave
  time for the replay and the durable records before confirmation. The
  runner refuses a permit it finds later. It refuses before it opens the
  port if less than three seconds would remain.
- `pending-permit-N.json` shows this limit for a separate publisher as
  `available_s` and `deadline_ns`. The approved object is unchanged.
- Guided file issuance stores the time that it checked. The guided
  `finish` checks for `serial-stop` again before it releases the claim.
  The approval prompt fits the keyboard input of the platform.
- `equipment-import` refuses a request of the guided workflow, where its
  records file made the later `collect` step fail.
- A byte-order mismatch, READY loss or clock regression now revokes
  earlier validation. Callers must advance the generation and repeat
  startup after a chip, digital or core reset or a possible EEPROM reload.
  An uncertain SETCFG requires restored reset framing and a new generation.
- EEPROM maintenance preserves a primary refusal if release also fails.
  Inspect `releaseFailure` separately. During a port switch, emulation
  waits the extra CSR handoff interval only after the final configuration
  fragment. It checks both HBI endpoints for required external reset
  before new traffic.
- LAN9253/54 wake arming refuses a PME route to an enabled WAIT_ACK
  pad before I/O. Offline wake profiles also reject EEPROM-enabled
  ERRLED or SYNC outputs on the selected PME pad.
- Offline direct SPI comparisons distinguish host READ from RAM FASTREAD,
  check frame length, clock limits, posted writes and WAIT_ACK timing, and
  preserve evidence of interrupted writes. The first-sample interval is
  recorded as `internal_wait_ps` in picoseconds.
- Chip-reset evidence now requires `first_recovery_cs_us` to check the
  80 ms minimum from the final reset key to the next CS assertion.
  A late startup completion alone cannot prove this interval.
- Clarified pin and strap conflicts, reset scopes, EEPROM status,
  PDI and AL events, LATCH and clock ownership, wake flags, watchdog
  disable semantics and possible buffer release before the first FIFO
  pop. The LAN9253/54 upper compatibility FIFO window remains opt-in
  and unverified.

### Removed

- Retired completed development prompts and the separate scope review
  plan. The remaining work covers campaign preparation and measurement.

[Unreleased]: https://github.com/janhavelka/LAN925x/tree/main
