# Who handles an EtherCAT cycle?

A sensor can use this library plus an existing stack integrated directly into
its firmware. A second general-purpose library is optional. The four
responsibilities below can coexist in one firmware build.

| Owner | Responsibility | Example |
| --- | --- | --- |
| ESC silicon | Forwards frames in hardware, maps data and protects memory, runs its distributed clock. | Inserts the most recently published input image as the frame passes. |
| LAN925x | Identifies the host interface, validates startup, resolves registers and transfers process RAM. | The read-only SPI probe checks the design revision in `ID_REV`. Startup also checks the silicon revision in Product ID. |
| Selected slave stack in firmware | Handles EtherCAT application state requests, validates enabled mappings and services configured mailboxes. | Responds to a configuration upload over CANopen over EtherCAT (CoE). |
| Application | Owns acquisition, permissions, object dictionary values, units, freshness and output policy. Supplies the board's bus and clock. | Validates a gain change, timestamps samples and marks gaps. |

## What belongs in this repository?

A public operation should make sense given the data sheet, declared board
limits, caller-owned transport, time and opaque buffers. A caller can ask
what happened, what may have changed and what can be accessed next.
Preserve that visibility even when only a diagnostic tool needs it.

| Question | Appropriate home |
| --- | --- |
| Can the caller check a register, acknowledge a specific event, move one image, read a timestamp or request a legal hardware action? | Portable driver with explicit preconditions and a bounded result |
| Can a developer inspect that result, check the timing or reproduce a fault? | Optional CLI, examples, adapters, test equipment and host or hardware cases in this repository |
| Which state should the node enter, what do the bytes mean, who may issue a command and when is a sample stale? | Selected stack and consuming application |

For example, provide a bounded mailbox buffer transfer. Exercise it with
known bytes in an isolated test. Let the stack decode the mailbox and
decide how to answer. Use the same split for AL transitions, distributed
clock control, watchdogs, reset recovery and EEPROM provisioning.

The [feature map](prompts/COVERAGE.md) links chip functions to software
work, bench cases and caller responsibilities. Check the [device limits](device-support.md)
and [verification status](verification.md) for the selected profile.
Optional functions stay off by default.

## Consumer contract

The library serves firmware such as a sensor node, field device or machine
controller with a local ESC. That firmware brings its own bus owner,
scheduler, stack and commands. The library must fit under them.

- **Short calls.** A shared bus owner may limit one SPI exchange to 64 bytes
  and one dispatch to a few milliseconds. The first known consumer uses 2 ms
  for the probe and 32 ms as its upper limit. An operation that waits for
  the chip longer has a start call and a check call.
- **Address access for a stack.** SOES and SSC read and write by core
  address and length. The library offers that form with the same checks as
  its named operations. A span that touches a consuming register must say so.
- **Mailbox spans.** SOES reads the 6-byte mailbox header, then the payload,
  then the last byte alone. It writes header and payload together, then the
  last byte. It acknowledges a sent mailbox by writing only the first byte,
  and the next mailbox starts at that byte again. See `ESC_readmbx`,
  `ESC_writembx` and `ESC_ackmbxread` in the pinned
  [SOES source](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/esc.c#L435-L489).
  A window session supports this order without closing the buffer early.
- **Uncertain results.** An adapter must be able to report that it does not
  know whether the chip saw a command. `sent == 0` does not prove that
  nothing happened.
- **Stable surface.** `HostProbe.h`, its positional structures, `ProbeStatus`
  values and the source list are in use outside this repository.

A firmware that contains only an EtherCAT master, or no ESC at all, does not
need this library.

## What changes with the product?

- For simple hardwired I/O, an appropriately configured ESC can operate in
  digital I/O mode without a host stack. No driver call reaches such a chip. The
  optional [configuration codec](config-area.md) checks its EEPROM settings.
- For an instrument, the application can integrate Beckhoff SSC or SOES through
  a local adapter. The stack uses its own object dictionary and calls the
  driver's register and process RAM operations. Choose the stack and licensing
  separately in the firmware build. No stack is bundled or linked here.
- If two products later share identical stack integration, extract just that
  proven common code. A second chip family can use its own transport against
  the same stack API. See [specific reference implementations](ecosystem.md).

## Current API

Include `<LAN925x/LAN925x.h>` and link `LAN925x::LAN925x` from CMake.
The free host probe and the [controller](#controller-lifetime) use the
supplied port. The calculation and transcript helpers perform no I/O.

- `VERSION` is the package version including any prerelease suffix.
  `VERSION_MAJOR`, `VERSION_MINOR` and `VERSION_PATCH` are numeric components.
  Identify the exact source snapshot and firmware build separately.
- `capabilities(Device)` returns a static record, or null for an unknown part.
  `Device` is a software selection. Its integer value is unrelated to ID_REV.
- `processImageBytes(channels, samplesPerChannel, bytesPerSample, overheadBytes, result)`
  checks arithmetic. A zero payload factor leaves only overhead. Failure clears
  the result.
- `ramBudget(Device, RamRequest)` counts the two single-buffered mailboxes
  and two triple-buffered cyclic blocks. Each nonempty block costs one SM.
  Include per-image padding inside each length and one-time gaps in
  `paddingBytes`. Check the status before consuming counts. A zero remaining
  count can mean exact fit or overflow of device capacity.

`UnknownDevice` and `Overflow` return no counts. `OverCapacity` reports the
required bytes and SM count. `Fits` applies only to this four-block model.
The helper cannot validate fragment placement, FMMU assignment, bus throughput
or a complete device description. See the [host example](../examples/host/budget.cpp)
and [physical placement of its four blocks](reference/process-data.md).

- [`registerInfo`](reference/register-catalog.md) takes a device, PDI, typed selector
  and optional index. Keep its path, width and effect flags with the address.
- [`hostReadBytes` and `probeHost`](host-probe.md) preflight the declaration
  and read the host signature. The caller owns all hardware state.
- [`OperationResult`](host-probe.md#concurrent-faults-and-progress) preserves
  the first failed stage, concurrent observations and cumulative wire counts
  in `ProbeResult::detail`.
- [`Controller`](../include/LAN925x/Controller.h) binds one SPI port, profile
  and startup board declaration. Its member probe checks the declaration
  and keeps ownership through a final time and generation check.
  [Compatibility startup](#compatibility-startup) and optional
  [direct startup](#direct-startup) also read the core fields.
- After startup, `controller.readField` and `Controller::FieldRead` read one
  [passive field](reference/register-catalog.md#passive-reads) by selector.
  Keep the bus exclusive across checks and inspect the operation result
  before using a sample. A successful read can report a loss of readiness.
  If the sample contradicts startup, the controller closes until startup
  succeeds again.
- [Link and AL registers](#link-and-al-registers) provide passive observations,
  a consuming request read and explicit alias and status writes.
- [SyncManagers and FMMUs](#syncmanagers-and-fmmus) expose passive
  snapshots, activation acknowledgement, PDI control and mapping tokens.
- [Process RAM windows](#process-ram-windows) check spans against a
  mapped image or a caller-declared scratch region without traffic.
- [Controller::FifoRead and Controller::FifoWrite](#compatibility-fifo-control)
  transfer a complete image, one span or scratch bytes after startup.
- [Controller::BufferTransfer](#buffer-handoff) retains a mailbox cursor
  or transfers one complete buffered image under caller control.
- [Stack access](#stack-access) accepts an ESC byte address and length
  for classified fields or a mapped buffer.
- [Host timers](#host-timers) capture a wrapping counter and control
  the general purpose timer independently of the caller's deadlines.
- [AL event service](#al-event-service) reads masks and requests, records
  explicit acknowledgements and rechecks once even without another IRQ.
- [Watchdog diagnostics](#watchdog-diagnostics) sample timer settings and
  counters separately from process status acknowledgement.
- [Passive diagnostics](#passive-diagnostics) capture identity, link,
  events and counters in order without taking a PHY management claim.
- [Clock observations](#clock-observations) return one timestamp or
  deviation with its source and reset generation.
- [Clock controls](#clock-controls) separate optional LAN9253/54 adjustments
  from the independent SYNC start option on all parts.
- [SYNC pulses](#sync-pulses) expose next times, routing, individual
  acknowledgements and PDI-owned writes.
- [User RAM](#user-ram) has named read and write calls after startup.
  A partial mask preserves the other bits of an assigned RAM value.
- [`StartupRecipe`](#offline-startup-recipe) checks one ordered transcript
  for the declared SPI profile. `pdiName` also decodes modes the
  recipe refuses.
- [`planFifoBurst`](spi.md#indirect-access-on-0x80) computes a single legal
  payload slice for given credits and frame capacity. It never advances an
  engine, checks live status or grants access.
- [`planDirect`](spi.md#direct-timing) checks command size, internal waits
  and required idle time for one LAN9253/54 direct SPI core or RAM frame.
  Enable `LAN925X_ENABLE_DIRECT_SPI` to use the offline planner.

## Offline startup recipe

For SPI with external EEPROM, [StartupRecipe.h](../include/LAN925x/StartupRecipe.h)
accepts `0x80`, [direct `0x82`](#direct-startup) and [Beckhoff `0x05`](#beckhoff-spi)
profiles. Direct startup checks the [selected timing](#direct-rate-options)
for the first core read. The [host probe](host-probe.md)
checks the part and the exact design revision in `SpiProfile::revision`.
The recipe checks the separate Product ID silicon revision. Obtain both
expectations independently of the replies. These synthetic LAN9253 values
illustrate a two-port board with one EEPROM address byte, event output
enabled and WAIT_ACK disabled.

```cpp
using namespace lan925x;
SpiProfile spi{Device::Lan9253, SpiPdi::Compatibility, 0x1234,
               3, 40'000'000, 40'000'000, true};
StartupBoard board{0x5678, 0, 1, 4};
StartupRecipe recipe(spi, board, 3);
auto status = recipe.observe(RegisterPath::EscCsr, 0x0140, 1, 0x80);
// Pending. The next observation must be ESC Configuration.
auto required = recipe.next();
```

Declare all four values on LAN9253/54. Omit the fourth on LAN9252, which
also reserves chip mode `01`. Use the actual chip mode pin levels. The
[board guide](hardware.md#port-and-strap-review) explains their second
function on two-port designs. A missing value differs from an explicit zero.

Feed one complete field from the [ordered read list](reference/registers.md#offline-read-order)
per call. Take its path, offset, width and little-endian value from the
observation. `next()` describes the expected field and returns empty on
failure or completion. Check `result().status` for `Matched` only after
the entire transcript. Missing fields leave the recipe pending or cause an
order error. An extra observation after a match invalidates it. For a
mismatch inspect `field`, `value` and the available diagnostics.

The recipe performs zero exchanges and cannot open a controller. Use only
observations from one uninterrupted configuration and reset generation.
Discard the transcript on a reload, reset, uncertain transfer or loss of
ownership. A matching transcript cannot distinguish two images with identical
checked fields. Verify the actual image separately.

## Controller lifetime

Construct `Controller controller(port, spi, board)` with the declarations
above. Construction copies all three values and calls neither callback.
Keep the controller at a fixed address. It cannot be copied or moved.
Keep the borrowed context, both callbacks and the clock and generation
sources valid through the last call. Finish all calls before destroying
the binding or changing its physical settings.

The bus owner serializes the whole operation, including discovery, every
validation step and result delivery. Use one controller per physical chip.
Never interleave another access through a separate binding or the free
probe. Two chips may have the same generation. There is no global lock.
Reentering the same controller's probe returns `Busy` without callbacks.
This guard does not synchronize threads. An ISR signals the owner.

Call `controller.probeHost(deadlineUs, pollsPerPhase)` for the
[read-only host check](host-probe.md) with the external EEPROM and
four-wire SPI declaration. The member probe requires a supported startup
profile. The free probe supports all five Microchip SPI profiles and
both optional Beckhoff SPI profiles. Both calls allow at most twice the
poll limit plus one exchange on Microchip SPI or plus two on Beckhoff SPI.
For N exchanges the member probe normally samples time and generation
2N + 2 times, once at entry, around each exchange and before publication.
An admission failure can add a sample before an unstarted frame.
Discovery after revocation takes one extra generation sample before CS.
Remembered SETCFG state adds one sample to select the framing.
After a failed direct write that may have reached the chip, restore CS
first. The member probe and startup take one initial clock sample and
up to 64 more for the
[write wait](#direct-ram-transfers). A failed wait sends no command.
Check `detail.attempt` for reset, clock and deadline observations even
when `detail.attempts` is zero.
Invalid declarations and reentry require no samples.

On a ready controller, a host probe that has to poll BYTE_TEST or
HW_CFG again loses the earlier startup validation. Even if the probe
eventually returns `HostMatched`, field access stays closed until a full
startup succeeds. A match on the first attempt at each register preserves
readiness. The caller still reports resets and reloads through the generation.

| `state()` | Meaning |
| --- | --- |
| `Closed` | Initial or invalidated. A host match alone leaves it closed. |
| `Validating` | Busy with an exclusive operation, including a pending field read. No competing operation may start. |
| `Ready` | One uninterrupted [startup](#compatibility-startup) passed the final time and generation check. |
| `Uncertain` | A failure followed possible clocks or bus release failed. Discard staged data and inspect all open conditions. |

`state()` is diagnostic. When ready it samples the port once without CS
and closes on a generation change or clock regression. A confirmed
refusal before the first CS preserves readiness if the generation is
unchanged, time remains monotonic and the bus was released. A later refusal cannot erase earlier
possible effects. If `detail.open.busNotReleased` is set, stop traffic
to **every** chip on that bus until the owner restores CS and exclusive
ownership. No controller can enforce this for another device.

Call `invalidate()` between calls to close without traffic. It refuses
reentry and cannot clear physical obligations. The caller advances the
32-bit generation on every reset, reload or loss of ownership, including
one observed during a callback. For a driver-initiated chip, core or
digital reset, close before issuing the command and advance the generation
after the reset check ends. See [resets](#resets).
Discard old results before reusing a generation. If the count could wrap
back to a still-referenced value, quiesce the bus, invalidate every affected
binding and discard outstanding work first. Equality cannot detect a full
wrap. Neither a saved probe nor an offline recipe can reopen access.

## Multi-lane SPI

Enable `LAN925X_ENABLE_MULTI_LANE` for the library and client. With
external EEPROM, use Microchip compatibility SPI (`0x80`) on all three
parts or [direct SPI](#direct-startup) (`0x82`) on LAN9253/54 with
`LAN925X_ENABLE_DIRECT_SPI`. The default `SpiPort` and free probe remain
four-wire interfaces. See the [phase table](spi.md#multi-lane-instructions).

```cpp
// port is a LanePort. Leave spi.lanes at Serial for construction.
lan925x::Controller controller(port, lan925x::LaneFormat::QuadIo, spi, board);
auto startup = controller.startup(deadlineUs, {4, 4, 4});
if (startup.detail.code == lan925x::OperationCode::Success) {
    auto entry = controller.setSqi(true, deadlineUs);
    if (entry.code != lan925x::OperationCode::Success) {
        // Stop here and resolve entry.open before recovery.
    }
}
```

Choose `DualData`, `DualIo`, `QuadData` or `QuadIo` before startup.
Begin with a known SPI reset state. Supply the actual SCK frequency,
the board limit for **every** selected phase, the number of routed
bidirectional SIO lines (two or four) and guaranteed CS inactive time
in nanoseconds. In mode 0 or 3 the lane port must assert CS at least
5 ns before the first SCK transition and keep it asserted at least
5 ns after the last transition. See the [timing calculation](spi.md#multi-lane-instructions).
Check the multiplexed pads, pulls, turnaround and EEPROM route
independently. A quad format or SQI needs all
four data lines. To size transfers offline, set `spi.lanes` on a separate
profile copy for `hostReadBytes`, `planFifoBurst`, `planDirect` or
`planDirectConfig`. Use the intended active format, including `Sqi` for
commands after EQIO.

The controller copies the [port](../include/LAN925x/HostProbe.h).
One exchange borrows the phase description and both arrays until
synchronous retirement. Use one CS and the supplied absolute deadline
including release. Return one TX and one initialized RX slot for each
completed wire byte, including framing and dummy slots. Zero unused RX
slots. On LAN9253/54 preserve SIO1 samples during serial address and
initial dummy phases if enabled by PDI Configuration. These early
observations are absent on parallel addresses. Reject an unsupported
phase or sampling arrangement before CS. Keep the existing rules for
native errors, cleanup and uncertain progress. The deadline calculator
conservatively charges eight clocks per byte even on wider phases.
The existing operation bounds still apply.

For `0x82` start with 10 MHz to cover all five formats at reset counts.
See [lane timing](spi.md#multi-lane-instructions) before increasing SCK.
EQIO checks the new first-fetch interval before CS. The data phase
includes any leading read pads and all gaps between bytes or DWORDs.
The port shifts those slots at data width. Leave the bus released
through every read gap. Keep driving zeros through write gaps.

With [direct rate options](#direct-rate-options), SETCFG programs both
the selected SPI pair and SQI at startup. Mode changes retain these
counts. For Pause or WaitAck supply `DirectPort::beginLanes` in place
of `begin`. It receives the whole frame and both arrays on the lane
port context. Use that same context for shift, level and end. Keep
the description and buffers borrowed only through end. Apply the
[held-CS contract](#held-cs-transfers) including retirement on failure.

`setSqi(true, deadlineUs)` sends EQIO once on a ready SPI binding.
`setSqi(false, deadlineUs)` sends RSTQIO once at the known command
width and selects the original SPI format. Neither call polls, retries
or establishes readiness. A proven refusal before CS leaves the mode
unchanged. A possible command without timely completion leaves
`writePossiblyCommitted` open and blocks even discovery. Follow
[recovery](#recovery). Never guess the command width from a reply.

Keep the same controller through the generation. Invalidation alone
retains a known SQI mode. Discovery takes one additional observation
to select the width and check revocation together. Chip and digital
reset recovery polls use the original SPI format. A core-only reset
retains host framing during the polls. Before advancing a generation
in SQI for a core-only reset, EEPROM reload or loss of bus ownership,
establish SPI defaults by an independent reset. Every new generation
starts in SPI and requires startup.

## Parallel bus cycles

With `LAN925X_ENABLE_PARALLEL_BUS`, [ParallelBus.h](../include/LAN925x/ParallelBus.h)
declares the synchronous port and plans pin cycles offline. Declare the part,
sampled CHIP_MODE, PDI, bus width, addressing method, strobe wiring, signal
levels, ALE qualification, byte order and WAIT_ACK behavior. The caller
establishes that these match the board and loaded EEPROM configuration.

`planParallel` returns the address phases, data lane and strobe levels,
nanosecond timing and the unit that completes each system DWORD. For indexed
cycles it also describes any required index writes. Set the declared order
in HBI_CFG before using an indexed pair or the FIFO bypass. Polling permits
a single read of BYTE_TEST, HW_CFG, PMT_CTRL or RESET_CTL. An indexed
startup can first read index 0, then program the pointer to BYTE_TEST.
The host must observe a completed read after initialization or return to D0
before planning writes. Clear the history on either transition. A read
that straddles the return to D0 does not qualify.

Only after every cycle completes successfully, copy the plan's
`postedWritePending` into `ParallelHistory` and the last cycle's
`timing.recoveryNs` into `priorRecoveryNs`. Supply the measured inactive
time as `idleNs`.
Within a plan allow each cycle's recovery before starting the next one.
The minimum is 13 ns. After a multiplexed direct write below `0x1000`,
allow 160 ns for the core register restriction in AN3764 Table 7 note 1.
Register-specific [back-to-back waits](spi.md#pin-and-register-timing)
remain separate from pin recovery.

On LAN9253/54 the two WAIT_ACK bits in `0x0150` select disabled
(`00`, fixed timing), active-low open drain (`01`) or active-high
push-pull (`10`). The pin tables on p. 22 rule out using `00` for the
active-low push-pull examples in the timing figures. The compatible modes
use fixed timing even with the pin enabled. Direct mode accounts for a
possible pending write after each posted strobe, including each index
write. With a handshake, honor both the minimum strobe width and the
ACK-to-data interval. Allow the pin to turn off after CS goes inactive.

The four port callbacks accept one absolute deadline in monotonic
microseconds. Each of at most eight cycles has one address callback, one
read or write and one release. The adapter applies the nanosecond timing,
ends the strobe and reports progress and unresolved effects through
`OperationResult`.
The planner never invokes these callbacks or advances caller state.
Treat an uncertain unit or interrupted DWORD as an unknown HBI counter
and close the current access before recovery. The chip counts strobes,
including repeated addresses. A second attempt cannot establish what the
first one did.

## Compatible parallel controller

Compatible parallel HBI supports 0x88–0x8D on all three parts and
0x8E–0x8F on LAN9254. Keep a `ParallelBinding` with the port and declared
profile for the lifetime of its controller. Construct the controller with that
binding, the exact design revision and the external EEPROM strap
expectations. Leave `StartupBoard::spiConfiguration` empty. The parallel
declaration supplies the expected HBI fields at 0150h and 0152h.
`probeHost` reads BYTE_TEST, HW_CFG and ID_REV in the same order as
compatibility SPI. Indexed mode reads the reset value of index 0 and
checks the configured byte order before writing the address pointer in
pair 1. The probe leaves the mapped registers read-only. Startup
validates the loaded PDI and straps through the shared CSR recipe.
The 0150h span checks the HBI strobes on all three parts, including
LAN9252. For 0152h only 53 and 54 specify HBI settings. The SPI GPIO
operations are unavailable on HBI.

The port observes time and generation, and supplies a whole-cycle upper
bound in microseconds. The bound includes latch, one data strobe, release
and recovery. Each callback receives the original absolute deadline.
The FIFO planner retains the shared edge padding. Mux modes select FIFO, indexed
modes use 18h–1Bh, and separate modes use the mapped FIFO registers.
On the dual-phase mux bus ALEHI is strobed once per FIFO burst and
ALELO is strobed for every byte or word. A 16-DWORD burst takes at
most 64 cycles.

The exchange counts in the shared operations refer to mapped accesses.
[Startup](#compatibility-startup) reads both configuration fields on all
three parts, so F is 12 in its bound for compatible HBI.
For a mapped DWORD with U native units (4 or 2), allow U cycles on the
multiplexed and separate buses or 2U on the indexed bus. Indexed
BYTE_TEST polling adds U/2 + 1 reads of the local registers per poll.
Indexed [sleep entry](#power-states) adds U pointer writes. Allow three
port callbacks per cycle, including cleanup, plus up to four time and
generation samples per cycle. Poll plans that could overflow the
callback count are refused before the first cycle.

Missing or uncertain strobes can leave the chip's transfer counter
unknown. Even an unrelated system DWORD could then commit at the wrong
edge. Stop the binding and apply the [recovery rule](#recovery) before
running startup again. A generation change already observed during the
failed cycle cannot establish a subsequent reset. The same CSR, FIFO,
mapping, event, clock and reset operations run over compatible SPI and HBI.

## Direct parallel controller

The same default-off `LAN925X_ENABLE_PARALLEL_BUS` option enables
0x90–0x95 on LAN9253 and LAN9254 and 0x96–0x97 on LAN9254.
Use the same binding and startup declarations as compatible HBI.
The core and the 8 KiB process RAM use native addresses. System
registers start at 3050h and use complete DWORD cycles. Indexed
access keeps pair 0 for discovery and uses pair 1 for the mapped data.

On a 16-bit bus a native cycle can transfer an aligned word or a byte.
In indexed mode bits 0 and 16 of the index control the low and high
byte lanes. On the other buses the physical BE pins control the lanes.
The cycle plan accounts for byte order. Declare open BE pins when
reusing a compatible board. That binding admits aligned words and
refuses byte requests. Startup samples adjacent passive fields in
aligned words where needed. A grouped operation that needs a byte
field is refused before its first transfer, even if it would first
read a system DWORD or an aligned word. This includes manager and
FMMU snapshots, the watchdog counters and the EEPROM and MI claims.

Startup uses fixed waits until it verifies the loaded PDI, electrical
configuration and extended timing at 0140h, 0150h and 0152h. For host
limit H and EEPROM limit E it takes at most `2H + 1 + 12 + 2E` register
reads. Also use fixed timing for chip, digital and core reset recovery
and for the ignored wake write and return to D0. Allow 9 ns after CS goes
inactive for a potentially driven WAIT_ACK output to turn off. After
startup, the declared WAIT_ACK drive, polarity and removal delay
select the sampling rule. A handshaked read or non-posted write
requires observing WAIT and then ACK within the cycle deadline.
The fixed bound for a 16-bit read is 320 ns, or 580 ns after a posted
write. With delayed read ACK allow another 20 ns. The corresponding
8-bit bounds are 240 ns and 440 ns. A non-posted write drives data
before the strobe and waits for its own internal write. A pending
posted write is carried between operations, including indexed
pointer writes. For a mapped write tail, release observes the full
posted completion bound before the controller reports success.

Direct RAM uses the [same window session](#direct-ram-transfers)
as direct SPI. A start or check call moves at most one native RAM
unit and reserves the remaining span under the original deadline.
A native unit takes one bus cycle or, on indexed HBI, one cycle plus
the native index writes for a DWORD. Each cycle has at most three
port callbacks. A possibly strobed unit with an interrupted reply
can affect the addressed byte or word. The binding is quarantined
using the same [external reset rule](#recovery) as compatible HBI.
The [ESP32-S3 example](../examples/esp_idf_bringup/README.md#optional-parallel-probe)
provides a GPIO port for dual-ALE modes, with fixed timing and optional
WAIT_ACK. Single-ALE, indexed and separate-address controllers still need
a caller-supplied port. Physical timing is assigned to [case 81](prompts/94_case-81-parallel-capture.md).

## Beckhoff SPI

Enable `LAN925X_ENABLE_BECKHOFF_SPI` for `SpiPdi::Beckhoff` on LAN9253
and LAN9254. The caller declares the actual SPI mode and clock in
`SpiProfile`, the mode, data sample setting, CS polarity and guaranteed
inactive interval in `SpiPort::beckhoff`, and the expected 0150h bits
in `StartupBoard::spiConfiguration`. A profile and port mismatch is
refused before CS. Discovery reads PDI Control through one Beckhoff
read before touching the upper system window. Nonblocking startup yields
after this read without spending a BYTE_TEST poll. Startup checks the
loaded mode, sample mode and CS polarity against the declarations.

For example, on a board whose EEPROM declares SPI mode 1, early data-out
sampling and active-high CS, set `SpiProfile::mode` to `1`, set
`SpiPort::beckhoff` to `BeckhoffPortSettings{1, false, true, inactiveNs}`,
and set `StartupBoard::spiConfiguration` to `0x11`. Bits 1:0 encode the
mode, bit 4 selects active-high CS and bit 5 selects late sampling. Get the
loaded values and pin routing from the board design and EEPROM image.
Configure the actual peripheral first. The port owns CS polarity and
the inactive interval, including after a failed transfer.

System DWORDs use `3050h` and above, and core and process RAM operations
share the direct-map window rules. Reads clock the `FF` wait byte and
send `FF` only on the final data byte. A RAM command ends before the
next address extension boundary, caps payload at 127 bytes and fits
the port's capacity. A RAM step moves one command under the original
deadline. Partial or lost replies follow the existing [recovery rules](#recovery).

The address-phase AL event bytes are earlier observations through
`beckhoffEvents` in the probe, startup, field, IRQ snapshot and RAM results. A
two-byte address supplies two bytes and an extended address supplies
three. Read the diagnostics snapshot for 030Eh and the PDI error
counter. Ordinary SPI sampling does not expose the level before SCK.

The driver uses an assumed 20 MHz ceiling and requires at least
240 ns inactive CS on all retired frames, including a failed frame.
Deadline admission conservatively charges the declared interval per
wire byte, including future frames. Both the
protocol and the timing assumptions need the ET1100 source comparison
and the [case 82 measurements](prompts/94_case-82-beckhoff-capture.md).

## Compatibility startup

For four-wire SPI `0x80` with external EEPROM, use the declarations above
and supply three nonzero poll limits. The controller must outlive the
work space. Keep the same bus owner across all calls including the gaps.
The caller can schedule each check in a later slot.

```cpp
lan925x::StartupLimits limits{8, 4, 3};
lan925x::Controller::Startup operation(controller);
auto result = operation.start(deadlineUs, limits);
while (result.detail.code == lan925x::OperationCode::Pending) {
    result = operation.check();
}
```

The blocking equivalent is `controller.startup(deadlineUs, limits)`.
Start attempts one BYTE_TEST read at most. A check takes one host read
or one [core step](#private-core-reads), at most two exchanges. The
absolute deadline includes time between calls. Admission reserves
the minimum wire time still needed for a match at the declared clock.
Each extra poll consumes more time even when the clock stops.

For host limit H, EEPROM pair limit E and per-command limit C, the
maximum exchange count is `2H + 1 + (F + 2E) * (C + 3)`. On SPI F is 10 on
LAN9252 and 11 on LAN9253/54. A 32-bit cumulative byte count that
cannot accommodate the minimum remaining frames ends with `Deadline`
before the next CS. Choose limits for the actual board and scheduler.

Only `detail.code == Success` confirms readiness at return. Host failures
report the physical phase and any valid `hostValue`. For a failed indirect
transfer inspect `target`, `lastCommand` and the [open conditions](#private-core-reads).
The only writes are read commands to system `0304` after the ID match.
Destroying pending work leaves access uncertain. Retain the last result
and resolve its obligations before reuse.

`validation` describes the [recipe observations](#offline-startup-recipe).
A configuration mismatch preserves the raw word in `validation.value`
and its comparison in `validation.field`. A failed DL check can therefore
name DL while `target` names the following EEPROM read. Both status words
remain available. EEPROM poll exhaustion reports `NotReady` with
`BusyLimit`. Even a matching transcript is diagnostic if the final
deadline or generation check fails. Startup grants no application state,
image identity or permission to drive outputs.

## Direct startup

Enable `LAN925X_ENABLE_DIRECT_SPI` consistently in the library and client.
On LAN9253/54 use the same `Startup`, `startup` and `readField` calls with
`SpiPdi::Direct`, mode 0 or 3, external EEPROM and 10 to 12 MHz actual SCK.
Declare both revisions, chip mode, address size and `spiConfiguration`.
The caller guarantees reset dummy counts and no pending write at the
start of a generation. For the static profile allow at
least nine bytes per exchange. Keep all three poll limits positive.
The CSR limit is unused on this map.

`CompatibilityResult` also carries `Operation::DirectStartup`. Inspect
`validation.directStatus` for profile admission. `UnsupportedWait` rejects
`SpiProfile::directWait` other than `DirectWait::Continuous` unless the
[segmented port](#held-cs-transfers) is also declared.
`InsufficientClocks` means the first core fetch cannot meet its internal
wait. `OutsideStaticProfile` rejects rates outside the supported band even
when that wait fits. `Ready` here describes the plan alone. Only a
successful startup opens the binding.

With the static profile the three upper-window system reads precede the
[ordered fields](reference/registers.md#offline-read-order). Each core
step uses one [FASTREAD](spi.md#direct-access-on-0x82) with
`RegisterPath::EscDirect` and `OperationPhase::DirectRead`.
`lastCommand` stays empty. At most `2H + 1 + 11 + 2E` exchanges run
for host limit H and EEPROM pair limit E. One successful pass without
polling takes 16 exchanges and 113 bytes each way. Each extra host poll
adds seven bytes and each extra DL/EEPROM pair adds 16. Admission reserves
all remaining mandatory frames under the same deadline and generation.

After the loaded `0150` matches with bit 2 set, subsequent successful
reads can supply `earlyAlEvents` during address and `earlyStatus` during
the first dummy. Static system READ has no dummy. Each startup step
reports only its own samples. These [interrupt observations](#host-interrupts)
precede the payload and cannot validate it. A timely transfer alone
cannot detect a wrong bit that happens to pass all comparisons.

Once ready, each [passive field](reference/register-catalog.md#passive-reads)
takes one exchange. A failed transfer publishes no field. Resolve
`busNotReleased` across the bus before further traffic. After uncertainty,
restore known framing and repeat startup. There is no indirect command to
reconcile. [User RAM](#user-ram) and [direct RAM transfers](#direct-ram-transfers)
also use this profile.
Timing is preliminary pending [bench 78](prompts/94_case-78-direct-capture.md).

### Grouped direct operations

On a ready LAN9253/54 with the [direct profile](#direct-startup), use
the same calls for link and AL, mapping, stack spans, events, watchdogs,
diagnostics, GPIO, LEDs, DC, SYNC and LATCH. Optional clock writes still
require their build options and ownership declarations. IRQ and timer
operations use the upper system register map. Keep an interrupt pending
until its [source owner](reference/events-and-clocks.md#who-acknowledges-each-al-event)
has serviced it. A snapshot grants no permission to clear it.

Supply a nonzero poll limit for either PDI. The CSR bounds below apply
to compatibility SPI. Direct mode uses one exchange per core access
(including each half of a 64-bit field) or host word, without a CSR poll.
For example, a manager snapshot takes four exchanges. Group admission
allows nine wire bytes per later core read, seven per later core write,
and two ticks per posted write at reset counts. With SETCFG, admission
includes the [selected gaps](spi.md#direct-timing). No direct command returns a CSR
`lastCommand`. Core diagnostics at `0300` and above remain core addresses.

A short direct read can already have acknowledged its target. A partial
write can commit on CS rise. Check possible effects and the
[recovery rules](#recovery) before any further operation. On direct SPI
the low three bits of `030E` report command during write (bit 2),
data unavailable at readout (bit 1) and write overrun (bit 0).
A later error replaces the code. Consult the counter as well.

The same rules apply to external EEPROM access, MII, PHY management,
wake, power and reset. Enable each optional service separately. Direct
mode still checks claims, command status, restoration and release. In
the service bounds below substitute one exchange for each factor
`(3 + C)` on direct SPI. Supply C >= 1 in either mode. Admission keeps
the conservative compatibility limits on counter size. An EEPROM read
with two status polls takes 24 direct frames. With two MI polls per
command, a basic PHY read takes 41 and a masked update takes 54.
Wire time and posted write waits accumulate across nested claims.
The [fixture console](../examples/common/README.md) selects the case
limits from the declared PDI. The 82h profile requires an enabled build,
LAN9253 or LAN9254 and a port that holds a nine-byte FASTREAD.

## Private core reads

The [controller session](../src/ControllerSession.h) owns one core field
from submission through the last time and generation check. During
validation only the recipe's next field can start. A successful transfer
feeds the recipe once. Check its verdict separately. Outside validation,
a named operation must first establish access rights on a ready controller.
The private test can simulate readiness. There is no public raw access.

For [compatibility SPI](reference/registers.md#indirect-core-registers)
`startCore` checks idle once and writes CMD once. Each `checkCore` reads
CMD once. Every poll must match the requested direction, width and address,
including while BUSY is set. Ignore reserved bits. A mismatch ends the
operation with `Invalidated` and `csrCommandOutstanding`. Only a matching
sample with BUSY clear permits a DATA read. With a nonzero poll limit N,
a field takes at most N + 3 exchanges. Each call uses at most two
exchanges. Keep the same session and absolute deadline across `Pending`.
The wire budget includes the minimum remaining frames, even if time stops.
Counts include earlier discovery and fields in the same session.

A busy engine at entry returns `Busy` with `csrCommandOutstanding`.
Exhausted polls return `NotReady` with the same flag. A missing or
inconsistent completion leaves the command unresolved. Even a read can
acknowledge an event before the host retrieves DATA. Keep the core reply
for recovery. An ambiguous CMD write also sets `writePossiblyCommitted`.
Once the host confirms completion, a failed DATA read discards the value
and closes access without reopening the command. Do not retry. Resolve
the engine or reset before reuse. An abandoned pending session leaves the
controller uncertain. The bus owner must still handle a failed CS release
across the whole bus.

## Link and AL registers

After SPI startup use one absolute deadline and a nonzero
poll limit N per command. The blocking and stepped forms below take
the same arguments. Construct `Controller::AlDl work(controller)` for
the stepped form. Keep exclusive ownership and call `work.check()`
while pending. Each start or check uses at most three exchanges.

| Controller call | Work space call | Maximum exchanges |
| --- | --- | --- |
| `readLink(deadlineUs, N)` | `startLink` | `5 * (N + 3)` |
| `consumeAlControl(deadlineUs, N)` | `startConsume` | `N + 3` |
| `writeStationAlias(alias, deadlineUs, N)` | `startAlias` | `N + 3` |
| `writeAlStatus(status, code, deadlineUs, N)` | `startStatus` | `3 * (N + 3)` |

On success `readLink` returns `link` with Port Descriptor, station
address, station alias, DL Control and DL Status sampled in that order.
The network may change fields between reads. DL Control bit 24 enables
alias addressing. The host can replace the 16-bit alias but cannot
enable it or set the station address. Coordinate changes with the peer.
The EEPROM alias loads on the first load after power-on.

The descriptor must agree with the verified chip mode (`1F` for two
ports, `3F` for three). A mismatch or a clear PDI operational bit
discards the snapshot and requires new startup. A standalone
`readField` of either register keeps the diagnostic sample and also
closes access on a contradiction. The
[masked registers](reference/register-catalog.md#passive-reads) keep
their documented bits. In `physicalLink`, `loopClosed` and
`communication`, bit n represents configured ESC port n. Unconfigured
ports report zero. Check the [board routing](hardware.md#port-and-strap-review)
before relating port numbers to connectors.

`consumeAlControl` reads `0x0120` and returns the raw word in
`control` on success. A [stack read](#stack-access) requires
`spanEffect::alControl`. A single aligned read retrieves both bytes.
With Device Emulation off, reading either byte releases the mailbox and
acknowledges AL event bit 0. An 8-bit direct host bus therefore reads
the low byte alone and reports the reserved bits 15:8 as zero. A second
cycle could release the next request unseen. Another request can arrive before DATA
reaches the caller. Recheck `AlEventRequest` separately. A successful
read alone cannot establish that a request was pending. No reply or
state change follows automatically.

With Device Emulation on, AL Status mirrors AL Control and the chip
generates no AL Control event. The read and alias calls still work.
`writeAlStatus` refuses both writes if startup saw emulation. Otherwise
it first checks live ESC Configuration `0x0141[0]`, since startup can
sample it before EEPROM loading finishes. Exclude reloads throughout.
Report a reset or reload through the generation and start up again.
Device Emulation is independent of EEPROM emulation.

Supply a documented state encoding (1, 2, 3, 4 or 8), optional error
bit 4 and any 16-bit code. The stack chooses both values. The data
sheets specify no order. Following existing stack practice, write
Code at `0x0134` first, then Status at `0x0130`. Both are whole words.
The peer can observe a partial update. A valid status change disables
RUN LED override. Read back either word separately with `readField`.

Keep the last `AlDlResult`, including on abandonment. `target` and
`lastCommand` refer to the current field. `controlRead`, `aliasWrite`,
`codeWrite` and `statusWrite` distinguish no launch, possible execution
and confirmed CSR completion. A failed DATA read can leave a completed
consume with no usable request. Failed DATA staging alone cannot write
the target. A completed code with unfinished status retains
`writePossiblyCommitted` even between steps. See [recovery](#recovery).

## SyncManagers and FMMUs

After SPI startup use one absolute deadline and a nonzero
poll limit N per command. For stepped operation, construct
`Controller::Mappings work(controller)`, start with the same arguments
and call `work.check()` while pending. Keep the port exclusive. Each start or check uses at most
three exchanges. Indices start at zero and follow the
[part limits](reference/process-data.md#cross-check-the-silicon).

| Controller call | Work space call | Maximum exchanges |
| --- | --- | --- |
| `readManager(index, deadlineUs, N)` | `startManager` | `4 * (N + 3)` |
| `consumeActivation(index, deadlineUs, N)` | `startActivation` | `N + 3` |
| `controlManager(index, action, deadlineUs, N)` | `startControl` | `2 * (N + 3)` |
| `readFmmu(index, deadlineUs, N)` | `startFmmu` | `8 * (N + 3)` |

Only success publishes a snapshot. Fields are sampled in sequence.
The network can change configuration between any two observations.
`manager` covers +0 through +5. Its span has the PDI direction, mode,
first address and single length. Inspect the masked control and status
bytes and their decoded flags. `lastBuffer` is present for buffered
mode once written, with values 0 through 2. `mailboxFull` is present
only for mailbox mode. Reserved encodings stay diagnostic. Enable and
Repeat Request are unknown in this snapshot.

Use `consumeActivation` for one +6 byte or the [event pass](#al-event-service)
for a sweep. Hand `activation->raw` and the decoded
enable and repeat levels to the stack. The read acknowledges this
manager. AL Event bit 4 can stay set until all changed managers have
been read or become set again before DATA arrives. Recheck pending
events separately. `activationRead` reports progress of the read even
when the reply is lost. It cannot say which changes were pending.

`controlManager` reads and writes +7 alone. Choose `SmAction::Deactivate`
to request deactivation and lock the region, or `Reactivate` to clear
that request. The network owns enable. After handling a repeat, choose
`AcknowledgeLow` or `AcknowledgeHigh` to match the captured request
level. Each write preserves the other defined bit and clears reserved
bits. Exclude other PDI writers and verify a settled state before
requesting another change. `pdiWrite` reports CSR progress. Check the
actual state separately with
`readField(EscRegister::SmPdiControl, deadlineUs, N, index)`.
See [recovery](#recovery).

`fmmu` reports the two starts, logical byte length, bit offsets, both
ECAT access directions and enable. The optional `bits` gives inclusive
absolute bit numbers, with bit zero the LSB. A one-byte range may
cover just one bit. A lower stop bit than start bit works only across
multiple bytes. Empty, reversed, logically wrapping or physically
out-of-range entries have no `bits`. Check enable and direction even
for a valid range. Physical mappings can include registers. A range
says nothing about field rights or [FIFO reach](reference/registers.md#process-ram-limits).

### Mapping lifetime

After the stack checks a stable configuration, including activation,
overlap and AL state, pass its `ManagerSpan` to `controller.bindMapping`.
A valid declaration starts in process RAM, has at least two bytes and
fits the device with all three buffered copies or one mailbox copy.
A length of one can trigger the watchdog alone. The returned optional
`MappingToken` contains the span, controller identity, reset generation
and mapping epoch. It describes one image and grants no traffic.

Use `controller.mappingValid(token, expectedSpan)` before relying on
that binding. Creating or checking a token takes at most one time
and generation observation and zero chip selects. Call
`controller.revokeMappings()` on an activation change, remap, AL
transition or reset. This invalidates every copy for this controller,
including when a mapping changes back. Successful startup also revokes
old tokens. A revocation during the observation fails the call.
Discard tokens before destroying the controller or reusing an epoch.
The driver cannot detect an unreported remap. A snapshot alone cannot
validate or refresh a binding.

## Process RAM windows

After [startup](#compatibility-startup), use `ImageWindow` with a
[mapping token](#mapping-lifetime) and the expected manager index,
direction, mode, base and single length. For example, suppose the stack
has checked a 128-byte outgoing mailbox at `0x1080`. This plans its
first-byte acknowledgement followed by the next complete write.

```cpp
using namespace lan925x;
bool planMailbox(Controller& controller, const std::uint8_t (&bytes)[128]) {
    ManagerSpan image{1, SmDirection::PdiWrite, SmMode::Mailbox, 0x1080, 128};
    auto token = controller.bindMapping(image);
    if (!token) return false;
    ImageWindow window{*token, image};
    auto ack = controller.planSpan(window, {0x1080, 1, {nullptr, bytes, 1}});
    if (!ack) return false;
    auto next = controller.planImage(*ack, {nullptr, bytes, 128});
    return next && next->closed() == CoreEffect::Completed;
}
```

Supply a source for a PDI write or a writable destination for a PDI read
and the available byte count for this span. The planner retains no storage pointers.
On compatibility SPI it checks the image and span against the FIFO range,
then verifies the mapping, storage and space for at least one complete
DWORD with its header. A buffered reservation holds three copies. Only
the first window is addressable as an image.

Use the returned value for the next step. An empty result rejects the
span. The first span must start at the configured base. Later spans
can skip bytes but cannot overlap or go backwards. Touching the last
byte closes the session. Starting again at the base opens a fresh
session even after only the first byte. `planImage` covers the entire
window in one span. The [mailbox examples](../tests/test_image_window.cpp)
also exercise a header, payload and final byte separated by a gap.

The optional last argument projects a `CoreEffect`. With `Completed`
(default), `opened()` and `closed()` record the first and last byte
accesses in the session. `None` leaves the previous session unchanged.
`Possible` marks any affected boundary as possible and sets
`uncertain()`, which blocks further spans. These are hypothetical
outcomes. Never use a saved projection to recover a hardware transfer.

For unassigned process RAM, `controller.planScratch(window, span)`
checks a `ScratchWindow` and an independent `RamSpan`. A one-byte
region is legal. The caller must exclude every manager reservation,
including backing copies, and recheck placement after any remap.
Each controller planning call takes at most one time and generation
sample and zero exchanges. Revocation during that sample fails the call.

On compatibility SPI all three parts default to `0x1000–0x1FFF`. On LAN9253/54 only, build
with `LAN925X_ENABLE_UPPER_FIFO_WINDOW=ON` (compiler definition `=1`
for source builds) and select `FifoWindow::ExtendedUnverified` in the
declaration to include addresses through `0x2FFF`. An unsupported
selection fails even for lower addresses. See the [conflicting limits](reference/registers.md#process-ram-limits).
The upper range remains bench-unverified pending [guarded tests](prompts/94_case-68-ram-capture.md).

### Direct RAM transfers

After [direct startup](#direct-startup), use the same `FifoRead`,
`FifoWrite` and `BufferTransfer` calls. The binding selects direct
FASTREAD or WRITE. Leave the FIFO option at its default (`FifoWindow::Lower`).
On this map the entire `0x1000–0x2FFF` range is available. The explicit
FIFO extension is rejected. There are no FIFO registers, credits or
abort on this path. Pass a positive poll limit for API compatibility.

Before permitting a span, check the configured manager with the stack.
Use `controller.readField(EscRegister::SmStatus, deadlineUs, 1, index)`
for passive status on this map. The grouped `readManager` call currently
requires compatibility SPI. Follow the [handoff rules](#buffer-handoff).
The first core byte opens the buffer. A FASTREAD fetch can reach that
byte after length and before any usable MISO. The final access can close
the manager even when the host never receives a complete reply.

Planning checks every command against the port and [static waits](spi.md#direct-timing)
before opening. Each start or check attempts at most one exchange.
A span of L bytes takes at most L exchanges. Each static command carries up to 127
valid bytes. Include four header bytes, the initial dummies (one on
four-wire SPI) and zero to three leading pads per read, or three header
bytes per write. A lane write can split at the preceding DWORD when
its final partial group would give too few clocks before CS rises. At each admission
reserve remaining wire time and two microseconds per remaining write
including the current one. The owner must budget callback overhead too.

WRITE uses incrementing byte mode for one byte and incrementing DWORD
mode otherwise. No padding is written. After each successful exchange
that writes the core or RAM, keep ownership until the observed clock
advances by two microsecond ticks. This covers the preliminary 490 ns
maximum even when the first tick arrives immediately. Check at most
64 additional observations. A stalled clock returns `NotReady`. This
also protects unrelated system commands such as ID_REV.

`hostWords` stays zero and `lastCommand` stays empty. `hostBytes` and
`coreBytes` count confirmed payload. `possibleBytes` can include the
whole failed command when clock activity is unknown, even with zero
reported bytes.
Discard the entire destination on failure. Retain the last result and
follow [recovery](#recovery) before resuming.

### Direct rate options

Build the library and client with `LAN925X_ENABLE_DIRECT_SPI` and
`LAN925X_ENABLE_DIRECT_RATES`. Both default to off. Construction still
copies the profile. Use the synchronous four-wire `SpiPort` or the
optional [lane port](#multi-lane-spi).
On a declared LAN9253/54 with external EEPROM and reset framing, select
the extensions independently before constructing the controller.

- Set `spi.higherDirectClock = true` to allow a clock above 12 MHz when
  every interval fits. The first core fetch limits continuous reset counts to
  **14,754,098 Hz** in SPI and **11,475,409 Hz** in SQI. The board ceiling and all
  [internal waits](spi.md#direct-timing) still apply.
- Set `spi.setConfig = true` to program the dummy counts during startup.
  Allow at least 40 bytes per exchange. With higher clocks also selected,
  the planner covers continuous transfers up to 80 MHz. No automatic
  clock change occurs.
- Set `spi.longFrames = DirectBuffers{tx, rx, capacity}` to require one
  CS per RAM span. Supply two exclusive, disjoint byte arrays, each at
  least `capacity` bytes long. Keep them alive for the binding and
  separate from all payloads. Treat their contents as scratch, including
  on failure. Commands with more than 127 valid bytes or more than 135
  wire bytes use those arrays. If a whole command cannot
  fit, span planning fails before CS. Omit the option for automatic
  chunking.
- Select `spi.directWait` and supply `spi.segments` for [held-CS
  transfers](#held-cs-transfers). Leave both fields at their defaults
  for continuous clocks.

At reset counts a long four-wire FASTREAD needs six bytes plus the starting address modulo four
in addition to the payload. A WRITE needs three extra bytes. For a single
8 KiB read starting at `1000`, allow 8198 bytes per direction and one
retired exchange of that size. The same address checks, mapping,
deadline, write hold and [recovery rules](#recovery) apply. Do not retry
after a short length or lost response. The second length byte can already
launch the first fetch. Check `possibleBytes` and the buffer effects.

For configured transfers use `planDirect` to include all gaps in
`wireBytes`. [SETCFG planning](spi.md#direct-timing) also works offline.
Startup uses the automatic counts. The first three host checks run at
reset counts. Only after matching ID_REV does startup send SETCFG, then
read BYTE_TEST once and check PDI Control (`0140` = `82`) as the first
recipe field. This adds two exchanges. The two reads confirm framing
indirectly. They cannot verify every slot or the electrical margin.

Keep the same controller for the entire generation. Member probes and
repeated startups reuse confirmed counts even after `invalidate()`.
Never interleave a free probe or an external SETCFG. From possible
SETCFG execution until both reads pass, `writePossiblyCommitted` stays
set. A failed or abandoned confirmation blocks even member probes.
Restore CS, establish reset defaults and advance the generation before
restarting. A proven refusal before CS permits another explicit startup.
The passive fixture runner rejects SETCFG.

Each new generation starts at reset counts. Chip and digital reset
restore SPI defaults during recovery. A core-only reset temporarily
disables host access during EEPROM loading (both B editions p. 49).
The recovery polls assume retained SPI counts based on table 6-1.
Verify that assumption on the fixture. After a core-only reset, bus loss
or manual EEPROM reload, arrange a reset that also clears SPI before
starting a new generation with this option. A reload image must preserve
the declared SPI route, including the WAIT_ACK polarity and drive
through the last access.
Higher clocks, pin timing and long frames await
[physical qualification](prompts/94_case-79-rates-capture.md).

### Held-CS transfers

The [optional DirectPort](../include/LAN925x/HostProbe.h) uses the
same context, clock, generation and exclusive deadline as `SpiPort`.
Keep the ordinary exchange callback for host words and SETCFG.
`maxBytes` still limits the whole command. Every timed gap counts
toward that command's deadline. Use one of these profiles.

| `directWait` | `segments` declaration | Operation |
| --- | --- | --- |
| `Pause` | `WaitPin::None`, no level callback needed | Stop SCK for two observed microsecond ticks at each internal wait. |
| `WaitAck` | Dedicated pin 10, level callback and 1–64 polls per wait | Check for ACK after selection and at each internal wait. Use a timed pause if a WAIT pulse could have been missed. |

Declare `WaitPin::LowOpenDrain` only with a verified pull-up and
`0150[1:0] = 01`. Use `WaitPin::HighPushPull` for `10`. Check the
pad, strap and board wiring before startup. The controller checks
the declaration against `StartupBoard::spiConfiguration` before I/O.
After ID_REV, WAIT_ACK adds one PMT_CTRL read before any SETCFG.
It refuses a PME mapping to this pad or a reserved mapping. Timed
pauses protect the first three core reads through the loaded `0150`
check. Only then may the driver sample the pin. Preserve that exclusive
routing for the generation. The [timing guide](spi.md#direct-timing)
explains the polarity choices and fallback.

One attempt calls `begin` once. The port acquires the bus and asserts
CS. Only a proven refusal before selection skips `end`. Borrow both
arrays until `end` returns. `shift` transfers one successive slice
and returns its own retired byte counts. Keep CS asserted and SCK at
its idle level between slices. Respect the 15 ns validity limit after
selection and the triggering edge before sampling. The port supplies a
raw GPIO level. It must release CS, observe hold and idle times and
unlock in `end`, even after a timeout. Never retain either array.

`planDirect` inherits the selected wait when no override is given.
For K = `plan.waitUs / 2` gaps allow K+1 shifts. Use
`plan.segmentBytes(i)` for each zero-based size. Each gap can require
64 clock observations for the two-tick guard, in addition to the pin
polls. Each begin, shift, pin sample and end has a time and generation
check. Budget callback overhead separately. Keep the two-tick hold
after writes. Before each shift the driver checks that the remaining
wire time, stops and holds still fit, including reserved later commands.
A stuck WAIT or stalled pause ends with `NotReady` if
the poll cap expires first. On any failure discard the result, resolve
CS and possible side effects, then follow [recovery](#recovery).

### Compatibility FIFO control

Use `Controller::FifoRead` with a writable destination, null source and
capacity in bytes. Pass one absolute deadline and a nonzero poll limit N.
Keep the bus exclusive across calls. Keep the destination alive, private
and separate from driver and transport storage until the operation ends.

| Start call | Scope | Validity on return from the last check |
| --- | --- | --- |
| `startScratch(region, span, deadlineUs, N)` | An unassigned region declared for PDI read | `spanValid()` covers the requested bytes. |
| `startImage(window, storage, deadlineUs, N)` | All bytes of one PDI read image | `imageValid()` requires a single successful read from first through last byte. |
| `startSpan(window, span, deadlineUs, N)` | One span of a mapped image | `spanValid()` covers only this span. A final byte read cannot validate earlier spans or gaps. |

For example, after checking placement and excluding all manager copies,
read 257 bytes of scratch RAM with the following code.

```cpp
using namespace lan925x;
FifoResult readScratch(Controller& controller, std::uint8_t (&bytes)[257],
                       std::int64_t deadlineUs) {
    ScratchWindow region{0x1201, 257, SmDirection::PdiRead};
    RamSpan span{0x1201, 257, {bytes, nullptr, sizeof bytes}};
    Controller::FifoRead work(controller);
    auto result = work.startScratch(region, span, deadlineUs, 3);
    while (result.detail.code == OperationCode::Pending)
        result = work.check();
    return result;
}
```

Use `Controller::FifoWrite` with the same three start calls for
`SmDirection::PdiWrite`. Supply a null destination and an immutable
source for the span. Keep it alive, stable and separate from driver
and port storage through the last check. For a 112-byte input mapped
by the stack, the caller can use this blocking wrapper.

```cpp
using namespace lan925x;
FifoResult writeInput(Controller& controller, ImageWindow window,
                      const std::uint8_t (&bytes)[112], std::int64_t deadlineUs) {
    Controller::FifoWrite work(controller);
    auto result = work.startImage(window, {nullptr, bytes, sizeof bytes}, deadlineUs, 3);
    while (result.detail.code == OperationCode::Pending)
        result = work.check();
    return result;
}
```

Check `detail.code` for `Success`. The read predicates `spanValid()` and
`imageValid()` stay false on writes. A successful write confirms engine
completion for this span. The stack still has to establish manager
ownership and peer receipt. The last push can leave data queued. Even
an error with zero reported bytes can mean the ESC saw the last byte.
Stop, retain the result and reconcile possible effects before deciding
on any further transfer. Never continue from a failed span.

For a live session begin with a fresh `ImageWindow` at the manager
base. Continue only with the latest successful `FifoResult::next`.
The driver checks the declared cursor and mapping. It cannot distinguish
an offline projection or older copy from the actual sequence on the bus.
Retain the previous result on a rejected request. The stack checks
ownership, permission, notifications and freshness before using the data.

The [private engine](../src/PramEngine.cpp) checks the window and storage,
then takes up to three exchanges to check idle, stage the byte count and
address and launch once. It uses the [compatibility command fields](reference/registers.md#indirect-fifo-transfers).
Each check reads one fresh status and takes at most one [FIFO burst](spi.md#indirect-access-on-0x80)
in the selected direction. With B bursts and N polls per wait the bound
is `3 + B + (B + 1) * N` exchanges including the final BUSY check.
At worst B is the number of DWORDs including edge lanes. Admission
reserves minimum remaining traffic, including any extra commands a
small grant requires, even with a frozen clock. Reset or mapping
revocation stops the operation.

On reads, only `Success` validates the destination. Complete bursts may already have changed
storage during `Pending`. A failure or abandonment invalidates the
entire destination even with `hostBytes == length`. Use `hostWords` and
`hostBytes` for confirmed bursts, `coreBytes` and `possibleBytes` for the
core progress interval and `detail` for wire counts and recovery. The
current span's `opened` and `closed` describe first and last byte access.
Keep the original result through recovery. If `opened` is possible or
confirmed, the stack must account for a potentially lost notification.

A read launch alone can fetch the first 16 words into the FIFO. For
example, all 64 bytes at `0x1000` may already have reached it when the
launch reply is lost. At `0x1001` the first 16 words hold 63 valid bytes.
Treat both opening and notification loss as possible even with no payload
returned. The [manager status](reference/process-data.md#open-and-close-a-buffer-exactly-once)
can change on first-byte access. Reaching the final byte can release
the buffer before the host drains it. For writes, multiply `hostWords`
by four for confirmed FIFO bytes including zero padding. `hostBytes`
excludes padding. A failed SPI burst adds no confirmed words. Any or all
of its valid bytes can still reach the core if clocks were possible.
On compatible HBI, each completed DWORD advances `hostWords`. A failed
write burst counts those words in `hostBytes` and allows for one more
word if its final strobe may have occurred. A failed read burst publishes
none of its bytes, even if a FIFO pop completed.
`writePossiblyCommitted` also covers uncertain setup register writes.
Check `possibleBytes` for the upper bound on payload effects.

For explicit [recovery](#recovery), construct `Controller::FifoAbort` with
the same controller. It can abort only a command this binding may have
launched. A non-idle command at entry or an unexpected ABORT during
transfer requires external reset. In either case `start` refuses without
traffic. Otherwise `start(deadlineUs, N)` selects the outstanding
direction and issues one abort. While the result is `Pending`, call
`check()` under the same deadline. It takes at most N further exchanges,
one per call. Success requires BUSY and ABORT clear, zero readable words
or 16 free write slots and the corresponding availability bit. Keep
the original result. A successful abort leaves any buffer and write
obligations in place and does not restore readiness.

### Buffer handoff

Use one `Controller::BufferTransfer` per active manager on the
[compatibility](#compatibility-fifo-control) or [direct](#direct-ram-transfers)
path. Supply the controller, a current mapping token, the expected single
image and optionally the compatibility FIFO range. Construction performs
no I/O. The expected direction selects reads or writes. Keep the manager
exclusive across spans and the bus exclusive through each operation.
Revoke mappings on configuration changes.

The stack checks [manager status](#syncmanagers-and-fmmus) separately
with `readManager` or the passive `SmStatus` field on either SPI map.
For a manager snapshot inspect `mailboxFull`, `lastBuffer`,
open and interrupt bits. They can change before the transfer. Only the
stack decides whether the requested access is permitted. Passing false
rejects it before CS. No transfer reads Activate, writes Repeat Ack,
checks a mailbox header or resends a buffer.

| Start call | Scope |
| --- | --- |
| `startMailbox(span, permitted, deadlineUs, N)` | One absolute `RamSpan` in a mailbox. The first span starts at the base. Forward gaps are allowed. The configured last byte closes the buffer. |
| `startProcessImage(storage, permitted, deadlineUs, N)` | All bytes of one buffered image. Both sides address the first window. The ESC selects the backing copy. |

Use the [FIFO](#compatibility-fifo-control) or [direct](#direct-ram-transfers)
storage rules and bounds for each call. Check while pending.
A successful span advances the internal window. For example, with a validated SM0 at `0x1000`, use this
helper for each separately approved read.

```cpp
using namespace lan925x;
FifoResult readMailboxSpan(Controller::BufferTransfer& mailbox,
                           std::size_t address, std::uint8_t* out, std::size_t size,
                           bool permitted, std::int64_t deadlineUs) {
    RamSpan span{address, size, {out, nullptr, size}};
    auto result = mailbox.startMailbox(span, permitted, deadlineUs, 3);
    while (result.detail.code == OperationCode::Pending)
        result = mailbox.check();
    return result;
}
```

Read six bytes at `0x1000`. After validating the header, the stack
could request 13 bytes at `0x1006` and one at `0x107F`. Check
`spanValid()` each time. The skipped bytes stay outside the result.
For SM1 at `0x1080`, supply immutable sources instead. After the peer
reads the outgoing mailbox, the stack can acknowledge its read with a
one-byte write at `0x1080`. Start the next message at `0x1080` again.
This explicit restart does not touch the final byte or acknowledge a
Repeat Request. See the [two-sided simulation](../tests/test_buffer_handoff.cpp).

`handshakePossiblyConsumed` means the first-byte access in this
session could already have cleared a notification. It includes a prior
open span even on a refused continuation. Check `opened` and `closed`
for the current span. A short read can release a mailbox at launch.
FIFO completion alone cannot establish manager ownership, peer receipt
or freshness. An overrun can skip complete process images. A stalled
producer can leave the same image available again.

Retain the original result. A failed operation that entered the transport
stops this workspace. A silent refusal leaves the cursor unchanged.
After interruption, abandonment or remap follow [recovery](#recovery)
before creating a new session. Never substitute an offline projection.

## Stack access

After SPI startup, an adapter can use `readSpan` and `writeSpan`
without a register table. Pass one absolute ESC byte address, a nonzero
length and a `RamBuffer` with that much storage. Supply just the destination
for a read or just the immutable source for a write. Keep storage separate
from the controller and workspace. Bytes are in ESC order, least significant
first. The caller serializes access, including between steps.

```cpp
lan925x::SpanResult readManagerBlock(lan925x::Controller& controller,
                                    std::uint8_t (&block)[8], std::int64_t deadlineUs) {
    return controller.readSpan({0x0800, 8, {block, nullptr, sizeof block}},
                               deadlineUs, 3, {lan925x::spanEffect::activation});
}
```

The call above makes six core reads in order, two words and four bytes.
Reading +6 can acknowledge the activation change before +7 is available.
Use the block only on success. A changed mapping still requires the
stack to revoke old tokens, validate the new layout and bind it.
When acknowledging changes one manager at a time, use indices below
`capabilities(device)->syncManagers` for the validated device.
LAN9252 has four managers. A fixed sweep of eight would fail at
`0x0826` after the first four reads have already taken effect.
LAN9253 and LAN9254 have eight managers.

### Effects and limits

`SpanOptions::effects` defaults to zero. Combine the following
`spanEffect` bits for accesses the stack expects. A constant mask is
possible. It cannot grant access to undocumented or network-owned fields.

| Bit | What the access can do |
| --- | --- |
| `alControl` | Release the state request at 0120. |
| `activation` | Acknowledge each addressed manager at +6. |
| `managerControl` | Replace both writable bits at +7, including Repeat Ack. The stack supplies the captured level and desired disable bit. |
| `watchdog` | Clear the process watchdog event at 0440. |
| `snapshot` | Latch time at 0910, 09F0, 09F8 or 09FC. |
| `sync0`, `sync1` | Release the selected SYNC indication in acknowledge mode. |
| `latch` | Change capture modes and potentially clear an event. Reading an edge timestamp requires both `latch` and `snapshot`. |
| `bufferStart`, `bufferEnd` | Touch the first or final byte of a mapped buffer. Whole images require both. |

Core requests must cover whole classified fields. The controller checks
the entire span and write values before CS. It splits ordinary adjacent
fields in ascending order. It also accepts the low word of AL Event
Request, low byte of watchdog status and low DWORD of System Time.
The documented 16-bit watchdog access reads the register once. Ignore
reserved bits within a register. The upper Vendor ID DWORD, gaps, unavailable
ports and incomplete manager words are refused. User RAM may begin at any
byte and uses the largest aligned 1, 2 or 4 byte transfer that fits.

Writes cover station alias, AL Status and Status Code, AL event mask,
manager PDI control, PDI-owned SYNC activation and cycles, LATCH control,
GPO and User RAM. Check Device Emulation before AL Status. Status Code is
independently writable. If updating both, use code first, then status,
or the paired [AL operation](#link-and-al-registers). No pair is atomic.
The event mask requires readback. For GPO declare `options.gpio` with
all 16 outputs connected and verified, or use the named masked operation
for a subset. Exclude competing writers. SYNC activation can emit a pulse.
If 0980 bit 0 assigns SYNC to the network, the write returns
`ConfigurationMismatch` after the guard read. The controller stays
`Ready` and the target remains untouched. An all-ones guard sample
returns `FloatingBus` and requires recovery.

Use separate calls for each guarded SYNC status or next pulse, processing
time, LATCH field, GPO write and event mask write. These retain the named
operations' live checks, including high-low-high sampling for unlatched
64-bit times. Supply the selected `options.latch` routing and assignment.
Use the dedicated operations for reset, EEPROM, management, port status
and LED overrides. A rejected request never falls back to a raw transfer.

For process RAM, first check manager state and authorize the transfer
in the stack. Pass the validated `MappingToken` as `options.window` at
the base. For a continuation pass `*result.fifo.next` from the last
success for that manager. Keep that window even for an explicit restart
at the base after a one-byte mailbox acknowledgement. An upper FIFO
window still requires the [separate opt-in](#process-ram-windows) and
an explicit `ImageWindow`. Buffered transfers cover the whole single
image. Mailboxes allow forward gaps and close on the last byte.
Skip zero-length payload calls and keep any required final byte access.

### Scheduling and failure

`Controller::SpanAccess` exposes `startRead`, `startWrite` and `check`.
Check only while pending. Each step takes at most three exchanges.
The blocking forms use the same absolute deadline and poll limit N.
Allow N + 3 exchanges per CSR, including a live guard before AL Status
or SYNC writes. A mask update uses two CSRs, GPO three. Processing and
next-pulse reads use three each, a next-pulse read on a direct host
bus four. SYNC acknowledgement uses three and LATCH uses up to six,
with one extra power read on LAN9253/54 for acknowledgement and LATCH.
Mapped transfers use the [FIFO bound](#compatibility-fifo-control) of
3 + W + (W + 1) × N for W padded DWORDs. Budget any extra stack event
refresh separately.

Inspect `detail` for the first failure, physical progress and open
conditions. `completed` counts the returned prefix or confirmed target
writes. Named coherent reads publish together. `possible` bounds the
furthest target byte reached, even if DATA was lost. The two effect
masks record possible and confirmed accesses, regardless of whether an
event was pending. For a repeated category use the prefix and command
position to locate the interruption. The nested `fifo` distinguishes
host bytes, core progress, opening and closure.

For a void HAL, keep a per-controller error slot. Latch the first failed
result with the address, length and direction. Suppress further calls
until the owner has handled it. Read into private storage and publish
only on success. Override any unconditional unpack or command path so
it checks the slot before using bytes. Keeping an older buffer alone
cannot prevent stale commands. Stop the pass, follow [recovery](#recovery)
for every flag and affected field, then clear the slot explicitly.
Never retry a consuming access to find out what happened.

## Host interrupts

Use these calls from the serialized bus owner after SPI startup.
An ISR can signal work. The caller supplies one exclusive absolute deadline
in microseconds per call and excludes other host writers throughout.

| Controller call | Maximum exchanges | Effect |
| --- | ---: | --- |
| `readIrq(deadlineUs)` | 3 | Read IRQ_CFG, INT_EN and INT_STS in that order. |
| `configureIrq(pin, outputEnabled, interval10Us, restart, deadlineUs)` | 1 | Replace the pin settings. Select normal IRQ output and optionally restart the interval. |
| `setIrqSources(mask, deadlineUs)` | 2 | Replace all ordinary enables, preserving SW_INT_EN. Zero masks all ordinary sources. |
| `setSoftwareIrq(enable, deadlineUs)` | 2 | Preserve ordinary enables. A rising edge raises SW_INT. Enabling an already high bit returns `Busy` after the read. |
| `clearIrq(mask, deadlineUs)` | 2 | Write only the selected W1C bits. Only a mask containing PME requires a guard read. |

Choose `IrqPin::OpenDrainLow` with a suitable pull-up or the verified
`PushPullLow` or `PushPullHigh` route. Check the [pin mux](hardware.md)
and all other loads first. `Disabled` refuses configuration before CS.
To turn the output off, supply its real mode with `outputEnabled=false`.
Recheck polarity and type after digital reset because both survive it.

On success, `IrqResult::snapshot` holds three raw words. They are separate
observations. The driver treats an all-ones word as `FloatingBus`
and withholds the snapshot. `pending()` intersects the last two words
for known sources.
`internalIrq()` reads bit 12 of the first word, independent of the output
gate and timer. `intervalActive()` reads bit 13. After de-assertion the
timer inhibits new assertions for the configured interval
(`intervalUs()`, 0 through 2550 microseconds). PME bypasses the delay. Writing
zero disables the timer and releases pending sources. Setting `restart`
writes bit 14 once, starting a fresh interval even during a prior one.
Recheck pending causes within a caller-set pass count and deadline,
including while the pin is inactive. Schedule a fallback poll for lost
edges and work left at exhaustion.

On LAN9253/54 with Microchip SPI, startup checks the EEPROM setting at `0x0150[2]`.
When enabled the INT_STS read also returns `earlyAlEvents` from the address
phase and, for FASTREAD, `earlyStatus` from the first dummy byte after
length. From bit 7 down this byte samples INT_STS bits 31, 30, 27, 26,
19, 18 (reserved), 17 and 0. Missing samples are empty optionals.
On Beckhoff SPI, `beckhoffEvents` holds the three address-phase AL
bytes from INT_STS and both Microchip sample fields stay empty.
Events can change before the payload arrives. Use the complete status
and the [source registers](reference/events-and-clocks.md) to decide
what to service.

Use the `lan925x::irq` constants. For example, calling
`controller.clearIrq(irq::ready, deadlineUs)` leaves timer, power
and software flags alone. Acknowledge
`software` separately from disabling its enable bit. Disable before
requesting another edge. PHY A/B and EtherCAT reflect sources cleared
at the PHY or AL event owner. A zero clear mask, any reflected bit in
a clear or any reserved selection rejects the entire request before CS.
For `power`, clear the underlying PHY causes and their enabled PMT_CTRL
status bits first. If the guard reads PMT_CTRL bit 0 low, the device has
lost readiness. The call returns `NotReady`, closes access and leaves
the whole mask untouched. Report any observed reset or reload through
the generation and repeat startup. This live READY bit differs from the
latched ready event at INT_STS bit 30. While ready, an active status and
enable pair returns `Busy` without writing any part of the mask. A new
event can still arrive after the guard. Success confirms the transfer.
Read the status again.

### Crystal clock test

Build with `LAN925X_ENABLE_IRQ_CLOCK_TEST=ON` in CMake or define it to
1 throughout a source build. This debug feature defaults off. Disconnect
all interrupt inputs and verify that the isolated pad can drive push-pull.
Keep a `Controller::IrqClockTest test(controller)` alive and exclude other
IRQ_CFG writers. Call `test.start(IrqPin::IsolatedClock, deadlineUs)`
to save the previous writable settings and select the crystal clock
(two exchanges). An already selected clock returns `Busy`.
Call `test.restore(IrqPin::IsolatedClock, deadlineUs)` to restore them
in one write in the same generation. Neither call changes INT_EN or
acknowledges causes. Status and the counter restart command are never
replayed. Verify normal routing before reconnecting. Destruction does
no I/O. See [recovery](#recovery) on failure.

## Host timers

After SPI startup use one absolute deadline in the caller's
monotonic microseconds per operation. Exclude competing writers. Neither
host counter supplies deadlines, schedules work or reads the distributed
clock. On failure check `detail` for a read or the returned
`OperationResult` for a write. Only successful reads publish a sample.

| Controller call | Maximum exchanges | Effect |
| --- | ---: | --- |
| `readFreeRun(deadlineUs)` | 1 | Read all 32 bits of FREE_RUN at 009C. |
| `readTimer(deadlineUs)` | 3 | Sample GPT_CFG, GPT_CNT and INT_STS in order. |
| `loadTimer(ticks, deadlineUs)` | 2 | Read GPT_CFG and replace the preload and live count while preserving the enable bit. Accept 0 through 65,535. |
| `enableTimer(deadlineUs)` | 2 | Start from the current preload. If already running return `Busy` after the read to avoid reloading. |
| `stopTimer(deadlineUs)` | 1 | Write FFFFh with enable clear, including when already stopped. Leave the interrupt latch alone. |
| `clearIrq(irq::timer, deadlineUs)` | 1 | Write only INT_STS bit 19. Recheck for a new expiry. |

**Free-running counter.** Keep two successful `sample` values from the
same live controller in capture order. Independently ensure that fewer
than 2³² increments separate the samples. A full turn takes
`FreeRunSample::wrapNs` (171.79869184 seconds nominal), but the first
increment can follow the earlier sample immediately. With unknown phase,
allow at most 2³² − 1 tick periods (171.79869180 seconds nominal) between
captures. Use the fastest possible clock and include capture uncertainty.
`later.elapsedSince(earlier)` returns no interval across a binding or
[generation](#controller-lifetime) change. Otherwise it returns the
modulo difference in `ticks`, a `wrapped` flag for a decreasing count and
`nanoseconds()` at 40 ns per tick. A full turn is invisible. Discard samples
before destroying or replacing the binding. All ones immediately precedes
rollover and is indistinguishable from an undriven high bus. A counter read
alone cannot prove connectivity. Reset can take up to 160 ns to clear
the counter. Revalidate startup after reset.

**General purpose timer.** Each register transfer is one DWORD. The
`snapshot` reports the reset generation, enable bit 29 and low 16-bit
load at 008C, the low 16-bit count at 0090 and the sticky timer status
at 0058 even if masked. These are separate observations. A zero count
and a newly pending interrupt can both appear in one result. As a
precaution an all-ones DWORD here returns `FloatingBus` and withholds
the snapshot or guarded write. Reserved bits have unspecified defaults.

Underflow from 0 to FFFFh sets the interrupt. For example, load 1
reaches zero on the first decrement and expires on the second.
`ticksToWrap()` gives count plus one while running and no value while
stopped. Each tick lasts 100 microseconds. The current tick can be
partial. Further expiries are 65,536 ticks (6.5536 seconds) apart until
another load or stop. To change the countdown call `loadTimer` again.
Stopping presets the preload to FFFFh. Stage a new load before enabling
if a shorter interval is required.

Use [host IRQ controls](#host-interrupts) to select `irq::timer` among
the desired enables and configure the pin. An expiry just before the
clear can merge with an earlier one and be lost. An expiry just after
the clear can already be pending on return. A pending bit cannot count
expiries. Bound any rechecks in the caller.

The [timer model](../tests/support/IrqModel.h) assumes a full first tick
after enable and preserves divider phase across a running load.
[Bench 72](prompts/94_case-72-services-capture.md) must check these assumptions,
the stopped count, tick timing, rollover and concurrent acknowledgement.
See [Microchip](reference/README.md) DS00001909A sections 8.2.3 and 15,
DS00003421B and DS00003422B sections 7.2.3 and 14, and reset table 6-1.

## GPIO and LEDs

After SPI startup use `Controller::PinFunctions` on the same
binding. Declare the [package and verified nets](hardware.md#gpio-and-indicator-pads).
Keep the configuration stable through the final `check()`. Each start
or check uses at most three exchanges. Continue only on `Pending`.
Use one absolute deadline and a nonzero poll limit N. Each indirect
command costs at most N + 3 exchanges.

### GPIO

`GpioRouting::connected` selects individual logical pins. Declare both
bytes of EEPROM word 3, even for pairs outside that mask. Both GPIO
operations first compare the loaded word at 0152. Bit i in the low byte
selects output for GPIO 2i and 2i+1. The corresponding high-byte bit
selects open drain instead of push-pull when driving. A mismatch stops
before staging data. Both operations take three indirect commands.

- `startGpio` returns the expanded pair masks and successive GPO and GPI
  samples. Use only declared input bits. There is no process data
  consistency guarantee.
- `startGpo` reads GPO and writes one merged 16-bit word. Select a nonzero
  subset of connected outputs and supply only bits inside the mask.
  For example, mask `8021h` and bits `8001h` change `5AAAh` to `DA8Bh`.
  GPO has no process watchdog. The application must exclude ECAT writes
  across this operation. An intervening network update can be lost even
  on unselected bits, and a later one can replace the result immediately.

With three ports, MII displaces the bank. Both pin operations refuse
before traffic. For register diagnostics `readField` still observes
`GeneralPurposeOutput` (0F10) and `GeneralPurposeInput` (0F18).
Both masters can still write the output latch in silicon, with no pin
effect. GPI reads zero. `DigitalOutputData` (0F00) is a separate network
output, read-only to the PDI, 16 bits on 52/53 and 32 on 54.

### Indicators

In `LedRouting::connected` declare verified LINK0, LINK1, LINK2, RUN
and ERR in bits 0 through 4 respectively. LINK2 requires three ports.
Omit ERR on a grounded pad. On 53/54, declaring ERR requires ASIC
configuration 0142 bit 14 set and PME mapped elsewhere, even if PME
is disabled. Bit 6 must agree with the declared `StateLed` wiring.
Coupled mode needs both pads. For two or three leads select
`MatchingPolarity`, or `OneInverter` for one external inversion.
`IndependentDrivers` allows separate polarities for a four-lead LED.

- `startLed` reads RUN (0138) or ERR (0139), including current code
  and override flag. LAN9252 reserves 0139. `startOverride` accepts off
  (0), one to twelve flashes (1–12), blink (13), flicker (14), on (15)
  or an empty optional to release. ECAT can also write these bytes.
  A valid AL Status change cancels RUN override and a new error cancels
  ERR override. Readback follows the current indication. STATE_RUNLED
  suppresses RUN while ERR is on.
- `startDisable` controls PMT_CTRL bit 26 for **all** LEDs. Declare every
  routed LED. Open-drain or open-source outputs float when disabled.
  Push-pull outputs drive inactive. The write preserves power mode,
  wake and PME settings and sends zero for W1C status, sleep, clock
  disable and reserved bits. Exclude power transitions and clock-disable
  sequences.
- `startPolarity` changes the selected HW_CFG low five bits on 53/54.
  One means active high. Both PHYs retain their ANEG and AMDIX settings.
  LAN9252 uses straps alone. Global disable blocks polarity and override
  writes. Polarity changes, override and re-enable check the coupled
  polarities before driving.

Allow one PMT_CTRL read, one HW_CFG read on 53/54 for LED observation,
polarity or coupled mode, one ASIC configuration command on 53/54 and
one final command (override byte read/write) or host write (disable or
polarity). Read results are successive observations. `PinResult::write`
tracks the target separately from a possible CSR DATA stage.

## AL event service

After SPI startup the bus owner can poll on a timer or on
an IRQ wakeup. An ISR only records the wakeup. Keep a periodic poll even
when the IRQ pin is enabled. A missed edge, the host interval timer or
an already asserted line can hide new work.

Use `Controller::EventRegisters regs(controller)` for a single pair of
commands. Call `regs.check()` while `result.detail.code` is `Pending`.
Each pair uses at most `2 * (N + 3)` exchanges under one exclusive
absolute deadline in microseconds, with at most three exchanges per call.
Supply a nonzero CSR poll limit N. Exclude other host writers throughout.

| Start | Result |
| --- | --- |
| `regs.startPoll(deadlineUs, N)` | `al` holds the raw 32-bit mask at 0204 and request at 0220, in that order. `causes` keeps implemented request bits including masked events. `pending()` intersects causes with the mask. |
| `regs.startNetwork(deadlineUs, N)` | `network` holds the two raw network words at 0200 and 0210. Only EtherCAT can write 0200. |
| `regs.startMask(mask, deadlineUs, N)` | Replace all 32 bits of 0204 once and compare the readback. A mismatch returns `ConfigurationMismatch` with the observed word. Inspect `maskWrite` and the [recovery table](#recovery) on failure. |

These are sequential samples. No request read clears an event. The AL
mask resets to `0x00FFFF0F`. **Enable or poll bits 4, 5 and 6** for
activation, EEPROM emulation and process watchdog events. Masking
disconnects a cause from the IRQ line and leaves the request intact.
This startup profile uses an external configuration EEPROM.

### One pass

Create a fresh `Controller::EventPass pass(controller)`. Call
`pass.poll(deadlineUs, N)`, then select individual actions for causes
in `pass.initial()`. Finish with `pass.recheck()` to resample both words
into `pass.residual()`. Each action returns an `OperationResult` with its
own wire progress. Keep the controller, buffers and bus exclusive and
call `pass.check()` while the code is `Pending`. The workspace reuses
the initial deadline and N. Before each exchange it counts earlier
traffic, including a drained image, until the clock accounts for it.
A pause after any `Pending` return consumes time under the same deadline.
The byte counts in each action's result include exchanges on both sides
of a pause. The pass permits each action once. A new startup invalidates
the old pass even in the same reset generation.

| Cause | Explicit operation | Evidence |
| --- | --- | --- |
| Bit 0 | `pass.consumeControl()` uses the [AL Control read](#link-and-al-registers) at 0120, both bytes or the low byte alone on an 8-bit direct host bus. | `pass.control()` retains the word and read effect separately. A later write belongs to another pass. |
| Bit 4 | `pass.consumeActivations(previous)` reads +6 once per implemented manager in ascending order through [Mappings](#syncmanagers-and-fmmus). Supply the last known raw bytes in `ActivationBytes`. | `pass.activations()` reports manager bitmaps. `possible` marks uncertain commands, `consumed` marks completed reads and `captured` identifies usable entries in `raw`. `changed` compares captured bits 7, 6, 1 and 0 with the baseline. |
| Bit 8 + n | After checking manager status, the stack may authorize one buffered PDI read with `pass.readImage(token, expected, storage, permitted)`. | `pass.image()` retains the [buffer result](#buffer-handoff), including possible first-byte consumption at launch. Check `imageValid()` before considering the data. |

Bit 4 has no per-manager history. A level can toggle back before the
read. Even an empty `changed` bitmap cannot rule out a change. Revoke
mapping tokens on activation changes and have the stack validate the
configuration before authorizing more buffer traffic. Other transfers,
including mailbox spans, stay with their [buffer owner](#buffer-handoff).
Leave all other [causes](reference/events-and-clocks.md#who-acknowledges-each-al-event)
pending for their respective owners. The pass never reads watchdog
status, SYNC status or latch times and never answers an EEPROM command.

If the caller withdraws an image after launch, call `pass.discardImage()`
while pending. **Keep the destination private and writable** and continue
checking the same read. A clean drain returns `Invalidated` for that
image with no successor and permits a recheck. A transport failure
preserves its own error and stops the pass. Apply [recovery](#recovery)
before a new poll. Never retry a possible acknowledgement to test it.

The maximum is `(5 + M) * (N + 3)` exchanges for two polls, AL Control
and M Activate bytes (4 on LAN9252, 8 on LAN9253/54), plus at most
`3 + W + (W + 1) * N` for one read of W padded FIFO words. Each call
uses at most three exchanges. Budget separate owner operations such as
`readManager` under the same deadline. On exhaustion retain the results
and schedule another pass even if IRQ stays asserted. An absent
`residual()` means the current request is unknown. A successful recheck
cannot prove a previously lost image was valid.

## Watchdog diagnostics

After SPI startup construct `Controller::Watchdogs work(controller)`.
Choose one operation, keep exclusive ownership and call `work.check()`
while the result is `Pending`. Use one absolute deadline and a nonzero
poll limit N per command. Each start or check uses at most two exchanges.

| Start call | Success value | Maximum exchanges |
| --- | --- | --- |
| `work.startSnapshot(deadlineUs, N)` | `snapshot` with DL Status, divider, PDI and process counts, then process and PDI expiry counters | `6 * (N + 3)` |
| `work.startConsumeProcessStatus(deadlineUs, N)` | `processStatus` from the low byte at 0440, acknowledging AL event bit 6 | `N + 3` |

The snapshot leaves AL bit 6 pending. It samples DL first, under the
same mask as [readLink](#link-and-al-registers). A clear operational
bit stops the operation and requires fresh startup. `pdiReloaded()`
reports DL bit 1, where zero indicates expiry and one indicates reload.
The six observations are sequential. A peer can change the configuration
or clear both saturating counters by writing either one between reads.
255 means at least 255 expiries since the last clear.

`tickNs()` returns the shared tick. With divider 2498 and counts 1000,
`pdiIntervalNs()` and `processIntervalNs()` each return 100,000,000 ns.
These are nominal intervals derived from the raw settings. A zero PDI
count leaves both absent. A zero process count alone leaves only the
process interval absent. The [disable note](reference/events-and-clocks.md#two-hardware-watchdogs-and-a-separate-application-deadline)
names the PDI timer in both sections. Keep zero-count behavior open
until measured on the selected revision.

Use the separate consume call for process status or supply
`spanEffect::watchdog` for a [stack read](#stack-access). Save the
original event and check `statusRead` on the named call even on failure.
`Completed` describes the CSR read. Its reply can still be lost.
Bit 0 gives `Expired` or
`ActiveOrDisabled`. It can already reflect a later manager write.
Recheck AL events separately. A new expiry can race the acknowledgement.

**Both calls can restart the PDI watchdog.** Assume the same for
startup, passive core reads, link and event polls, and buffer accesses.
Even a failed reply can follow an effective access. Avoid host traffic
while measuring PDI expiry. The exact reload point relative to sampling
DL and the byte acknowledgement need [bench verification](prompts/94_case-70-interrupt-capture.md).
Writes to any trigger-enabled SyncManager restart one shared process
timer. Repeated identical data can keep it running. The network owner
chooses settings and clears counters. The application tracks sample age,
command deadlines and reactions independently.

## Clock observations

After SPI startup, keep one PDI owner from the start of
`Controller::DcRead` through the final check. The workspace holds the
low word privately. A competing start on the same controller returns
`Busy`. Between DWORDs of `System` or `Processing`, the idle CSR command
must still match the previous completion in direction, width and address.
A mismatch returns `Invalidated` before the next launch. A busy engine
returns `Busy` with `csrCommandOutstanding`.

An outside PDI reader can replace the system latch with an identical
command and leave no visible change. Prevent competing access and
advance the generation on any loss of ownership.

```cpp
using namespace lan925x;
Controller::DcRead read(controller);
auto result = read.start(DcSource::System, deadlineUs, 3);
while (result.detail.code == OperationCode::Pending) {
    result = read.check();
}
if (result.sample) {
    const auto time = std::get<SystemTime<std::uint64_t>>(result.sample->value);
    // Keep time.ns with result.sample->source and result.sample->generation.
}
```

`System` reads the low DWORD first to latch all 64 bits. `SystemLow`
refreshes the same latch and returns only `SystemTime<std::uint32_t>`.
The 32-bit value wraps every 4.294967296 seconds. A coherent sample
does not establish synchronization with a reference clock.

`Receive0`, `Receive1` and `Receive2` return 32-bit `LocalTime` values
for the last qualifying frame. Check port availability and capture
history separately. `Processing` returns the corresponding 64-bit local
time at the processing unit. Arrange a quiet interval with the peer
for this read. The driver reads high, low, then high again, rejecting
different upper words with `Invalidated`. Matching words cannot exclude
another capture within the same high word or a change and return.

`EcatBufferChange`, `PdiBufferStart` and `PdiBufferChange` each read one
32-bit local timestamp. Several managers can feed a single register.
Use `ManagerActivation::latchEcat()` and `latchPdi()` on an activation
already collected by its owner. Clock reads never acknowledge a manager
change. Disabled capture can leave an old timestamp in place.

All timestamp types expose `ns` in their native width. `TimeDifference`
gives `SystemTimeDifference` with the raw word, `magnitudeNs()` and the
part-specific comparison `localCopySmaller`. `SpeedDifference` gives the
raw 16 bits and signed `counts()`. These reads never adjust the clock.
Keep the [time bases](reference/events-and-clocks.md#read-the-right-clock)
separate. The generation identifies the read. It supplies no capture
sequence or proof of freshness.

One deadline covers at most two exchanges per call and `N + 3` exchanges
per command for a nonzero poll limit N. Allow two commands for `System`,
three for `Processing` and one for any other source. On failure retain
`address`, `lastCommand`, `snapshotRead` and the [open conditions](#recovery).
A possible latch can outlive a lost reply. Even `Completed` covers only
the low command for a system pair. Discard both halves on failure.

## Clock controls

Both options default to off. Use the same definitions in the library and
consumer. After four-wire SPI startup with an external EEPROM,
coordinate a quiet interval with the peer. Keep one PDI owner and stable
clocks, routing and ownership until the last check. Inhibit outputs that
depend on the clock. The caller supplies the value and explicitly declares
that the network leaves this change to the host. A false declaration
returns `InvalidRequest` without callbacks. No stack span grants this access.

With `LAN925X_ENABLE_CLOCK_CONTROLS`, call
`Controller::ClockControls::start(setting, value, networkLeavesToHost, deadlineUs, polls)`.
Only LAN9253 and LAN9254 admit these writes. LAN9252 refuses every setting
before traffic. No documented assignment bit grants them. In particular,
0980 bit 0 selects SYNC ownership and bit 4 selects LATCH0 ownership.

| `ClockSetting` | Value supplied by the caller | Effect |
| --- | --- | --- |
| `CompareLatch0` | 32 bits | Feed a comparison against LATCH0 positive edge time at 0910. Verify the input route and capture history first. This neither sets the time nor consumes the capture. |
| `TimeOffset` | Complete 64-bit offset pattern | Write 0920 then 0924. A partial write can already change the offset added to local time. See the [conflicting capture note](reference/events-and-clocks.md#read-the-right-clock). |
| `TimeDelay` | 32 bits | Write the reference delay at 0928. |
| `SpeedStart` | 0080h through 3FFFh | Write 0930 and clear both time and speed differences. |
| `TimeFilter` | 0 through 15 | Write 0934 and clear System Time Difference. |
| `SpeedFilter` | 0 through 15 | Write 0935 and reset the internal speed filter. |

With `LAN925X_ENABLE_SYNC_START`, use
`Controller::SyncStart::start(ns, networkLeavesToHost, deadlineUs, polls)`
on any of the three parts. This option is **bench-unverified** through
[case 71](prompts/94_case-71-clock-capture.md). Have the peer keep 0980 bit 0
clear and the unit inactive. Clear auto-activation and extension with
the peer before starting. The [conflicting notes](reference/events-and-clocks.md#read-the-right-clock)
matter even for a 64-bit request because both SPI modes write two
separate DWORDs. The driver never changes assignment or activation.

Before each write and each read, and once after both reads, the driver
checks 0980 bit 0 and Activation 0981 bits 0, 3 and 4 for zero. It writes
0990 then 0994 and compares both inactive readbacks in the same order.
The read field describes the next SYNC0 pulse. A mismatch returns
`Invalidated`. A changed guard returns `ConfigurationMismatch` and
leaves access uncertain if a write was possible. All-high guard bytes
return `FloatingBus`. These checks cannot detect a change and return
between commands. Never infer pulse timing from a successful readback.

For either option call `check()` while the result is `Pending`. One deadline
covers at most three exchanges per call and `polls + 3` per CSR with a
nonzero poll limit. Allow one CSR per adjustment, two for offset, or
fourteen for SYNC start. Keep `address`, `lastCommand`, `generation`
and both `low` and `high` effects. A completed CSR confirms command
completion only. No pair is atomic. The caller owns any saved samples.
As soon as `discardObservations()` is true, discard all prior clock and
difference observations, even on a lost reply or abandoned operation.
The driver caches no reusable sample. A fresh zero difference can
reflect a reset of the filter. It cannot prove synchronization.
Follow [recovery](#recovery) before taking another sample.

## SYNC pulses

After SPI startup, give `Controller::SyncPulses` exclusive PDI
access. Coordinate with the network to keep ownership, configuration
and clock settings stable across calls. A guard read and the following
command are separate transactions. Each new command checks the previous
idle echo. An identical intervening access can escape detection.

```cpp
using namespace lan925x;
Controller::SyncPulses sync(controller);
auto result = sync.startNext(SyncChannel::Sync1, deadlineUs, 3);
while (result.detail.code == OperationCode::Pending) {
    result = sync.check();
}
if (result.next) {
    // Keep result.next->ns with result.channel and result.generation.
}
```

| Start call before deadline and poll arguments | Result on success | CSR commands |
| --- | --- | --- |
| `startSnapshot` | Sequential routing, ownership, activation, pulse length, first pending flags, plausibility and both cycle settings | 7 |
| `startNext(channel)` | One `SystemTime<std::uint64_t>` in nanoseconds, SYNC0 at 0990 or SYNC1 at 0998 | 3 |
| `startAcknowledge(channel)` | `wasAsserted` holds status bit 0 from the selected byte, 098E or 098F | 3 |
| `startCycle(channel, ns)` | Write one full DWORD, SYNC0 interval at 09A0 (zero for single shot) or SYNC1 offset from SYNC0 at 09A4 | 2 |
| `startActivation(bits)` | Write the entire byte at 0981 once | 2 |

Use one absolute deadline and a nonzero poll limit N. Allow N + 3
exchanges per CSR and at most three exchanges per call. Snapshot and
acknowledgement add one initial PMT_CTRL read on LAN9253/54. If READY
is low or ECAT_DIS is set, the call returns `NotReady` and closes access
before the first CSR. Keep core clocks enabled throughout all operations
on all three parts. Other SYNC calls rely on that precondition without
reading PMT_CTRL. Reserved PME selections 5–7 return
`ConfigurationMismatch` before any CSR command.

Neither passive operation reads status at 098E/F. Each next time uses
high, low, high reads. A direct host bus splits each word into native
cycles and a pulse can advance between them. There the lower word is
read twice, four core reads in total. Different upper or lower words
give `Invalidated` without a sample. Matching words cannot exclude
replacement and return. The two channels can advance independently
between observations. A pending first pulse at 0984 gives no evidence
that the pad has already switched.

Check the [pin routes](hardware.md#clock-and-capture) and board wiring.
The EEPROM selects the shared pad and driver via 0151. A SYNC output
displaces its LATCH input. On SPI the alternate input exists only on
LAN9254. A PME assignment takes the shared pad on LAN9253/54 even
when PME output is disabled. The selection survives digital reset.
`outputRouted()` describes the mux. It cannot confirm a physical edge.
`mappedToAl` independently selects AL request bit 2 or 3. Masking that
request can suppress IRQ. An MCU interrupt or task wakeup is local to
the caller. Use [AL event polling](#al-event-service) to check causes
and recheck after release.

With pulse length zero the host can release one channel under either
owner. Require an available output or an AL route. This permits an
event-only channel with the pad configured for LATCH. A missing route
or a timed pulse returns `ConfigurationMismatch` without reading status.
Nonzero lengths use 10 ns units. Do not clear a timed pulse by reading
its acknowledgement byte. Confirm timed AL behavior on the bench.

Both writes check 0980 bit 0 first. ECAT assignment returns
`ConfigurationMismatch` before staging. Supply a complete byte from
`syncActivation` for Activation. Set `active` only after the start time
has been prepared. Select `generate0` and `generate1` individually.
`autoActivate` requests activation after a start write and `extendStart`
selects 32-bit extension in the Activation table. The
[start write conflict](reference/events-and-clocks.md#read-the-right-clock)
is handled by the separate [start option](#clock-controls). These calls never
write 0990. With `checkStart`, a start outside the near future can
generate a signal immediately. `shortHorizon` selects about 2.1 s
instead of half the DC range. `debugPulse` immediately pulses the
selected channels. Never copy a previous Activation byte into a write
without reviewing these effects.

Retain `statusRead`, `controlWrite`, `address`, `lastCommand` and the
[recovery flags](#recovery) on failure. A matching command completion
cannot prove the electrical result. Keep scheduling and decisions about
samples with the caller.

## LATCH capture

After SPI startup, give `Controller::LatchCapture` exclusive
PDI access. Keep the core clocks running and coordinate with the network
to hold assignment, routing and modes stable through the final check.
Use `SyncSnapshot::latchInput(channel)` from a [routing read](#sync-pulses)
or supply the expected `LatchInput` directly. Confirm the
[board connection](hardware.md#clock-and-capture) separately.

```cpp
using namespace lan925x;
Controller::LatchCapture capture(controller);
const LatchInput input{LatchChannel::Latch1, LatchRoute::SharedPad, true};
auto result = capture.startConsume(input, LatchEdge::Falling, deadlineUs, 3);
while (result.detail.code == OperationCode::Pending) {
    result = capture.check();
}
if (result.time) {
    // Keep result.time->ns with input, result.edge and result.generation.
    // Check result.overwriteRisk() and the earlier result.status separately.
}
```

| Start call before deadline and poll arguments | Result on success | CSR commands |
| --- | --- | --- |
| `startConfigure(input, modes)` | Write both selected modes in one control byte with reserved bits cleared | 3 |
| `startStatus(input)` | Read modes, then pin level and two pending flags without consuming an event | 4 |
| `startConsume(input, edge)` | Read the same status, then one low and one high DWORD of system time | 6 |

Use one absolute deadline and a nonzero poll limit N. Allow N + 3
exchanges per CSR and at most three exchanges per call. Add one
PMT_CTRL exchange on LAN9253/54. The same READY, ECAT_DIS and PME
checks apply as for a SYNC snapshot. An unavailable or held-low pad,
an unsupported alternate pad or a declared network assignment gives
`InvalidRequest` without callbacks. Each operation also checks the live
route at 0151 and PDI assignment at 0980 bit 4 or 5 before accessing
the channel. A mismatch gives `ConfigurationMismatch`. On SPI only
LAN9254 can receive the displaced input on an alternate pad.

Both polarities always capture. Set `LatchModes::rising` and
`falling` independently. `SingleEvent` keeps the first edge until
acknowledged. `Continuous` replaces its time on every matching edge
without setting a pending flag. Changing modes with an event pending
can lose the event. Reconcile pending work before reconfiguration.

The pin level and flags describe the status read. An edge can arrive
before the low command even if that flag was clear. Reading the
[low byte](reference/events-and-clocks.md#read-the-right-clock) freezes
the remaining bytes for the PDI. Keep other readers out, including
those that could issue an identical command between the halves.
A successful pair can still hold an old value or the reset value.
Interpret `overwriteRisk()` only with a returned time. It identifies
continuous mode and cannot count missed edges.

Retain `timeRead`, `possibleEventMask`, `controlWrite`, `address`,
`lastCommand` and all [open conditions](#recovery) on failure.
`timeRead` describes the low command. Even `Completed` cannot establish
which event was present. A possible single-event release sets mask 1
for rising or 2 for falling in the selected channel's status byte.
Continuous reads carry zero mask. Never infer that all AL causes have
cleared. Recheck status and AL requests under the caller's own limit.

## EEPROM emulation

Enable `LAN925X_ENABLE_EEPROM_EMULATION` to serve EEPROM requests on
LAN9253 or LAN9254. Enable the selected optional transport as needed.
Declare the selector in `StartupBoard::emulationSelector`, leave
`addressBytes` unset and set `SpiProfile::externalEepromDefaults` false.
Declare the expected silicon and design revisions, chip mode, actual clock,
and loaded SPI configuration as usual. The external host probe retains
its external-EEPROM contract. Use four-wire static SPI settings during
emulation. HBI uses the existing fixed worst-case timing path at boot.

| Selector | LAN9253 boot PDI | LAN9254 boot PDI | Boot settings |
| --- | --- | --- | --- |
| `000` | `80h` | `80h` | Compatibility SPI, configuration `00h` |
| `001` | `95h` indexed 16-bit | `97h` demultiplexed 16-bit | Active-low CS and strobes, fixed waits |
| `010` | `91h` single-latch 16-bit | `91h` single-latch 16-bit | Same HBI defaults, ALELO polarity from `emulationAleHigh` |
| `011` | `93h` dual-latch 16-bit | `93h` dual-latch 16-bit | Active-low CS, ALE and strobes, fixed waits |
| `100` | `82h` | `82h` | Direct SPI with reset timing and configuration `00h` |
| `101` | `05h` | `05h` | Mode, CS polarity and sample setting from the declared Beckhoff boot port |

Only SPI is usable in three-port mode. Declare both endpoints with
`EmulationPorts` and keep that binding alive. Initially select the boot
endpoint. `EmulationPortSwitch::select` changes settings with CS inactive
and no bus cycles, leaving the monotonic clock and generation in the same
domain. Keep both endpoint declarations stable for the binding's lifetime.
A static SPI binding whose settings stay valid across the load can
use the ordinary constructor with the selector declaration. A configured
map can switch between compatible and direct access within the same
physical interface. CS polarity stays fixed.

Use `Controller::EepromEmulation` before startup. Call `poll` with an
absolute deadline and a nonzero CSR poll limit, then step `check` while
pending. A closed controller reads BYTE_TEST before any EEPROM access.
The service polls AL event bit 5 regardless of the host interrupt mask.
When set, the service reads the busy emulation status and 32-bit word
address. A write request also returns the low 16-bit word from `0508h`.
An empty successful poll verifies that emulation is loaded and idle,
then ordinary startup can check READY, identity and loaded configuration
in the same reset generation. Startup reports ESC Device Emulation
from `0141h` independently. Starting a new service poll or invalidating
the controller discards the previous idle sample.

The caller supplies 1–8 bytes per call in register byte order, up to 8 per
ordinary read. The buffer must stay valid through supply completion.
For initial configuration and reload, call `supplyConfiguration` with the
same immutable 16-byte image for both requests. The codec checks layout,
CRC, the target PDI and the declared loaded settings before any answer
bytes are written. The reported word address selects the eight-byte half.
Use `finish` after the full data response, a processed write request, or
an explicit error. The service rechecks busy and command before each data
unit and again before acknowledgement. It writes the executed command and
the selected error bits. The application owns the image and persistence.
A new reload closes normal access until the load is complete and startup
has run again.

One session owns the controller across the three operations under the
original deadline. Each step makes at most three SPI exchanges. A hold
returns `checkAfterUs` and takes no CS before that time. The service observes
three microsecond ticks before polling a staged data write and again after
confirming its completion, covering the 1.5 µs gap despite tick rounding.
For an explicit handoff from `80h`, declare `csrTailUs` as the completion
bound for the final CSR write after launch. The service reserves the bound
before starting the final fragment. The handoff waits that bound plus the
quiet gap after the final launch and then switches. It checks BYTE_TEST in
the new framing before acknowledging. A same-map CSR handoff can confirm the tail
with the CSR completion read after switching. Case 83 must verify the
declared tail bound and the data-to-configuration transition on the chip.
After a completed reload request the chip keeps its loaded settings. If the
generation then advances once, the next poll stays on the loaded endpoint
and confirms it with BYTE_TEST. After any other new generation the service
selects boot before any exchange. Advance the generation separately for a
reset that follows the reload, or report it with `notify`. If one advance
covers both and the framing differs, the poll ends with `ByteOrder` after
one read and the next poll selects boot.
An HBI fault that requires external reset blocks switching and bus cycles
until the owner reports that reset and advances the generation.
For 16-bit HBI a step makes at most twelve bus cycles, including indexed
addressing and three compatible CSR DWORD exchanges. Each cycle has at most
three bus callbacks plus bounded clock observations.
Callers should schedule the next check at or after the returned timestamp.
For a CSR poll limit `n`, a request poll uses at most `1 + 4*(n + 3)`
exchanges. Each supplied data unit and the acknowledgement use at most
`2*(n + 3)` exchanges, including the busy guard. An explicit handoff also
reads BYTE_TEST once on the selected endpoint. The caller can call
`check` while preparing a response to detect expiry or reset without SPI
traffic. Expiry releases the session and reports the outstanding request.
When a write or CSR launch is uncertain, restore bus ownership and use a
new reset generation before serving another request. Discard a failed
response and reconcile any write with caller-owned storage.

The emulation-specific procedure describes operand writes before READY
and an eight-byte reply while busy. General READY and DATA-register rules
conflict with those operations. Follow the [source review](reports/prompt_63.md)
and qualify both details in [case 83](prompts/94_case-83-emulation-capture.md).

## External EEPROM read

After startup on the declared SPI map, have the master assign the external EEPROM
to the PDI and keep the assignment stable. Exclude other PDI users and
reloads through the final check. The observations below cannot detect a
change that is reversed between samples. Command and claim rights are
[bench-unverified](reference/registers.md#external-eeprom-status).

Use one `Controller::EepromRead` workspace per operation. For example,
on a board with a 16 Kbit EEPROM and one address byte, the following
request includes the final word on LAN9253 and LAN9254.

```cpp
lan925x::Controller::EepromRead read(controller);
auto result = read.start(1020, 1024, deadlineUs, 32, 4);
// On each later dispatch, while result.detail.code is Pending
// result = read.check();
```

The first two arguments are a zero-based **word address** and the fitted
capacity in **16-bit words**. The address goes unchanged to `0504`.
One address byte permits 64–1,024 words and two permit 2,048–262,144.
LAN9252 requires two words remaining and LAN9253/54 require four.
Read the first `windowBytes` of `*result.data` only on success, low byte
first. No image parsing, EEPROM data writes or reloads occur.

The final arguments bound EEPROM status polls E (at least two) and CSR
polls C (at least one). All calls share the exclusive absolute deadline.
Start uses at most two exchanges and check at most three. Allow at most
`(21 + E) * (3 + C)` exchanges on 52 and `(22 + E) * (3 + C)` on 53/54.
Reject limits that could overflow the 32-bit wire totals at nine bytes
per exchange. Reserve time for the minimum remaining work including
release and readback. A slow return can still exhaust that budget.

The driver retains DL status, initial and latest EEPROM status, and
the latest assignment and access bytes. It refuses pre-existing errors,
loading, an active command, emulation, an inconsistent size or a prior
claim. It checks assignment before taking access, verifies both owner
bits and idle status before staging the address and again before READ.
It verifies the staged address. It requires a busy READ followed by
idle with no errors and checks ownership before taking the data.
Schedule checks promptly. A first poll that already shows idle cannot
distinguish a fast completion from an ignored command with stale data.
In that case, or on idle command errors, it checks ownership, releases
and returns `NotReady` if cleanup succeeds.

Only a verified release permits publication. The four `CoreEffect`
values describe core register writes. A completed command write alone cannot
confirm that the EEPROM started. A completed release write alone cannot
confirm that the claim cleared. On uncertain access, stop and retain the
[recovery obligations](#recovery). Destruction never issues cleanup I/O.

## External EEPROM maintenance

Set `LAN925X_ENABLE_EEPROM_WRITE=ON` in CMake or compile the library
and client with `LAN925X_ENABLE_EEPROM_WRITE=1`. The default build omits
`Controller::EepromMaintenance`. Both commands are **bench-unverified**
on LAN9252, LAN9253 and LAN9254. The [command notes](reference/registers.md#external-eeprom-status)
leave idle PDI writes in doubt. The chip can refuse either command.

Use the [read prerequisites](#external-eeprom-read) and an externally
verified image, backup and recovery path. The caller must exclude other
writers and keep assignment stable through release. Use only a reload
that preserves the declared SPI route. A different PDI or electrical
configuration can cut off access during the command. Image selection,
permission, coordination with the master and restoration belong to the caller.

- `startWrite(wordAddress, capacityWords, expectedOld, replacement,
  deadlineUs, eepromPolls, csrPolls)` holds one claim. It requires ECAT
  write enable at entry and checks it through the last status read before
  WRITE. It reads the requested word, compares the full 16 bits, checks
  the address and staged payload, issues one WRITE, then reads the word
  again. All READs use the nearest complete window starting at or
  below the requested word. Only the DWORD containing that word crosses
  the SPI port. WRITE always uses the exact word address and two bytes at
  `0508`. A successful write leaves the loaded configuration alone.
- `startReload(deadlineUs, eepromPolls, csrPolls)` requests a separate
  reload without staging data or requiring write enable. A successful
  reload closes the controller. As soon as RELOAD may have launched
  (`change.launch` differs from `CoreEffect::None`), the controller
  rejects discovery with the old generation, even after abandonment
  or a lost reply. Once the operation ends, restore SPI defaults
  if using [SETCFG](#direct-rate-options), advance the generation,
  discard mappings and cached settings, resolve any open conditions
  and run startup again. Check station alias, enhanced link detection
  and MI link settings after a cold start. A manual reload leaves those
  [first-load settings](config-area.md) alone.

While the result is `Pending`, call only the same workspace's `check()`.
Start uses at most two exchanges and check at most three. For E EEPROM
polls per command (at least two) and C CSR polls per field (at least one),
the write bound is `(47 + 3E + 15 * (9 + E)) * (3 + C)` exchanges and
the reload bound is `(13 + E) * (3 + C)`. The driver rejects bounds that could overflow
wire counts at nine bytes per exchange. One absolute deadline includes
verification, waits and checked release. A matching busy sample
followed by clean idle is mandatory for each successful command.
A missed busy interval, ignored command,
missing enable or acknowledgement error can return `NotReady`. A word
mismatch returns `ConfigurationMismatch`. When a refusal requires
checked release, `refusal` records it while `detail.code` is still
`Pending`. The final `detail.code` preserves that first failure.
`releaseFailure` reports a separate failure checking ownership,
releasing the claim or verifying release. The last attempt, native
and cleanup errors, cumulative counts and open flags remain in `detail`.

The memory can still be storing data after the ESC completes WRITE.
Only a verification READ after this workspace's completed WRITE can
repeat. It must end idle with only `0502[13]` set among the errors,
even if Busy was too short to observe. This bit also covers an invalid
command. Recheck ownership, assignment and the pending error, then
write command `000` to clear it. Wait at least `verifyReadIntervalUs`
(1,000 µs) from the completed clear. During this wait `check()` samples
time and generation and returns `Pending` without bus activity. Verify
ownership, assignment, clean idle and the same address before issuing
another READ. These nine fields and up to E status polls account for
each repeat. The initial READ, WRITE and RELOAD each have a single attempt.

`verifyReadRepeats` counts additional READ launches, including possible
delivery. `verifyRead` describes the last attempt. If the last permitted
repeat (`maxVerifyReadRepeats` = 15) also ends in an acknowledge error,
the driver checks release and returns `NotReady` with
`writePossiblyCommitted`. A deadline too short for another readback ends
the same way. So does a clock that shows the same time in 65,535
consecutive checks (`maxStalledChecks`) of the wait before that READ.
On SPI 82h only a running clock can confirm the write hold of the
release. With the clock still stopped there, the result stays `NotReady`
with `releaseFailure` and `eepromClaimUnresolved` set.
Before each repeated READ the driver reserves the remaining
minimum traffic including release and one more `verifyReadIntervalUs`
for the EEPROM and the caller. If the release itself no longer fits, the
result is `Deadline` with `eepromClaimUnresolved`. Never repeat after
an uncertain transfer. This is a bounded recovery policy, with no
guarantee for the fitted EEPROM. See DS00003421B pp. 332–334 notes 23
and 25, DS00003422B pp. 354–356, DS00001909A pp. 261–263 and Beckhoff
ESC data sheet Section I v2.5 pp. I-90–I-92 and I-98.

`before` and `after` retain observed words. Check `detail.code` for success
including release readback. The `preRead`, `change` and `verifyRead` launch
effects describe command register delivery only. A WRITE can finish after a timeout.
Treat any possible change without success as unresolved, even if the register write
completed or the EEPROM is idle. Follow [recovery](#recovery) before reuse.

## MII management

After startup on the declared SPI map use one `Controller::Mii` workspace. Keep
the bus and PDI exclusive through the last check. Coordinate with the
master to keep assignment stable and exclude other writers. A forced
takeover can occur between samples. Report any observed reset, reload
or loss of ownership through the generation.

```cpp
using namespace lan925x;
Controller::Mii mi(controller);
auto result = mi.startRead(MiiPhy::A, 2, deadlineUs, 8, 3);
while (result.detail.code == OperationCode::Pending) {
    result = mi.check();
}
```

The second argument is the **PHY register number**. For the integrated
PHYs the [catalog](reference/register-catalog.md#which-index-to-use)
gives numbers in `RegisterInfo::address`. The selector enum values are
local identifiers. Use `MiiPhy::A` or `B` regardless of connector order.
Startup checks the declared binary chip mode against Product ID bits
33–32. B stays at address 1. A uses address 2 in mode `11` and 0 in
every other valid mode. Mode `01` is reserved on LAN9252.

For a fitted third 100BASE-TX PHY with the standard register layout,
declare its address when constructing the workspace. For example, use
`Controller::Mii mi(controller, ExternalPhy{2})` in mode `10` and
`ExternalPhy{0}` in mode `11`. Select `MiiPhy::External` explicitly.
Omit the declaration on back-to-back MII links. The driver never scans.
Confirm the actual [wiring and straps](hardware.md#port-and-strap-review)
and that no other agent has moved a PHY.

On LAN9252 a third-port 100BASE-FX PHY with compatible registers 0–3
can use `ExternalPhy{address, false, ExternalPhy::Medium::Fiber}`.
Read 0, 2 or 3 and consume 1. Fiber has no auto-negotiation. The
declaration rules out advertisement writes and requires MI link
detection off for every access through that workspace. Check the
board's [external reset logic](hardware.md#port-and-strap-review).

For integrated PHYs and an external 100BASE-TX PHY, use these calls.

- Use `startRead` for 0, 2–5, 7 and 8. Integrated PHYs also permit
  18, 26, 27, 30 and 31. Read 18 to inspect the mode and address. Writing
  the address bits would break the ESC's own management path.
- Use `startConsume` for 1 and 6 or integrated 29. Check the
  [interrupt and latch effects](reference/register-catalog.md#side-effects-to-account-for)
  even on reply loss. The ESC can also poll
  the PHY when MI link detection is active. Account for the PDI
  watchdog reloads during CSR access.
- Use `startWrite(phy, number, mask, value, deadlineUs, miPolls, csrPolls)`
  for integrated interrupt enables at 30 (bits 9–1). An external
  register 4 update can select pause bits 11–10 only. First confirm
  those writable fields and the entire 100BASE-TX advertisement layout
  on the fitted part, then declare `ExternalPhy{address, true}`. MI link
  detection must be off. Require selector 1 and bits 14, 12 and 9 clear.
  Supply a nonzero mask with every set value bit inside it. The driver
  reads, merges and writes under the same claim. No restart follows.
  EtherCAT does not use pause flow control (53 p. 213 and 54 p. 234,
  note 7).

Start uses at most two exchanges and check at most three. With M status
polls per MI command (at least two) and C polls per CSR (at least one),
allow `(39 + M) * (3 + C)` exchanges for either read and
`(50 + 2*M) * (3 + C)` for a masked write. Limits must fit a 32-bit
wire count at nine bytes per exchange. One absolute deadline includes
time between calls, restoration and release. Schedule checks promptly.

The driver checks for idle, error-free control with PDI access possible,
zero address offset and no prior owner or force. It claims 0517 bit 0,
verifies ownership and write enable, saves 0512–0515, then stages and
verifies the selection. It checks for a matching busy command followed
by clean idle before using data. Immediate idle cannot distinguish a
missed launch from a fast completion. In that case or on an idle
command error the driver withholds data and attempts cleanup only under
verified ownership. It never writes 0516 or clears errors to retry.
Confirm BUSY visibility and write enable on [bench 72](prompts/94_case-72-services-capture.md).

On success `data` holds the read value or the merged word sent.
`read` and `write` report MI command progress. Completion does not
prove the PHY retained a write. `readStatus` and `writeStatus` keep
the last command polls through cleanup. `restored` confirms readback
of the old selectors and data. Only a verified release permits success.
Retain the last result on abandonment. Destruction issues no I/O.

## PHY wake sources

Enable `LAN925X_ENABLE_WAKE` explicitly. The option works independently
of power transitions and generic MMD access. Use a validated four-wire
SPI profile (`0x80`, `0x82` or `0x05`) with external configuration EEPROM, primary PHY
interrupts and exclusive management ownership across the entire call.
Keep the board and peer quiescent during reconfiguration. Coordinate
link changes and possible packet loss before enabling energy detection.
Exclude autonomous PHY resets while programming and from observation
through acknowledgement. Enhanced link detection can reset a PHY on
an error in LAN9252 fiber mode or LAN9253/54 fixed 100 Mb/s full duplex.
Report an observed reset through the generation and start up again.

1. Choose PHY A or B in a `WakeRequest`. Combine `wake::energy`,
   `linkUp`, `linkDown`, `magic`, `broadcast`, `address` and `filter`
   in `sources`. Each arm replaces **all** interrupt enables on this
   PHY because any enabled PHY interrupt can latch a power event.
   Record and restore ordinary interrupt policy separately. Arming
   writes PHY 17.13 even for disarm and invalidates optional signal
   quality preparation and both captures. A present carrier may
   immediately assert INT7. Link edges are separate from energy.
2. Declare the package and `WakePin`. LAN9252 supports IRQ only.
   Configure [IRQ](#host-interrupts) and its `irq::power` source
   separately. PME on 53/54 also requires the occupied pad mask,
   including board wiring and EEPROM functions. Bits 0 to 3 mean
   ERRLED, WAIT_ACK, SYNC0/LATCH0 and SYNC1/LATCH1. Zero explicitly
   declares all four free. Both Microchip SPI modes reject arming PME on WAIT_ACK
   if either bit 1 or bit 0 of the verified `0150` is set, even with a
   zero mask. Bit 2 enables event output independently. Beckhoff SPI
   disables WAIT_ACK and uses bits 1:0 for clock mode. The occupied pad
   mask still applies. See DS00003421B
   pp. 24, 52, 58, 315 and DS00003422B pp. 24, 52, 58, 336.
   Check initial drive, pull resistors and
   strap values. Disable competing functions in the EEPROM. ERRLED
   can be forced on by a load error. PME defaults to continuous
   open-drain low. Push-pull permits active high and either driver
   can pulse for 50 ms. An enabled peer must use the same route.
   Zero sources disarms the selected PHY and leaves the shared pad
   mapped and its driver unchanged. Select IRQ when arming to remove
   PME mapping once the peer is disarmed.
3. Give the MAC in frame order. For the one filter use bank zero,
   offset 0 to 255 from destination byte zero and a 1 to 128 byte
   sample **starting at the offset**. Bit `j % 8` of mask byte
   `j / 8` selects sample byte `j`. Select at least one byte and
   none past the sample. With the filter off use zero length and
   an empty mask. Exact address comparison replaces unrestricted
   unicast. Any multicast and broadcast are independent additions.
   The CRC covers selected bytes in order. CRC collisions are possible.
4. Use `Controller::Wake w(controller)` and
   `w.startArm(request, deadlineUs, miPolls, csrPolls)`. The workspace
   copies packed words before any exchange. Call `w.check()` while
   Pending. Arming gates the selected port, programs PHY controls
   with zero in W1C lanes, then sets and verifies PMT_CTRL. Sticky
   reasons survive. Enabling a retained packet flag can raise INT8
   immediately. Observe and service old events before rearming.
   [Sleep and wake](#power-states) are separate operations.
5. After startup, `startObserve(phy, deadlineUs, miPolls, csrPolls)`
   samples PMT_CTRL, PHY mode, mask, WUCSR and filter A. Its final
   read **consumes all primary PHY 29 flags**. Save the result. Bits
   9, 8, 7 and 4 indicate link up, WoL, energy and link down. WUCSR
   bits 7 to 4 distinguish address, filter, magic and broadcast.
   Samples are sequential. Acquisition alone can set ENERGYON.
6. On the same workspace call
   `startAcknowledge(deadlineUs, miPolls, csrPolls)` once. Startup,
   reset or another management access to that PHY invalidates the
   saved observation. Signal quality preparation accesses both PHYs.
   An admitted acknowledgement uses up the sample even if its deadline
   prevents the first exchange. The driver masks serviced INT7 until
   explicit rearm. It clears saved filter and packet flags, checks for
   remaining causes and clears the selected port's PMT status only
   if it was set in the sample. It reads back PMT to detect a status
   bit held high by a new event. PHY 29 is left for the
   next observation. Clear host `irq::power` last after servicing
   both ports. Identical repeated causes may coalesce before W1C.
   Check again before sleep. Never infer retention from WoL Configured.

At most three exchanges per call. For MI limit M >= 2 and CSR limit
C >= 1, use R = (39 + M)(3 + C) for a direct read, U = (50 + 2M)(3 + C)
for a direct update, P = (120 + 7M)(3 + C) for a PCS read and
W = (118 + 7M)(3 + C) for a PCS write. Each includes a fresh claim
and verified restoration. Maximum totals are 5 + R + 3U + 16W for
arming, 1 + 3R + 2P for observation and 4 + R + U + 2W + 2P for
acknowledgement. Limits that risk cumulative byte overflow are refused.
All steps share an absolute deadline and reserve the remaining minimum
wire time. See [source review and vectors](reports/prompt_49.md).

## Power states

Build both the library and client with `LAN925X_ENABLE_POWER=1` for
four-wire SPI or compatible HBI and an external EEPROM. It defaults to off.
The [source comparison](reports/prompt_48.md) covers all three chips.
This path is bench-unverified. The caller owns rails, reset, clocks,
network coordination, isolation and the decision to sleep. Keep the port
exclusive, including across steps, and exclude autonomous resets and other
writers. Use one controller per device. The free probe has no knowledge
of a controller's power state.

After startup, use `Controller::Power power(controller)`. After any
start, schedule the **same workspace's** `check()` while pending. Every
operation has one absolute deadline in microseconds. A successful
selection, PHY command or wake never initiates sleep.

1. Choose a `SleepRequest` and call `power.startSelect(request, deadlineUs)`.
   It sets PM_MODE and PM_WAKE together. D0 with manual wake cancels the
   selection. D1 and D2 allow either wake choice. D3 requires manual
   wake and, on LAN9253/54, explicit `allowClockStop` because other devices
   may use [CLK_25](hardware.md#oscillator-and-reset).
2. Arrange wake detection and notification separately if needed. Finish
   packet processing, disable receivers, drain traffic and resolve buffer
   ownership with the stack. For D3 first put **both** integrated PHYs
   into general power-down. Exclude PHY tests and all automatic changes.
3. Call `power.startSleep(request, deadlineUs, miPolls, csrPolls)` with
   the same selection. For D3 the driver reads Basic Control on A and B
   under separate [MI claims](#mii-management). It then checks PMT_CTRL
   including READY and the selected mode and wake bit. On compatibility
   SPI and HBI it also checks CSR idle and both FIFO directions. Direct SPI has
   no indirect engines to poll. D1/D2 use the same host checks. The final write sets
   PM_SLEEP_EN without changing PM_MODE. There is no confirming read.
   Keep the controller closed even if an event may have woken the chip.
4. Call `power.startWake(deadlineUs, pollsPerPhase)` to return to D0.
   SPI discards the first BYTE_TEST read. HBI instead sends one ignored
   write strobe to BYTE_TEST (52 p. 46, 53/54 p. 55). Indexed HBI reserves
   pair 2 for this strobe. The sleep write first spends U extra cycles
   selecting BYTE_TEST in that pair using its own HBI_CFG order. This
   avoids writing any pointer while asleep. Resume polling with a read,
   starting at index 0 on indexed HBI. Poll BYTE_TEST until the signature
   matches, then poll HW_CFG for READY. The
   earlier of the supplied deadline and 2 ms from entry limits wake.
   This is the documented normal wake interval, with no guaranteed
   recovery if the oscillator or host interface fails. Only a separate
   successful [startup](#compatibility-startup) restores ordinary access.

For one integrated PHY use
`mi.startPhyPowerDown(phy, down, deadlineUs, miPolls, csrPolls)` on a
`Controller::Mii` workspace. Require MI link detection off and enhanced
detection off for that port. Reject loopback, collision test, active
reset or restart. Preserve speed, duplex and auto-negotiation and write
only on a change. Clearing bit 11 resets that transceiver without
reloading its registers. Recheck link and peer state before traffic.
Chip wake alone leaves the PHY settings intact. A possible PHY power
change invalidates [signal quality](#signal-quality) preparation and
both captures. It leaves the test masks in place. A request that finds
the desired state and skips the write preserves the captures.

To stop only the EtherCAT core, first establish a quiescent state
that can safely resume. `power.startCoreDisable(true, deadlineUs)`
checks readiness and any indirect engines, sends two consecutive ECAT_DIS writes
and verifies the result. The block retains state. Use
`power.startCoreDisable(false, deadlineUs)` to clear the bit and the
sequence counter, verify and close for fresh startup. The controller
blocks discovery and ordinary traffic across a possible clock stop.
PMT_CTRL writes preserve LED and PME settings and send zero for status,
READY and reserved bits.

| Operation | Maximum exchanges |
| --- | ---: |
| Select | 2 |
| PHY power change | `(51 + 2*M) * (3 + C)` |
| D1 or D2 entry | 5 |
| D3 entry | `2 * (40 + M) * (3 + C) + 5` |
| Wake | `1 + 2 * pollsPerPhase` |
| Core disable or enable | 7 or 3 |

On direct SPI, D1 and D2 entry take two exchanges, D3 entry takes
at most `2 * (40 + M) + 2` and core disable takes four. The other
bounds follow the [group rules](#grouped-direct-operations).

M is at least two MI polls and C at least one CSR poll. Start takes at
most two exchanges, check at most four at the D3 claim boundary, three
for other MI steps and one for host steps. Keep the latest `PowerResult`.
Its detail totals span the request. `phy` holds the most recent D3 claim
with its own progress. `control` is the latest usable PMT_CTRL sample.
`first` and `second` describe write delivery. Only core clock changes
include readback. After the first possible clock write,
`writePossiblyCommitted` stays set until verification succeeds.
A refusal before CS on the second PHY or first host check still follows
earlier traffic in the same D3 request. Apply the [recovery rules](#recovery)
on failure or abandonment.

## PHY maintenance

Enable `LAN925X_ENABLE_PHY_MAINTENANCE` on both sides of the library
boundary. Isolate the chosen integrated port and coordinate the link
partner, traffic, reset generation and exclusive PDI ownership first.
The [MII rules](#mii-management) apply. The caller supplies the medium
and current link state. Check the [straps and connector routing](hardware.md#port-and-strap-review)
independently. A third external PHY has no maintenance path.

```cpp
using namespace lan925x;
Controller::Mii mi(controller);
PhyMaintenanceRequest tx{MiiPhy::A, ExternalPhy::Medium::Copper,
                         PhyLink::Down, PhyAction::TdrTx};
auto result = mi.startMaintenance(tx, deadlineUs, 32, 8, 3);
```

While pending, schedule `mi.check()` under the original absolute
deadline. For either loopback, pause after the pending result with
`maintenance->testActive`. Use the caller's independent test equipment
during that interval. The next check begins restoration. A successful
loopback operation verifies the mode and its restoration. It cannot
verify returned packets. Never abandon the workspace to end a test.

The driver checks MI link detection at 0510 bit 2, all-port and
selected-port enhanced detection at 0141 and readiness and physical
link at 0110 before claiming MI. It rejects active detection for that
port even with fixed-mode straps. In mode 11 PHY A uses port 2.
PHY B always uses port 1. Exclude changes between samples. First-load
detection settings can survive a manual EEPROM reload. The driver
checks PHY 18 for address and LAN9252 fiber mode. It leaves MODE untouched
and rejects reserved MODE 101 and power-down MODE 110 before any PHY
write. It also refuses busy control or TDR, power-down, collision test and
existing loopback. Loopback and TDR require energy detect power-down off.
LAN9252 fiber allows only soft reset, forced 100 full and near-end 100.

| Action | Behavior |
| --- | --- |
| `SoftReset` | Write Basic Control bit 15 once and poll for self-clear. NASR fields survive. Expect loss of other settings and interrupt evidence. Recheck the PHY before service. |
| `Restart` | Enable and restart autonegotiation with 100 full selected. Wait for bit 9 to clear. Check negotiation and link separately. |
| `Force10Half`, `Force10Full`, `Force100Half`, `Force100Full` | Leave the selected speed and duplex in effect with negotiation off. Only 100 full applies to EtherCAT. |
| `Near10`, `Near100` | Require down. Force full duplex and enable internal loopback with the transmitter disabled. |
| `Connector10`, `Connector100` | Require down. Force full duplex with internal loopback clear. The caller provides the correctly wired external loop and checks the physical path. |
| `TdrTx`, `TdrRx` | Require down. Select manual MDI or MDIX in 27, force 100 full in 0 and verify both. Recheck the link before starting 25 once. Keep its filter setting. Test each pair separately. |
| `MatchedLength` | Require `Up100`. Bracket the PHY 28 sample with speed checks in 31, requiring Autodone when negotiating. Check link again. No PHY writes. |

Supply zero for `value` above. The following explicit updates take one
complete setting, verify it and leave it in place. None restarts AN.

| Action | Input |
| --- | --- |
| `Advertisement` | PHY 4 under 0xADFF with selector 1. Leave extended next page clear. EtherCAT uses only 100 full and no pause. |
| `NextPage` | PHY 7 under 0xB7FF. Toggle is read-only. |
| `TdrPattern` | All 16 bits of PHY 24, including delay and both patterns. Account for the programmed line break in the deadline. |
| `Crossover` | PHY 27 under 0xE800 including SQE disable. Never set both AMDIXEN and AMDIXSTATE. LAN9252 retains FEFI. |
| `LinkDefaults` | LAN9253/54 only. Input bits 0 and 1 disable AN and Auto-MDIX respectively for this PHY in HW_CFG. Preserve the other PHY and LED polarity. With detection off the standard PHY controls can override these defaults. |

On success inspect `result.maintenance`. For TDR, `faultType` is 0 for
inconclusive, 1 for short, 2 for open and 3 for match. Only a short
or open supplies `distance`, an electrical count. An unchanged sticky
completion on the very first poll returns `NotReady` after restoration.
For matched length use the four-bit `matchedLength` code. Neither code
is a distance in metres. See [KB 000014918](hardware.md#documentation-conflicts-and-errata)
and [bench 75](prompts/94_case-75-phy-capture.md). The successful `data` word is
the sampled control, TDR or length register, or the verified setting
(the two input bits for `LinkDefaults`).

Loopback restores Basic Control. TDR restores Basic Control and the
indication settings, leaving the new diagnostic status in 25.
If the completed sample shows a changed filter bit, the driver still
restores 0 and 27. It returns `CleanupError` with `restoreRequired` set
and withholds the result. It never writes 25 again to repair the filter.
`settingsRestored` confirms PHY readback. `result.restored` independently
confirms ESC staging. If the final staging restore or release of the MI
claim fails, `releaseFailure` holds that code. An earlier refusal stays in
`detail.code`. Keep the saved fields and individual write effects on
failure. A timeout, conflicting state or interrupted command can leave
`restoreRequired` set. Follow [recovery](#recovery).

Start takes at most two exchanges and check at most three. For PHY polls
P ≥ 1, MI polls M ≥ 2 and CSR polls C ≥ 1, budget at most
`(34 + (9 + P) * (14 + M) + 5 * (12 + M)) * (3 + C)` exchanges for
any action. This covers the TDR path with guarded reads, writes and
cleanup. Each plan checks its own 32-bit wire count at nine bytes per
exchange. A paused test still consumes deadline time.

## Extended PHY registers

Enable `LAN925X_ENABLE_PHY_MMD` consistently for the library and consumer.
Use [the same MII workspace](#mii-management) after startup. Select A or B
and exclude other management users until release. Both PHYs have their own
address latch. Even a non-consuming MMD access replaces its prior selection.

```cpp
using namespace lan925x;
Controller::Mii mi(controller);
auto result = mi.startMmdRead(MiiPhy::B, {MmdDevice::Vendor1, 8}, deadlineUs, 8, 3);
while (result.detail.code == OperationCode::Pending) result = mi.check();
```

The table uses decimal device numbers and indices. A selector contains the device and index.
The operation determines rights. Only address mode and data mode without
increment are used. See [the source audit](reports/prompt_45.md).

| Device | All three parts | Additional LAN9253/54 fields |
| --- | --- | --- |
| `Pcs` (3) | Presence 5, 6 | Capability 20. Use only `startConsumeWakeErrors` for 22, which saturates at 65535 and clears on read. |
| `AutoNegotiation` (7) | Presence 5, 6 | Local advertisement 60 and partner advertisement 61 |
| `Vendor1` (30) | Presence 5, 6 and device status 8 | Use the separate [signal quality operations](#signal-quality). |

`startEdpdRead` reads PHY register 16. `startEdpdUpdate` takes a nonzero
mask within `0xFC0B` and a value inside that mask. It preserves unrelated
writable fields, writes reserved bits as zero and requires independent
mode (bit 3) with TX NLP (bit 15). It does not enter power down.

**EtherCAT does not use Energy Efficient Ethernet.** Only on an isolated
LAN9253/54 link, also enable `LAN925X_ENABLE_PHY_EEE_WRITE`. Call
`startEeeEnable` with true first. After success, `startEeeAdvertisement`
with true reads register 16 under a new claim and requires bit 2 before
setting 7.60 bit 1. Neither operation restarts negotiation. Withdraw the
advertisement with false before disabling EEE. Withdrawal also works when
EEE is already disabled. Verify both fields after changes. Configuration
policy, quiescing the link and restoring prior settings belong to the caller.

Each request has one absolute deadline. With M polls per MI command
(minimum two) and C per CSR (minimum one), reserve the following exchanges.

| Call | Maximum exchanges |
| --- | --- |
| MMD read or wake error consumption | `(120 + 7*M) * (3 + C)` |
| Advertisement change | `(132 + 8*M) * (3 + C)` |
| EDPD read | `(39 + M) * (3 + C)` |
| EDPD update or EEE enable change | `(50 + 2*M) * (3 + C)` |

Each start uses at most two exchanges and each check at most three.
The driver writes and checks PHY 13 in address mode, PHY 14 with the
index, then PHY 13 in data mode. The final access uses PHY 14 once.
Readback cannot exclude interference between samples. Stop on any
observed loss and follow [recovery](#recovery). Address readback,
device 30 access and EEE behavior remain bench-unverified until
[case 77](prompts/94_case-77-wake-capture.md).

`MiiResult::mmd` holds the selector and MI effects indexed by
`MmdPhase`. For indirect requests `read` and `write` cover only the
final transfer. Poll counts and statuses refer to the latest command
of each direction. `restored` verifies ESC 0x0512 through 0x0515 only. Never reuse
the PHY selection, including after success. No data is published until
verified release.

## Signal quality

Enable `LAN925X_ENABLE_SIGNAL_QUALITY` consistently for the library and
consumer to work with LAN9253/54 signal quality fields. It defaults to
off and works independently of the generic MMD option.
The [test register address and reset behavior](hardware.md#documentation-conflicts-and-errata)
remain unconfirmed. The entire feature is bench-unverified until
[case 75](prompts/94_case-75-phy-capture.md).

`SignalQualitySettings::enabledWord()` checks both filters, both scales
and all seven thresholds before returning the final square-mode
configuration word. An empty result means at least one field exceeds
its width. Thresholds are in SQI 1 through 7 order. They occupy separate
registers and take effect with the filter and scale settings when
enable rises from zero. The reset default already has enable high.

On an isolated link call `Controller::Mii::startSignalQualityPreparation`
with the confirmed direct PHY_TSTWRITE register, settings, absolute
deadline and MI and CSR poll limits. No address is known from the
data sheets. The driver refuses a missing declaration, a collision with
table 10-12 or direct register 20, and LAN9252 before CS. Exclude all
other management users of both PHYs. Keep checking with `check()`
while pending. One claim covers the five paired writes in A then B
order. The driver then disables SQI, programs seven thresholds and
enables square mode on B, followed by the same settings on A.

Exclude autonomous resets on **both** PHYs from preparation through
the last read, including between MI claims. With fixed 100 Mbps full
duplex, enhanced link detection can soft-reset a PHY on receive
errors (DS00003421B p. 272, DS00003422B p. 293, §11.11.6). Check the
loaded detection settings and fixed-mode straps before the test.
The driver cannot detect such a reset from a saved preparation flag.
On suspicion, discard the readings, advance the reset generation and
follow [recovery](#recovery). Keep both test masks until reset is known.

After successful preparation, call `startSignalQualityCapture` on
`MiiPhy::A` or `B`. This writes 0x8000 to MMD 30.21 and starts a new
worst-value interval on that PHY. Once capture succeeds, call
`startSignalQualityRead` for the same PHY. Each start takes the PHY,
one absolute deadline in microseconds and MI and CSR poll limits.
Finish each operation with `check()` while pending. Exclude other
management users throughout. Repeated reads return the latched words
until another capture. The driver neither waits for the filter to settle
nor triggers a new capture for a not-ready peak.

Allow at most two exchanges for start and three per check. With M MI
polls (minimum two) and C CSR polls (minimum one), reserve the following
counts including selector checks, restoration and release.

| Operation | Maximum exchanges |
| --- | --- |
| Prepare both PHYs | `(1808 + 136*M) * (3 + C)` |
| Capture one PHY | `(118 + 7*M) * (3 + C)` |
| Read five words | `(488 + 35*M) * (3 + C)` |

`MiiResult::signal->completed` counts completed MI commands across both
PHYs. At a PHY switch, the target and register identify the upcoming
transfer. Its command effects and poll history start empty even if
the selector write fails. MMD progress refers to the current or last
indirect word on that PHY. On a successful read,
`result.signal->sample` holds all five words after verified release.
`result.data` stays empty on this multiword path. A successful command
cannot verify the undocumented test bus wiring.

`controller.signalQualityState()` reports the last known state without
I/O. Bit 0 denotes A and bit 1 denotes B in each mask. `touched` starts
at the first possible test write on each PHY. `testMode` starts at the
possible second rising edge. Retain the binding and assume test mode
persists. `captured` identifies channels with a usable capture in this
preparation. Reset of either PHY or a new startup invalidates preparation
and both captures. Startup alone retains `touched` and `testMode`.
Reset every touched PHY before another preparation, including after
an interrupted sequence. See [recovery](#recovery).

`SignalQuality` preserves the five captured words at MMD 30 indices
16 through 20, including the mean slicer error. Use `current()` and
`worst()` to decode each set. Check `mseValid` before using the nine-bit
MSE and `peakStatus` before using the peak code. The SQI index has no
validity flag. The worst fields cover the interval since the preceding
capture under the [register interpretation](reports/prompt_47.md).

## PHY observations

Start with `Controller::PhyPorts ports(controller)` after startup. Call
`ports.startSnapshot(deadlineUs, csrPolls)`, then `ports.check()` while
pending. Only success supplies a snapshot. Keep its generation. The
samples are sequential and the master can clear counts between them.
This operation makes no MI claim and writes no ESC or PHY field.
Each indirect read still writes host CSR CMD and can reload the PDI
watchdog. Use [the port straps](hardware.md#port-and-strap-review) to
match ESC indices to connectors. A routed MII port does not prove that
an external PHY is fitted.

1. Check the descriptor against the startup mode. Use only indices
   below `portCount`. Read the single processing error byte at 030C.
2. In ascending port order, read each RX word (invalid frames low,
   receive errors high), forwarded errors and lost links. Every byte
   saturates independently at 255. Only open ports in Auto or Auto-Close
   count lost links.
3. Read 0510. With bit 2 clear the optional `status` bytes are absent.
   Otherwise read 0518 through the last present port and recheck bit 2.
   A change invalidates the snapshot. Bits 0 and 1 report physical and
   qualified link respectively. Bits 2 and 4 indicate link inhibition
   and partner error. Bit 3 latches a read error. The description of
   bit 5 reports a configuration update despite its lost-link heading.
   Use 0310+n for the lost-link count.

For P present ports and C CSR polls, allow `(4 + 4*P) * (3 + C)`
exchanges, at most two per call. With detection off the snapshot takes
at most `(3 + 3*P) * (3 + C)`. Admission reserves the longer path.

### Read a PHY deliberately

Use [MII management](#mii-management) for one register at a time. Even
an ordinary PHY read changes the management claim, selectors and DATA.
Pair only successful samples of the same PHY and generation. Retain the
first result even when a subsequent operation fails.

| Evidence | Operation and interpretation |
| --- | --- |
| Identity | Read 2 and 3 into `PhyIdentity{msb, lsb}`. The identifier, model and revision are writable observations. |
| Link | `startConsumeLink` reads 1 once. If a second observation is needed, retain both in `PhyLinkEvidence{first, current}`. Link latches low, remote fault and jabber latch high. A drop between calls can also latch the second result low. |
| Partner | Read 5 and 8 for partner pages. `startConsumeExpansion` reads 6, releasing negotiation latches. |
| Speed and duplex | For an integrated PHY pass 31 and optionally 27 to `phyMode`. Check `autoDone` before calling this negotiated. Reserved codes yield unknown speed and absent duplex. XPOL applies only to 10BASE-T. No resolved MDI crossover is documented. Both results are absent at 100 Mb/s. |
| Symbol errors | Read integrated 26. The 16-bit count wraps and survives reads. It counts erroneous 100BASE-TX packets at most once each and includes invalid idle symbols. It stops at 10 Mb/s and clears on PHY reset. |
| Interrupts | `startConsumeInterrupts` reads integrated 29. In primary mode this clears flags. Use `startInterruptMask` to update selected enables in 30 bits 9 through 1 under one claim. |

In primary mode reading 1 can also release link-down and remote-fault
interrupts. Reading 6 can release page-received and parallel-detection
interrupts. The ESC can poll the same PHY while MI detection is active.
One clean result cannot rule out a flap. Check [the interrupt notes](reference/register-catalog.md#side-effects-to-account-for)
before consuming any evidence.

At power-up, ENERGYON and interrupt flag 29.7 can both be high during
acquisition. If using ENERGYON interrupts, clear enable 30.7 during
service with `startInterruptMask(phy, 0x80, 0, deadlineUs, miPolls, csrPolls)`.
Otherwise cable removal can cause a delayed 256 ms assertion. See
note 3 on 52 p. 130, 53 p. 189 and 54 p. 210. The caller schedules
service and decides when to enable the source again.

The separate `LAN925X_ENABLE_PHY_ID_WRITE` option adds
`startWriteIdentity(phy, number, value, deadlineUs, miPolls, csrPolls)`.
Only integrated registers 2 and 3 allow this explicit full-word
replacement (52 pp. 148–149, 53 pp. 210–211, 54 pp. 231–232).
Save both original words first and coordinate with every reader.
Two updates can expose a mixed identifier. This operation checks
the selection, stages the supplied word and issues one WRITE without
a PHY READ. Allow `(42 + M) * (3 + C)` exchanges. Check the word
independently after success or recovery. A reset can restore the
silicon default. Never derive the device or board declaration from
these words. Ordinary `startWrite` still refuses both registers.

The optional `LAN925X_ENABLE_PHY_ALTINT` build adds integrated
`startAlternateInterrupts` and `startInterruptRecheck`. The first
updates 17 bit 6 while preserving bit 13. Remove selected sources before
requesting a recheck. The second reads 17, requires ALTINT, then selects
29 and writes the requested ones in bits 9 through 1 without reading 29.
For example, link-down remains asserted while register 1 bit 2 is
low, even after physical recovery if the drop is still latched.
The read effect refers to 17 even after `registerNumber` changes to 29.
Allow `(50 + 2*M) * (3 + C)` and `(51 + 2*M) * (3 + C)` exchanges
respectively. The functional description conflicts with the read-only
flag table. Treat reads as potentially consuming and writes as
bench-unverified until [bench 72](prompts/94_case-72-services-capture.md).

### Clear port latches

**Any write to a PHY Port Status byte can clear bits 3 and 5 on every
port.** Quiesce event sources first and retain all evidence.
`Mii::startClearPortErrors(port, deadlineUs, csrPolls)` checks the live
descriptor and MI detection, claims management and reads all present
status bytes into `beforeClear`. It writes one zero byte to the requested
port only if that port alone has latched evidence. To acknowledge
multiple ports explicitly, `startClearPortBank(deadlineUs, csrPolls)`
writes one byte through 0518. Both skip an empty clear and return
`NotReady` after release. A new peer event after sampling can still be
lost. Neither operation issues a PHY command or changes MI staging.

Allow `(17 + P) * (3 + C)` exchanges and at most three per call,
including ownership checks and verified release. `portClear` reports
CSR progress only. A later observation may already reflect a new event.
See the [recovery table](#recovery).

## Passive diagnostics

After SPI startup, give one pass exclusive use of the controller.
The caller supplies one absolute deadline and a nonzero CSR poll limit.

```cpp
lan925x::Controller::Diagnostics work(controller);
auto result = work.startSnapshot(deadlineUs, csrPolls);
while (result.detail.code == lan925x::OperationCode::Pending) {
    result = work.check();
}
const auto& snapshot = result.snapshot;
const auto error = snapshot.pdiError();
```

Each call uses at most two exchanges. The whole pass uses two host reads
and at most `F * (csrPolls + 3)` exchanges for F core fields. F is 28
on a two-port LAN9252 and 29 on a two-port LAN9253/54. Add three for a
third port. The loaded descriptor must agree with the startup straps.
On direct SPI this takes exactly F + 2 exchanges. Admission reserves
every field, including one poll each on compatibility SPI. Allow extra
time for BUSY, scheduling and transport overhead.

| Slots in `snapshot.samples` | Read order |
| --- | --- |
| 0–1 | Host ID_REV, INT_STS |
| 2–3 | Loaded PDI, first DL Status |
| 4–11 | Type, revision, build, FMMUs, SyncManagers, RAM KiB, port descriptor, feature word |
| 12–14 | Product ID low then high DWORD, Vendor ID low DWORD |
| 15–16 | AL Status and Status Code |
| 17–20 | ECAT mask and request, AL mask and request |
| 21–23 | Processing errors, PDI error count, PDI error code where implemented |
| 24–32 | RX word, forwarded errors and lost links for each present ESC port in order |
| 33 | Final DL Status |

Use the terminal result. During `Pending`, `index` selects the field in
progress or the next field. On return it identifies the last field reached.
Each sample gives its address space, offset, width and raw value including
reserved bits. Interpret only documented bits. `Unavailable` skips a
missing port or the reserved code on LAN9252. `Unread` marks a field
the pass never reached. `Failed` has no usable reply. A successful pass
leaves the sampled slots `Observed`. On interruption or a contradiction
with startup, completed observations become `Stale`, including any
contradictory value. A rejected start supplies no capture.

Keep the device and generation with cached results. A copy cannot detect
a later reset. Compare its generation before use. The application sets
age limits and interprets changes. Neither matching DL samples nor a
successful pass proves the values were simultaneous. The network can
clear a counter between reads and a new error can replace a code even
at saturation. See [PDI error layouts](reference/registers.md#side-effects-and-diagnostics).

**Every core read can restart the PDI watchdog**, even with a lost reply.
The PDI byte precedes the first DL sample. Neither DL sample proves the
watchdog state before capture. The pass writes only host CSR commands.
It skips AL Control, manager activation and buffers, process watchdog
status, SYNC status and timestamp latches. DL and AL Status clear their
network events on ECAT reads. These PDI reads leave those events pending.
Keep [PHY reads](#read-a-phy-deliberately) separate.

On failure preserve `detail` and `lastCommand`. Follow [recovery](#recovery)
for CS, outstanding CSR commands and lost access. A possible write here
refers to CMD. Discard its DATA and never replay the launch to find out
whether it completed. Only a fresh startup can restore revoked access.

## User RAM

After compatibility or direct startup use a byte index from 0 through 127, relative
to core `0x0F80`. Choose width 1, 2 or 4 and align the index to that width.
The whole value must fit below `0x1000`. These checks apply equally to
LAN9252, LAN9253 and LAN9254. The [manuals](reference/README.md) on
pp. 293, 364 and 386 give both EtherCAT and the PDI write access.
Initial contents are undefined. Coordinate ownership and initialize
the assigned bytes before interpreting them.

```cpp
// The caller assigned bytes 2 and 3 and excluded other writers.
auto sent = controller.writeUserRam(2, 2, 0x1234, deadlineUs, 3);
if (sent.detail.code == lan925x::OperationCode::Success) {
    auto sample = controller.readUserRam(2, 2, deadlineUs, 3);
    // Only a successful read supplies sample.value.
}
```

The optional last write argument selects a nonzero mask within the width.
Supply the new bits in place with all other bits zero. For example, value
`0x0050` under mask `0x00F0` changes the initialized word above to `0x1254`.
A partial mask performs one read and one write under continuous ownership.
It cannot prevent an EtherCAT writer from changing the value between
commands. Full replacement skips the read. No other selector accepts
this operation. Writes return no value. Inspect `target` for the core span,
`mask` for the requested bits and `detail` for physical progress.

Use `Controller::UserRam` with `startRead` or `startWrite` and the same
arguments for stepped access. Call `check()` only while Pending. Keep the
controller and exclusive bus ownership across all steps.
On compatibility SPI each call uses at most three exchanges. One command
with a nonzero poll limit N takes at most N + 3 exchanges. A partial write takes at most 2(N + 3) under one
absolute deadline. It yields between reading DATA and checking idle again.

On direct SPI, one read or full replacement uses one exchange.
A partial mask uses two, yielding after FASTREAD with the binding held.
Writes use `OperationPhase::DirectWrite` and the same
[post-write wait](#direct-ram-transfers) as process RAM. A failed
command can have changed some or all of the requested bytes.

On direct SPI with verified interrupt output enabled, each successful
User RAM exchange reports its own `earlyAlEvents`. FASTREAD
also reports `earlyStatus` during the dummy byte. A stepped masked write
returns both observations with `Pending`, then a fresh address sample
on successful WRITE. The blocking call returns only the final step.
Failed steps publish neither sample.

On compatibility SPI the [write sequence](reference/registers.md#indirect-core-registers)
checks idle, stages the low DATA bits, launches CMD once and polls for
matching completion. A busy engine at entry leaves a prior command
outstanding and DATA untouched. On a failed `CsrStage`, a possible write
refers only to system DATA. A confirmed refusal before CMD means no new
core command. Once a write might have launched, retain both
`writePossiblyCommitted` and `csrCommandOutstanding` until a matching
BUSY-clear reply passes the time and generation checks. A failed or
abandoned operation after possible traffic closes access. If
`busNotReleased` is set, restore CS and exclusive ownership before any
more traffic. Resolve the engine or reset and repeat startup before
verifying RAM. Never replay a possible write automatically.

## Resets

After [compatibility startup](#compatibility-startup) or
[direct startup](#direct-startup), check the
[reset net and straps](hardware.md#oscillator-and-reset) before requesting
a reset. A chip reset drives RST# low for **at least 80 ms**. It can reset
the MCU as well. Keep outputs inhibited as required by the product.

```cpp
lan925x::Controller::Reset reset(controller);
auto result = reset.start(lan925x::ResetScope::Digital, deadlineUs, 8);
// Keep reset and result alive. In each later service slot, while Pending,
// schedule no earlier than checkAfterUs when that timestamp is present.
if (result.detail.code == lan925x::OperationCode::Pending) {
    result = reset.check();
}
```

Start checks BYTE_TEST and READY once each. A sleeping part can ignore
the first access, so a failed check ends the request before any write.
Keep the chip awake and the port exclusive across calls. Report any
intervening power or ownership change through the generation. Start
uses at most two exchanges. Each check uses at most three. Choose a
nonzero poll limit N for each phase and one exclusive deadline covering
wire time, reset, scheduling and cleanup. No call sleeps.

| `ResetScope` | Request and completion | Maximum exchanges |
| --- | --- | --- |
| `Chip` | Three separate core byte writes to PDI 0041. Wait for host recovery as described below. | 12 + 4N on compatibility SPI or HBI, 6 + 2N on direct SPI |
| `Digital`, `EtherCatCore` | One RESET_CTL write with bit 0 or 6. Poll BYTE_TEST then HW_CFG.READY. Allow for an ignored first read. | 3 + 2N |
| `PhyA`, `PhyB` | Read RESET_CTL, write bit 1 or 2 once if idle, then poll that bit until clear. Allow at least 102 µs for the PHY hold. | 4 + N |
| `Network`, unknown values | Refused before CS. Only EtherCAT may write 0040. | 0 |

For `Chip`, send `52 45 53` (hex) in three consecutive core commands.
On compatibility SPI and HBI each gets a separate idle check, DATA stage and
CMD launch. Only the first two get matching completion polls. Microchip
SPI `0x82` uses three separate four-byte frames with a posted write wait
after each. It uses `31F8` for RESET_CTL in the other scopes.
After the third launch use `checkAfterUs` to schedule the first recovery
read at least 80 ms after the CS edge of the last key. It includes one
extra microsecond because the observed time can lag that edge. Calling
early takes no CS and the Nth early call ends with `NotReady`. On SPI
the first BYTE_TEST transaction supplies a CS rise. A live signature on
that very first read could mean the last command stalled, so the SPI
operation ends with `Invalidated`. HBI can return a live signature
immediately after initialization. In that case proceed to READY.
Otherwise poll BYTE_TEST then READY. Both compatible transports report
the outstanding CSR command on failed chip recovery. This test needs
[bench verification](prompts/94_case-73-load-recovery.md). Successful recovery
shows host responsiveness. It cannot prove the pulse width, strap levels
or loaded image.

Inspect `key`, `lastCommand` and `sample` for the current byte, reliable
CMD observation and current recovery word. `straps` describes the
[expected sampling](reference/registers.md#reset-scopes). Chip reset
resamples all straps except XTAL_MODE and CLK_25_EN on LAN9253/54.
All RESET_CTL scopes leave straps alone. Chip, core and digital reset
reload the external EEPROM. Digital reset preserves system NASR bits.
PHY reset affects only the selected PHY, including its NASR bits, and
preserves host readiness on success. It does not reload the PHY strap
settings. Reconfigure the PHY as needed and verify
[Wake-on-LAN settings](reference/registers.md#reset-scopes) before use.
PHY Basic Control soft reset has different effects and belongs to PHY
management.

The PHY request checks RESET_CTL immediately before the write in the
same call. An asserted target bit means the chip would ignore that write.
The call returns `Busy` with the sampled word and no write. The other
PHY's bit is independent. A digital or core reset bit during the
initial read or a poll invalidates the generation. Advance it before
restarting. A clear bit returns `Invalidated` if less than 102 µs
elapsed from write admission to poll completion. Delays before
admission or after completion cannot satisfy the hold. This check can
reject an impossible result but cannot measure the physical pulse.
All PHY status reads use `ResetPoll`. Failures
after a possible write retain `writePossiblyCommitted`.

Chip, core and digital requests close access before the first exchange.
Only the active reset may continue. After its last call or abandonment,
resolve [open conditions](#recovery), advance the generation and run a
new startup. A wholly unstarted refusal that preserved readiness needs
no generation change. The controller rejects discovery in a revoked
generation before CS. A changed generation during the operation ends it
at the next observation. Never resume a previous command or key.

## Integrating a measurement node

Only a fitted controller on an enabled product needs an ESC binding. Omitting
it removes the library and stack dependency. Other devices can still require
the SPI service. A fitted node can use EtherCAT as its only machine connection.
It can also publish data gathered by another service. The ESC owner takes
complete snapshots without waiting for a conversion or another fieldbus.
Wake it on ESC notifications and deadlines even when there is no local ADC.

The [offline consumer](../examples/README.md) builds the same calculation
via a library target, a source snapshot or an ESP-IDF component. Its simulated
source supplies 112 bytes in two local copies. The example tests publication
under a single owner. Real firmware must synchronize readers, retain the
original sample time, time basis, uncertainty, configuration and calibration
generation, and handle expiry independently of link health.

## Driver contract

Validate a declared profile without traffic. Then [identify the host interface
and verify the loaded configuration](spi.md#cold-start-and-register-spaces).
Keep a separate readiness state per instance. Reset or bus invalidation closes
access and invalidates outstanding work. Only a fresh validation can reopen it.

One application-owned service serializes SPI per bus. Give it borrowed
buffers, monotonic time and an absolute deadline. An interrupt handler records
a wakeup. The service reads pending events in task context and rechecks after
clearing them. Bound every poll, FIFO chunk, retry and recovery action. One
physical SPI command holds CS throughout. Preserve logical operation ownership
across commands so another caller cannot replace an outstanding CSR request.

| Limit | What the driver and adapter must agree on |
| --- | --- |
| One synchronous call | Exact full-duplex byte count, caller-owned TX and RX, maximum bytes per call and remaining time. No retained buffers, grant or hidden retry. |
| One physical command | Include opcode, address, length, dummy and edge bytes as applicable. If several calls are needed, prove continuous CS and allowed inter-call timing. Otherwise use a legal shorter command or reject before CS. |
| Complete operation | Preflight the full range and known limits. Include arbitration, polls, every command, completion and cleanup. Bound both elapsed time and work even if the clock stalls. |

For example, a 64-byte call limit cannot carry 64 data bytes plus a
three-byte header in one call. The [FIFO credit count](spi.md#indirect-access-on-0x80)
limits data words independently. Dividing a 112-byte array into 64 and 48
bytes does not establish a legal wire sequence. Keep FIFO credits, address
aliases, first and last word handling and direct access timing in the driver.
The adapter supplies only the electrical transaction and timing primitives.
The [ESP32-S3 review](reference/esp-idf.md) traces the SDK waits and
ownership of buffers after a timeout.

Split a chip reset, EEPROM command, PHY management cycle, cable test or
power transition into a start call and a check call. The check call performs
a bounded number of exchanges and returns `Pending` until the operation
ends. The caller decides when to call it again. A blocking wrapper may
combine them for simple firmware and tests.

Report the failed operation, phase, address, actual bytes known, hardware status
and whether a write may already have taken effect. Preserve the underlying
error and any separate cleanup failure. A deadline cannot interrupt a stuck
backend. Require a finite return or an independently bounded recovery path.
Retire transfers before reusing storage. After late completion, short transfer
or uncertain CS release, discard staged reads. The result names what is
still open, for example an unretired transfer, an outstanding CSR command,
an active FIFO engine or a possibly opened buffer. Never retry a
side-effecting operation blindly.

### Recovery

Retain the last result, including after abandonment. While pending,
follow only the pending row. Once the operation ends or is abandoned,
apply **all** matching terminal rows in order. A successful recovery
produces a new result and leaves the old record intact. Only the owner can restore the physical bus.
Set a finite deadline for that work and each new startup. Stop on failure.

| Condition | Only allowed actions and clearance | When to require external reset |
| --- | --- | --- |
| `busNotReleased` | Stop every chip on the bus. Inspect saved results and restore CS inactive and exclusive control within the adapter bound. Invalidate every binding that may have seen unintended clocks or lost ownership. A known unaffected chip may resume only after bus recovery. | If the bus cannot be restored, isolate it and recover the adapter first. Reset any chip whose resulting wire state cannot be established. Chip reset alone cannot release the bus. |
| `parallelResetRequired` | Isolate the port and resolve retirement and release. Discard the partial DWORD, FIFO/image state and any pending command. Reset through the external chip pin, notify `OwnerEvent::ExternalReset` and advance the generation beyond the one observed at the fault. | Keep the binding closed until a new startup. An abort, software reset, power-state change or generation update alone cannot establish the transfer counter. |
| `Pending` with ownership intact | Only the same object's `check()` may issue traffic. Keep its original limits. On abandonment discard the workspace and treat the last outstanding flags as unresolved. | Follow the terminal rows if the operation ends or ownership is lost. |
| Uncertain EQIO or RSTQIO | Restore CS and ownership. Retain the possible write. Do not send further commands in this generation, including RSTQIO. | Use independent reset or power cycle to establish SPI defaults, advance the generation and run startup. |
| Possible SETCFG without both confirmation reads | Restore CS and exclusive ownership. No probe, retry or other command in this generation. Keep the unresolved write on record. | Restore SPI defaults by external reset or power cycle, advance the generation and run a fresh startup. |
| Interrupted wake configuration or acknowledgement | Isolate the pad and peer. Check completed steps, the latest MI claim, consumed flags and both host write effects. Resolve CS, CSR and MI obligations. Revalidate startup and observe both ports again. A lost PHY 29 sample cannot be reconstructed. | Never replay an enable or clear. Reset externally if ownership or routing is unknown. Recheck retained events and configure explicitly before relying on wake. |
| Possible sleep write | Restore CS and ownership. Assume sleep even after a lost reply. Only an explicit bounded wake can precede startup. Never probe for sleep or replay the command. | If wake may have started and fails or is abandoned, or clock or generation is uncertain, reset externally. Notify the controller of external reset or power loss, advance generation and validate startup. Bus loss alone keeps access blocked. |
| Possible ECAT_DIS write | Account for a partial pair. After bus recovery, only an explicit verified enable can clear the counter or restore clocks. Revalidate startup before accessing the core. | Reset externally if block state cannot safely resume or enable cannot be confirmed. Notify and advance generation before startup. |
| Interrupted mode selection or PHY power change | Resolve CS, CSR and MI obligations. After startup verify the PHY control and link or explicitly select a known mode again before deciding whether to sleep. Keep dependent outputs isolated. | Reset externally if ownership or PHY state remains unknown. Never infer that a transceiver reset restored register defaults. |
| Interrupted reset with `writePossiblyCommitted`, or an unfinished PDI key sequence | Stop the sequence. Do not send further keys, poll the final CMD or replay RESET_CTL. Resolve the reset externally, advance generation and start up again. | Require a known external reset or power cycle if a reset request or partial sequence cannot be ruled out or recovery timed out. Respect a possible shared RST# hold first. |
| `csrCommandOutstanding` after ordinary access or MCU reboot | Discard the old operation. With known framing and no possible reset sequence, allow one bounded startup. Its first idle check must see BUSY clear before any new CMD. Discard old DATA. Preserve any possible write or read effect. | If still busy, ownership is unknown, or idle cannot be established, reset externally before another startup. |
| `eepromCommandOutstanding`, `eepromClaimUnresolved` or possible EEPROM controller write | Discard all window bytes. Resolve CS and CSR first. Coordinate with the master to verify command idle and ownership before reuse. Startup alone cannot prove release. A failed stage may affect only CSR DATA. Never replay a claim, command or release to test delivery. | If command completion or ownership cannot be established, isolate and reset externally, advance generation and revalidate startup. Require fresh assignment before another read. |
| Outstanding emulated EEPROM request or uncertain response | Discard the failed response and reconcile any write with caller-owned storage. If only a request was observed, poll again with a fresh deadline and verify the current command. If a data write, acknowledgement or CSR launch is uncertain, restore bus ownership and establish a new reset generation before polling. | After reset, service the new load and observe an idle sample before startup. Discard old FIFO abort permission and never replay an acknowledgement. |
| Possible EEPROM WRITE or RELOAD | Resolve bus, CSR and EEPROM obligations above. Keep affected outputs isolated. Verify the fitted word and image independently after any possible WRITE, including exhausted verification READs with checked release. After possible RELOAD advance generation when the operation ends and verify routing before startup. Never repeat a change to determine delivery. | Use external recovery if the PDI, image or ownership is uncertain. A reset cannot undo a write. Cold cycle for first-load settings. |
| Possible or completed port status clear | Preserve `beforeClear` and account for potential loss across the entire bank. Restore CS, resolve CSR and confirm MI ownership with the master. After startup take a new passive snapshot. Never repeat the clear to test delivery. | Isolate and reset externally if bus or claim state is unknown. A reset cannot recover lost evidence. |
| Interrupted signal quality operation | Isolate both ports. Resolve bus, CSR and MII ownership and inspect the touched mask. Never resume a test write or replay a possible capture. It may have restarted the worst-value interval. Discard failed reads. Bus loss alone preserves the test masks. | A successful selected PHY reset or verified PHY soft reset clears that PHY's test bits. Chip reset or notification of external reset or power loss clears both. Reset externally if ownership is uncertain. Advance generation and revalidate before a fresh start. Test exit remains bench-unverified. |
| Interrupted PHY maintenance | Keep the port isolated. Resolve bus, CSR and MII ownership. Check each possible command, including restoration and HW_CFG. Confirm test idle, generation, current settings and partner state before a new owner-directed change. Never resume a test or replay a trigger. | Reset externally if ownership, mode or test completion cannot be established. Advance generation and revalidate. A PHY soft reset leaves NASR settings in place. |
| Interrupted MMD or EDPD access | Follow MII recovery below. A possible address write can leave a stale PHY selection. Check each MI effect. Reconcile lost counter evidence and verify possible changes to 16 or 7.60 with the peer before a new operation. Never resume at data or repeat a consuming read. | Isolate and reset externally on unknown ownership. Advance generation and revalidate. Reset cannot restore a consumed count. |
| `miiClaimUnresolved`, `miiCommandOutstanding` or interrupted MII access | Resolve CS and CSR first. Coordinate with the master to confirm idle, selectors, data and control before reuse. A failed stage may affect only CSR DATA. Check `writePossiblyCommitted` and the separate MI effects. Verify any possible or completed PHY update and account for lost status or interrupts. Never replay a claim, command, consuming read or release to determine delivery. | If command state or ownership remains unknown, isolate and reset externally, advance generation and revalidate startup. Recheck the external PHY separately. Startup cannot prove release or recover lost events. |
| `writePossiblyCommitted` on direct SPI | Stop, restore CS and account for a partial write on its rising edge. After a failed write the controller waits two fresh ticks before even a probe. Revalidate startup, verify User RAM with competing writers excluded or reconcile the image with the stack. Never replay a possible write. | Reset externally and advance generation if framing or ownership remains unknown. Restore a reliable clock before recovery. |
| `fifoEngineActive` after interruption or abandonment | Restore exclusive control and known framing first. For this binding's launch in the same generation use one bounded `Controller::FifoAbort`. A confirmed idle clears only the engine flag. Revalidate startup before further accesses. Discard partial data, reconcile any buffer or notification with the stack and verify possible writes before deciding on a new transfer. | Reset externally on failed or abandoned abort, unknown ownership (including non-idle entry or unexpected ABORT) or a host reboot that lost track of a possible FIFO operation. Advance generation and revalidate. Neither abort nor reset reverses earlier effects. |
| `bufferPossiblyOpened` or `handshakePossiblyConsumed` | On a successful open span, keep the same session and follow the stack's next approved access. After interruption resolve the engine, discard partial reads and revalidate startup if access was lost. Have the stack reconcile passive manager status, pending events and peer state. Never probe a buffer by repeating the first or last byte. | If the stack cannot restore a known handoff, stop for coordinated reset and remapping. Reset cannot restore a notification. |
| `writePossiblyCommitted` on a FIFO operation | Resolve the engine first. For a read or a write with zero possible payload bytes, account for setup register writes only under this flag. For a payload write the core may hold part of the span and a possible last byte may already have published it. Reconcile with the peer before a new write. Never resend to test delivery. | Reset externally if ownership cannot be recovered. Neither abort nor reset withdraws an image the peer already read. |
| `writePossiblyCommitted` on a host IRQ operation | Keep any test pad isolated. After bus recovery and startup, read back the configuration, enables and causes. Reconcile possibly lost events at their sources. Never repeat an edge, restart or clear to test delivery. The clock workspace retains `previousConfig()` after uncertain writes. Request restoration only after checking the current settings and generation. | If drive or ownership remains unknown, isolate and reset externally. Verify the pin settings again before reconnecting. |
| `writePossiblyCommitted` on a host timer operation | Restore the bus and repeat startup. Read the load, enable, count and pending event with `readTimer`. Account for elapsed ticks and possible event loss. Never replay a load, enable or stop to test delivery. | Reset externally if ownership or framing cannot be established. Discard previous intervals on reset. |
| Possible GPIO or LED write | Isolate affected loads. Restore CS, resolve any outstanding CSR and repeat startup. Inspect the latch, routing and current LED settings with competing writers excluded. DATA staging alone cannot drive a pad. An override may already have expired. Never replay a write to verify it. | Reset externally if ownership or drive state is unknown. Recheck the actual nets and straps before reconnecting. |
| `writePossiblyCommitted` on an AL mask update | Resolve any outstanding command first. A failed stage alone affects DATA. After startup use `EventRegisters::startPoll` to verify 0204 and inspect all causes, including masked work. Keep polling until routing is known. Never repeat the write automatically. | Reset externally if engine ownership cannot be recovered. Recheck the reset mask after startup. |
| `writePossiblyCommitted` after ordinary access | Resolve any outstanding command first. If only DATA staging failed, discard it. After successful startup, verify affected User RAM, station alias, both AL status words or SyncManager PDI Control at +7 through bounded reads with other writers excluded. Only a separate owner decision may initiate another write. | Reset externally if engine ownership cannot be recovered. Reset leaves RAM undefined. Reinitialize assigned bytes before relying on them. |
| Possible or completed SyncManager Activate read without a usable reply | Resolve any outstanding command, start up again and revoke old mappings. Inspect AL events and have the stack reconcile the mapping and repeat level with the peer. Never replay the lost read automatically. | Reset externally if engine ownership cannot be recovered. Reset cannot restore a lost activation change. |
| Possible or completed AL Control read without a usable reply | Resolve any outstanding command, start up again and inspect pending events. The stack must reconcile with the peer. A new request may already occupy the mailbox. Never replay the lost read. | Reset externally if engine ownership cannot be recovered. Reset cannot restore a lost request. |
| Possible or completed process watchdog status read without a usable reply | Resolve any outstanding command and revalidate startup. Preserve the earlier event. Read AL events and the ordinary watchdog snapshot, then reconcile counters and peer activity. Never replay 0440 to check delivery. | Reset externally if engine ownership cannot be recovered. Reset cannot restore the lost event or status. |
| Possible or completed timestamp latch without a usable sample | Discard partial data. Resolve the CSR and bus obligations and revalidate startup. Never resume with the upper word. A later caller request starts a new observation. | Reset externally if ownership or framing cannot be recovered. A reset discards capture history. |
| Possible clock adjustment or SYNC start write | Inhibit dependent outputs. Restore CS, resolve CSR and repeat startup. Staging alone changes DATA. Discard old observations after any possible target write. With the peer verify both halves, configuration, activation and synchronization independently. Never replay a comparison or resume a partial change. | Isolate and reset externally if control or framing remains uncertain. Advance generation and establish the clock reference again. |
| Possible or completed SYNC status read without a usable reply | Resolve bus and CSR obligations, revalidate startup and check AL events. Reconcile any missing pulse with the peer. Never read status again to test delivery. | Reset externally if ownership cannot be recovered. A reset cannot restore a pulse. |
| `writePossiblyCommitted` on a SYNC control write | Inhibit dependent outputs. Resolve bus and CSR obligations, revalidate startup and check routing, activation and both cycles. Staging alone changes DATA. A launched command may already have emitted a pulse. Never replay it automatically. | Reset externally if control or framing remains unknown. Recheck retained PME routing after digital reset. |
| Possible or completed LATCH time read without a usable pair | Record the channel, edge and possible event mask. Resolve bus and CSR obligations, revalidate startup and inspect status and AL events. Discard both halves. Never resume with the high word or replay the low read to test delivery. | Reset externally if ownership cannot be recovered. Reset cannot restore a missed edge. |
| `writePossiblyCommitted` on LATCH configuration | Staging alone affects DATA. After a possible launch, account for changed modes and lost pending flags. Resolve bus and CSR obligations and verify routing, ownership, modes and status after startup before another write. | Reset externally if routing or ownership remains unknown. Recheck retained PME selection after digital reset. |
| Invalidated or uncertain without open flags | Discard stale work. Report the event, restore known board and port settings and use a fresh bounded startup. A probe alone cannot restore access. | Require an external reset if power, framing or reset state remains unknown. |

The synchronous port returns only retired transfers. It cannot raise
`transferNotRetired`. An adapter unable to retire a transfer must isolate
the bus and retain its own storage until retirement before it can serve
this interface. A RAM read can report both FIFO and buffer
obligations. A failed stage or launch can also set `writePossiblyCommitted`
for the system register itself, even on a RAM read. Never replay a command
from the old operation.

On a host-only reboot, regain exclusive CS and establish the previous
interface and power state before discovery. Treat surviving writes as
unconfirmed. Never infer an idle engine from a live host ID. If the MCU
may have restarted during a chip reset or lost a key sequence, establish
a known external reset before startup. Use `controller.notify(event)`
between operations with `OwnerEvent::PowerLoss`, `ExternalReset` or
`BusLoss`. This closes the binding without I/O. Advance generation on
each event even when busy and notification returns false. External pin
control, delays, power cycling and any decision to try again stay with
the owner.

At application level tag images with a sequence, sample time, validity and
configuration generation. A fresh frame can carry repeated data. Repetition
cannot renew a sample, retrigger an edge or extend a command. On link loss,
watchdog expiry or exit from Operational, expire commands and apply the product's
declared output policy. Local measurement may continue. Require a verified state,
fresh commands and valid timing before resuming controlled outputs.
Loss of a clock reference invalidates its time mapping and dependent scheduled
actions. Keep unaffected acquisition available and report gaps. Reconnection
does not grant command rights to any interface.
See the [event and clock reference](reference/events-and-clocks.md) for
reads that acknowledge interrupts, watchdog interactions and clock rollover.
