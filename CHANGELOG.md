# Changelog

All notable changes are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

- Optional LAN9253/54 EEPROM emulation for selectors `000` through `101`,
  with checked configuration images, stepped port handoff and caller-owned
  content. Use `supplyConfiguration` with the complete image for boot and
  reload replies. Use `supply` for ordinary EEPROM reads.

Development version `0.1.0-dev.1`. No physical profile or end-to-end
EtherCAT cycle has been qualified.

### Added

- Optional Beckhoff SPI PDI `0x05` for LAN9253/54, with explicit port
  settings, address-phase event samples and direct RAM window access.
- Optional direct parallel HBI on LAN9253/54, with native byte and word cycles,
  fixed or WAIT_ACK timing, and 8 KiB RAM window sessions.
- Optional compatible parallel HBI controller and cycle plans under
  `LAN925X_ENABLE_PARALLEL_BUS`. The caller supplies the port and handles
  an external reset if an interrupted transfer leaves a counter unknown.
- Optional dual, quad and SQI transport for compatibility SPI on all
  three devices and direct SPI on LAN9253/54. Includes bounded mode
  changes, reset recovery and width-aware SETCFG and held-CS pacing.
- Added bounded clock pauses and WAIT_ACK sampling under one CS on
  LAN9253/54 direct SPI. The optional ESP32-S3 port handles a whole
  command in multiple polling transactions, including spans over 64 bytes.
- Added opt-in single-command direct RAM spans and continuous clocks
  through 14,754,098 Hz at reset dummy counts on LAN9253/54. With
  `LAN925X_ENABLE_DIRECT_SPI` and `LAN925X_ENABLE_DIRECT_RATES` the caller
  selects each extension separately. Optional SETCFG programs dummy
  counts for the declared clock and checks BYTE_TEST and PDI Control.
  Uncertain configuration blocks traffic until reset and a new generation.
- Added optional direct SPI profiles for the LAN9253/54 fixture cases,
  host simulator and ESP32-S3 console builds. Checked both maps against
  independent wire vectors, buffer effects and interrupted operations.
- Extended LAN9253/54 direct SPI to external EEPROM, MII, PHY services,
  wake, power and reset. Direct chip reset sends three separate keys
  and waits for recovery before revalidation.

- Enabled grouped register and stack access on LAN9253/54 direct SPI,
  including events, timers, pins and clock controls. After a lost binding,
  supported operations such as station alias writes now return `NotReady`.
  Repeat startup before using them.

- Added LAN9253/54 direct SPI User RAM access and process transfers
  through `0x2FFF` under `LAN925X_ENABLE_DIRECT_SPI`. The existing
  window calls retain their manager handoff and recovery rules.
  The controller waits for posted writes before further traffic.

- Added direct SPI startup and passive field reads for LAN9253/54 with
  external EEPROM at 10 to 12 MHz. Enable `LAN925X_ENABLE_DIRECT_SPI`
  for this path. Timing awaits physical verification.

- Added optional offline planning for LAN9253/54 direct SPI FASTREAD
  and writes, including internal wait limits and idle time before the
  next command. `LAN925X_ENABLE_DIRECT_SPI` defaults to off.

- Added optional PHY power-down, EtherCAT core clock control and stepped
  D1-D3 sleep and wake on compatibility SPI. Enable `LAN925X_ENABLE_POWER`
  explicitly. Wake requires a new startup.

- Added optional LAN9253/54 signal quality preparation, per-PHY capture
  and raw readings with separate validity indications. The option defaults
  to off. Both PHYs enter test mode and reset recovery is bench-unverified.

- Added optional `Controller::ClockControls` for six LAN9253/54 settings
  and a separate `Controller::SyncStart` for a 64-bit cyclic start on
  all three parts. Both default to off. SYNC start remains bench-unverified.

- Added optional `Controller::EepromMaintenance` for one checked word
  write or a separate reload on an assigned external EEPROM. Both
  default to off and remain bench-unverified on all three parts.
  Users of the initial snapshot should advance the generation after
  any possible reload before starting up again. A refusal now stays
  primary if release also fails. Check `releaseFailure` separately.

- Added the optional `LAN925X_ENABLE_CONFIG_AREA` codec for external
  EEPROM words 0–7, including digital I/O pin mapping. It defaults to
  off and performs no device access. Users of the initial development
  snapshot should rename `ConfigArea::interface` to `ConfigArea::pdiConfig`
  to avoid the Windows `interface` macro.

- Added `Controller::readSpan`, `writeSpan` and stepped `SpanAccess` for
  checked ESC fields and mapped process RAM. Consuming accesses require
  explicit effect bits. Failed reads must be discarded.

- Added `Controller::Diagnostics` for ordered passive observations after
  compatibility startup and `decodePdiError` for offline interpretation
  of LAN9253/54 error codes by loaded interface.

- Added `Controller::PinFunctions` for routed GPIO, RUN and ERR overrides,
  global LED disable and LAN9253/54 LED polarity. Coordinate GPO writes
  with the network and verify the actual package wiring separately.

- Added free-running counter samples and host timer reads, load, enable
  and stop. Use the existing selective IRQ clear for timer expiry.

- Added `Controller::PhyPorts`, PHY decoders and named MII interrupt
  and status operations. A port clear can affect the entire bank.
  Rebuild consumers for the appended `MiiResult` fields. The optional
  `LAN925X_ENABLE_PHY_ALTINT` recheck is off by default and unverified.
  `LAN925X_ENABLE_PHY_ID_WRITE` separately enables replacement of one
  integrated PHY identifier word. It also defaults to off.

- Added `Controller::Mii` for stepped reads, consuming reads and masked
  updates under a verified PDI claim. `ExternalPhy::medium` defaults to
  copper. Select fiber explicitly for a LAN9252 external 100BASE-FX PHY.
  Rebuild consumers for the new declaration and `OpenConditions` flags.

- Added `Controller::EepromRead` for one assigned external EEPROM window.
  Results retain status and track outstanding commands and claims.

- Added `Controller::LatchCapture` for PDI-owned edge modes, pin and pending
  status, and selective capture reads with possible event loss reporting.

- Added `Controller::SyncPulses` for routing, pulse mode, independent next
  times, selective acknowledgement and PDI-owned cycle and activation writes.
- Added `Controller::DcRead` for system time, local receive and buffer
  timestamps, system time difference and speed counter deviation.
- Added `Controller::Watchdogs` for timer settings, DL state, expiry
  counters and an explicit process watchdog status acknowledgement.
- Added `Controller::EventRegisters` and `Controller::EventPass` for AL
  mask readback, polling, explicit consumption and one bounded recheck.
  Rebuild consumers for the controller and mapping workspace layout changes.

- Added host IRQ snapshots, pin and source controls, explicit software
  IRQ edges and selective acknowledgements. Crystal clock output requires
  `LAN925X_ENABLE_IRQ_CLOCK_TEST` and an isolated pin.

- Added `Controller::BufferTransfer` for raw mailbox spans and buffered
  process images. Rebuild consumers for the new `FifoResult` field
  `handshakePossiblyConsumed`.

- Added `Controller::FifoWrite` for credit-limited compatibility bursts
  with separate host and core progress. Rebuild consumers for the shared
  stepping implementation of `FifoRead` and `FifoWrite`.

- Added stepped compatibility FIFO reads for scratch RAM, whole mapped
  images and individual spans on LAN9252, LAN9253 and LAN9254.
- Added private compatibility FIFO control and explicit
  `Controller::FifoAbort` recovery. Rebuild consumers for the controller
  layout and additional operation and phase values.
- Added offline compatibility FIFO window checks for scratch RAM and
  mapped images, including partial mailbox spans. The optional upper
  window on LAN9253/54 remains bench-unverified. The original burst
  planner stays in the lower 4 KiB.
- Added SyncManager and FMMU snapshots, explicit activation consumption,
  PDI control actions and revocable mapping tokens for compatibility SPI.
  Rebuild callers for the controller layout and new operation values.
- Added passive link snapshots, explicit AL Control consumption, station
  alias writes and paired AL Status Code and Status writes for compatibility
  SPI. Rebuild callers for the controller layout and new operation values.
  Check each word's progress before recovering an incomplete pair.
- Added stepped chip, core, digital and PHY resets and owner notifications
  for compatibility SPI. Rebuild callers for the controller layout change
  and appended operation and phase values. Advance the generation after
  chip, core or digital reset before starting up again.
- Added stepped and blocking User RAM reads, writes and masked updates
  after compatibility startup. Rebuild callers for the appended operation
  and staging identifiers. Only a matching completion confirms a write.
- Added stepped and blocking passive field reads after compatibility
  startup. Rebuild callers with the appended selector, operation and phase
  values. A passive sample that contradicts startup revokes readiness.
  A host probe that observes a byte order mismatch or READY low also
  revokes prior readiness even if a later poll matches.

- Added stepped and blocking compatibility startup on all three parts.
  Only a complete, timely match opens the controller. An observed clock
  regression before the first exchange now also revokes prior readiness.
  Rebuild with the new controller methods and appended operation codes.
- Added bounded private compatibility CSR reads and appended core read
  and CSR phase identifiers to the operation diagnostics. Existing enum
  values are unchanged.
- Added a noncopyable SPI controller with generation checks, reentry
  refusal and a final deadline check. Host identification alone leaves
  access closed. The new Busy outcomes preserve existing enum values.
  Rebuild adapters and callers together for the appended
  `AttemptResult::deadlineAfterReturn` flag.
- Added an offline startup recipe for external EEPROM and SPI `0x80`,
  including part-specific PDI names, bounded EEPROM status checks and
  independent silicon and host revision expectations.
- Added explicit LAN9252, LAN9253 and LAN9254 capability profiles and checked
  C++17 arithmetic for packed samples and buffered process RAM.
- Added a typed catalog of 122 register selectors and an application-owned
  SPI host probe with exact revision checks, READ and FASTREAD framing,
  deadline and reset handling and separate cleanup errors.
- Added offline compatibility FIFO burst sizing and guarded image tests
  through 4 KiB, including unaligned transfers across byte 256.
- Added `OperationResult` and `ProbeResult::detail` for concurrent faults,
  known byte totals and open recovery actions. Existing positional SPI
  initializers still compile. Rebuild callers and adapters together because
  `SpiTransfer` and `ProbeResult` grew. Adapters can now report
  `ClockActivity::NotStarted` on a guaranteed refusal before CS.
- Added a host example, boundary tests, CMake and component metadata.
- Added public version metadata, API documentation, a portable source list
  and offline CMake, PlatformIO and ESP-IDF measurement consumers.
- Added independent header builds, measurement handoff tests and package checks.
- Recorded controller selection, board requirements, SPI differences, source
  revisions and a staged implementation and qualification plan.
- Added rules for unattended runs with AgentCore.

### Changed

- Consolidated the 21 physical procedures into one attended campaign (89)
  after software stages 86–88. Cases 65–85 retain their requirements and
  evidence keys. In a checkout use `python tools/lan925x_hil.py --campaign-plan`.
  The new command is offline. Live campaign execution is still planned.
- Separated the planned read-only host probe from ESC configuration checks
  and defined bus ownership, transfer limits and publication on failure.
- Audited the plan and decisions against the data sheets. Scoped prompt 1 to
  the revision policy, assigned the shared result, validation declaration
  and direct timing contract to later prompts, limited compatibility CSR
  access below process RAM and recorded additional board source conflicts.
- Expanded the manufacturer and software references with annotated board,
  register, process data, interrupt, clock and ESP32-S3 guides. Added offline
  checks for documentation links, pinned GitHub sources and PDF index entries.
- Re-audited the remaining prompts for consumer firmware. Recorded synchronous
  bounded operations (L925-D15), kept external consumers read-only, required
  one owner, deadline and generation across validation, a driver-owned
  validation recipe and an additive shared result. Added read-side image
  recovery, event and clock failure tests, an SDK retirement gate, an
  Arduino-ESP32 build and explicit bench, watchdog and output-authority evidence.
- Rewrote and renumbered the driver plan from prompt 3 onward. Its 85 prompts
  cover every function the chips offer to a host, with one chip inventory, one
  shared chip model, start and check calls for long operations, address access
  and partial mailbox transfers for a slave stack, a recovery table and early
  bench captures (L925-D15 to L925-D20). Direct and multi-lane SPI, the
  parallel bus, Beckhoff SPI, EEPROM emulation, the ESC configuration area and
  signal quality are optional modules.

### Fixed

- On LAN9253/54, arming PME on the WAIT_ACK pad now returns
  `InvalidRequest` before I/O if the declared SPI configuration enables
  WAIT_ACK. Disable WAIT_ACK in the EEPROM or select a free wake route.
- Corrected guidance on the register wait table, direct SPI at a slow clock,
  reset scopes, Product ID straps, stale EEPROM command errors, AL event
  mask default, LATCH modes, clock ownership and time bases, wake flags on
  LAN9252 and the point at which a FIFO read can release a buffer.

### Removed

- Removed the separate scope review promptset.

[Unreleased]: https://github.com/janhavelka/LAN925x/tree/main
