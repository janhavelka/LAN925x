# ESP32-S3 probe and fixture exerciser

This checkout-only example uses the [host probe](../../docs/host-probe.md)
with ESP-IDF v6.1.1. The default image prints an offline message and
returns without configuring GPIO or SPI. Use separate build directories.
CMake remembers the board header across builds.

```sh
idf.py -C examples/esp_idf_bringup -B build/offline -D IDF_TARGET=esp32s3 -D LAN925X_BOARD= build
idf.py -C examples/esp_idf_bringup -B build/declared -D IDF_TARGET=esp32s3 -D LAN925X_BOARD=/absolute/path/to/board.h build
```

On Windows use a short absolute build path. To link an extracted component
add `-D LAN925X_ROOT=/absolute/path/to/component` before `build`.

## Private fixture preparation

Use the [declaration tool](../../tools/campaign_fixture.py) with a new,
private workspace outside the checkout. Use the same leaf name for
`board.run` and the workspace (ASCII letters, digits, underscores or
hyphens). List profile names with `python tools/lan925x_hil.py --campaign-plan`.
Select a compatibility profile such as
`compat-9254-40`, or one of the
[optional profiles](../../docs/reports/prompt_87.md#case-coverage).

```powershell
$workspace = 'C:/esp/build/campaign-run/sessions/RUN'
python tools/campaign_fixture.py template --workspace $workspace --profile compat-9254-40
# Fill fixture-declaration.json and place the EEPROM image in the workspace.
python tools/campaign_fixture.py check --workspace $workspace
python tools/campaign_fixture.py prepare --workspace $workspace
```

Declare the fitted order code, package, marking, design and silicon revision
from independent records. Give the schematic, silicon and clock references,
fitted options, straps, idle levels, rail design values, clock and timing
limits, isolation interlocks and recovery equipment. For each signal,
record its ESC package pad, connector reference and contact, and MCU GPIO
or external adapter channel in their own fields. Enter pad and GPIO or
channel as integers, connector reference and contact as strings. Use
`in`, `out` or `bidir` from the host perspective for host interfaces and
the ESC perspective for board and digital I/O. Match `sync` to the output
channel in EEPROM word 1. Word 2 is a 16-bit pulse width. Zero selects
acknowledgement. Review the [mux](../../docs/hardware.md#connections-to-reserve)
and continuity against the schematic and package tables. Board-level clock
and MII groups need a separate pin map review. On an external MII
profile use `refclk` for the ESC's MII_CLK25 output and `mii-rxclk`
for its receive clock input. Leave PHY TX_CLK unconnected and omit
`mii-txclk`. Verify the [package pads](../../docs/hardware.md#port-and-strap-review).

Enter references as strings, including each interlock, the fitted options
and the recovery equipment. Use lists for `board.occupied`, `board.equipment`
and `planned_actions`. The [base admission checks](../../tools/campaign.py)
and [optional checks](../../tools/campaign_options.py) define the allowed
equipment and action names. Include `scope` and `observe` respectively.
Optional profiles also need `reader`. Use an empty list for unused GPIO
reservations. Keep permission and observed readings out of this file.

Enter an EEPROM path relative to the workspace, its SHA-256 and the image
origin. The tool checks the file and the selected profile's PDI, EEPROM
layout, CRC, straps, clock and pin rules. Enter planned actions to choose
which firmware trials to compile. They grant no authority. The declaration
specifies the setup and limits. Leave observed values for the worksheet.
The preparation writes `BoardConfig.h`, `build-flags.txt`, a blank
`worksheet.jsonl` and an unsigned `authorization-template.json`.
Keep these originals together. Use a fresh workspace for a changed setup.

In the pinned ESP-IDF **6.1.1** environment, use its console Python 3.12
with the installed CMake 4.0.3, Ninja 1.12.1, Xtensa GCC 15.2.0 and
GNU ld 2.45 on `PATH`. Set `IDF_PATH` to the SDK checkout in that shell
or supply `--idf-path` to the compile commands. The builder verifies the
SDK revision and its submodules,
uses an isolated SDK configuration, disables component downloads and
checks the generated board, feature definitions, image, ELF and selector.

```powershell
python tools/campaign_fixture.py build --workspace $workspace
python tools/campaign_fixture.py verify --workspace $workspace
```

For an equipment-only profile such as `digital-9254`, prepare a separate
workspace as above. Use the following commands in place of the two build
and verification lines above. Keep the driver-absent workspace in place
for subsequent verification. The default and diagnostic controls use
the same `control` command with their respective profile names.

```powershell
$control = 'C:/esp/build/controls/driver-absent'
python tools/campaign_fixture.py control --profile driver-absent --workspace $control
python tools/campaign_fixture.py build --workspace $workspace --driver-absent $control
python tools/campaign_fixture.py verify --workspace $workspace
```

For each control copy the `image` object from its `compile-receipt.json`
into the corresponding `images` row of the [private catalogue](../../docs/campaign-rehearsal.md#rehearse-and-freeze).
Add `path` pointing to that control's `app/lan925x_bringup` stem. Use
the exact same driver-absent pair for every equipment fixture. Check
the catalogue's tool versions and SDK configuration hash against the
receipts. Add each private `catalogue-entry.json` object to the catalogue's
`fixtures` list. Its paths are relative to the parent of the fixture workspace.
Adjust the paths if the catalogue lives elsewhere. Stage the generated
`firmware.bin` and `firmware.elf` together with the private receipts
and build directory. Keep the declaration, images, worksheet, logs
and catalogue out of Git. The preparation tool only builds and verifies
files. Separate operator authorization must bind the reviewed bundle
and firmware before any attended work.

## Compatibility capture build

The [offline campaign procedure](../../docs/campaign-baseline.md) generates
one private `BoardConfig.h` with an immutable selection table. For this
build set `LAN925X_BOARD` to that file and enable both `LAN925X_EXERCISER`
and `LAN925X_CAMPAIGN`. The header checks the required feature switches.
The [SDK builder](../../scripts/build_idf_examples.py) includes the 20 MHz
and 40 MHz synthetic variants. Synthetic declarations are compile-only.

The campaign image accepts only the campaign selector and one matching
firmware, boot and trial confirmation. Both blocking and stepped startup
use [the original exchanges](../common/StartupCapture.h). Each call time
is in microseconds. The raw `field` lines carry decimal ESC byte offset,
width and little-endian value. An injected mismatch stops at Product ID.
No console command can supply a raw frame, change a capability or select
an omitted trial. The two fixed launch sequences require the additional
bench build switch. After the last flush both campaign builds park the
main task, including on refusal or expiry. This keeps the ESP-IDF
task-return log off the capture console. The supervisor owns recovery
and the next boot. Ordinary exerciser and undeclared builds remain separate.

## Optional campaign builds

Use the [same file-only runner](../../docs/campaign-baseline.md#offline-rehearsal).
The [optional case matrix](../../docs/reports/prompt_87.md#case-coverage)
lists the profile names and the equipment records each case needs.
The following Windows example creates a synthetic workspace and compiles
its selected application with the pinned SDK.

```powershell
$workspace = 'C:/esp/build/p87-direct'
python tools/lan925x_hil.py --campaign sample --variant direct-9254-10 --workspace $workspace
python tools/lan925x_hil.py --campaign prepare --workspace $workspace
python tools/lan925x_hil.py --campaign simulate --workspace $workspace
$switches = Get-Content "$workspace/build-flags.txt" | ForEach-Object { "-D$_" }
& C:/esp/idf.cmd 6.1.1 -C examples/esp_idf_bringup -B "$workspace/app" -D IDF_TARGET=esp32s3 -D "SDKCONFIG=$workspace/sdkconfig" -D "LAN925X_BOARD=$workspace/BoardConfig.h" @switches build
```

For equipment-only profiles, the generated switch is
`LAN925X_NO_DRIVER=ON`. Leave `LAN925X_BOARD` empty for those builds.
The generated selector table includes only admitted S3 trials. The private
`frozen.json` holds operator instructions, expected discrete vectors and
limits. Enter independently observed values into the blank `worksheet.jsonl`
and preserve the original instrument exports. The compare step checks units,
the issued request, exact profile identity, raw target lines when applicable,
and independent restoration. Keep the synthetic files labelled and private.

For each trial fill in the capture's own board, build, wiring and request
identifiers from the instrument record. At acquisition, record the
`capture.profile_ref` from the frozen trial vector alongside the raw export.
It binds the profile including the pin assignment and complete image.
Keep the admission and acquisition on the same time base. Record active
bus time, CS edges, receiver margin and shortest half-cycle in ps,
frequency in Hz, pin setup and hold in ns, current in µA and operation
duration in µs. A silent control requires zero
host activity. The independent scope still records the rail and idle levels.
Keep the WAIT pull resistance and polarity from admission. For direct
reads measure the first sample and each following DWORD interval.
Admission refuses a direct SPI profile whose declared `uncertainty_ps`
leaves no value of these intervals that could pass. It names the interval
and the largest uncertainty that works. With 1000 ppm and a board ceiling
equal to the clock that is 225 ps at 10 MHz, 187 ps at 12 MHz and 168 ps
at 13.333333 MHz. This applies to every such profile, even if missing
equipment or approvals block its RAM request. Requests with a declared
clock stop have no upper limit and are exempt. For HBI
record both release times and the fixed discovery strobe before WAIT is
available. Decode indexed enables from the index word.

Before any sacrificial write, confirm the exact word, backup, power-cycle
approval and restore procedure. Verify the programmer's readback against
the complete original image with only the approved word changed. Record
`commands` as `[1, 2]` then 1 to 16 READs (`1`). Keep `000` error clears
separate. Match the last value in `word address before after launch repeats`
to the additional verification READs (0–15). Reject a second WRITE.
Restore and verify the backup before the independent reload and cold-start trials.
For emulation, record both bootstrap answers before the `peer ready` marker
and keep the peer request separate from that initial load. For digital I/O
repeat both walks after reset and link loss with the host disconnected.

An interrupted trial requires independently confirmed retirement and a reset
record tied to the previous boot before issue can produce the recovery
request. Enter `previous_boot` and `reset_us` in the recovery admission
using the same time origin as the interrupted capture. A missing reply,
unretired bus or failed restore closes that run. Use the independent
supervisor for recovery.

## Board declaration

Use a private header defining one `constexpr bringup::Board board`. See the
[synthetic compiler input](../../tests/boards/compile_only.h) for the format.
Never flash that test configuration. The first argument is a complete
`lan925x::SpiProfile`. Supply the part, Microchip SPI PDI, exact revision,
mode 0, requested frequency in Hz, board ceiling in Hz and confirmation of
external configuration EEPROM with reset dummy counts and no pending write.
Then supply SCK, MOSI, MISO and active-low CS GPIO numbers in that order.

The app accepts 20 MHz READ and 40 MHz FASTREAD on the five Microchip SPI
[host maps](../../docs/host-probe.md#profile-matrix). With direct SPI
enabled it also accepts 10 MHz on the two 82h maps. Missing headers in
the default configuration, invalid profiles, duplicate pins and invalid
S3 pad numbers leave SPI offline. A malformed explicit header fails the
build. The board owner must verify the fitted package, pin mux, CS pull-up,
sampling margin, routing and availability of every pin. Exclude flash,
PSRAM, console, strapping and other occupied pins. The SDK can warn about a
pin conflict and still reconfigure it.

## Request and result

On a separately authorized fixture, a valid image waits for the exact first
line `probe` on standard input, terminated by CR or LF. Other input cancels
the request. Only that request initializes SPI2 and checks the SDK frequency.
The app calls `probeHost` once with a 2 ms absolute budget starting after
initialization and at most three polls per phase. This allows seven
Microchip SPI exchanges or eight Beckhoff SPI exchanges.
It prints the initialization error and reported kHz, then the numeric
[probe status](../../include/LAN925x/HostProbe.h), attempt count and errors
if the probe ran. A match confirms host identity only.

## Optional multi-lane probe

The default is four-wire SPI. To use the half-duplex port, enable
`LAN925X_ENABLE_MULTI_LANE` and supply a private header defining
`constexpr bringup::LaneBoard board`. See the [synthetic declaration](../../tests/boards/lanes_compile_only.h)
for the field order. Never flash the test input.

~~~sh
idf.py -C examples/esp_idf_bringup -B build/lanes -D IDF_TARGET=esp32s3 -D LAN925X_ENABLE_MULTI_LANE=ON -D LAN925X_BOARD=/absolute/path/to/lanes.h build
~~~

- Declare the ordinary board with MOSI and MISO wired to SIO0 and SIO1,
  then SIO2 (WP) and SIO3 (HD). All four data lines must be bidirectional
  and distinct from one another, SCK and CS. Check shared functions,
  including EEPROM emulation pins on LAN9253/54. Use external EEPROM.
- Leave `profile.lanes` at Serial. Choose `DualData`, `DualIo`, `QuadData`
  or `QuadIo` separately. Declare [startup expectations](../../docs/architecture.md#compatibility-startup)
  including disabled early SIO1 output on LAN9253/54. Start from known
  SPI defaults. The half-duplex port cannot capture address-phase status.
- Use mode 0 at 20 or 40 MHz for compatibility SPI on all three parts,
  or 10 MHz with `LAN925X_ENABLE_DIRECT_SPI` on LAN9253/54 direct SPI.
  Supply a ceiling valid for all lanes and both directions. Keep long
  frames, Pause and WAIT_ACK off. Each command fits 64 slots including
  overhead. The [mapping](../../docs/reference/esp-idf.md#half-duplex-lane-mapping)
  uses at most two polling transfers under one manual CS.

The same one-shot `probe` request calls `Controller::probeHost` with
the selected SPI format. It never writes SETCFG, enters SQI or runs
startup. The port also supports [controller operations](../../docs/architecture.md#multi-lane-spi)
after independent board admission. Bind `owner.lanePort()` after successful
`open` with the same format, profile and startup expectations for the
whole generation. The fixture console remains four-wire only. Verify
CS timing, the SCK pause, output enable, turnaround and input sampling
on an authorized fixture before relying on any rate.

## Optional Beckhoff SPI probe

Enable `LAN925X_ENABLE_BECKHOFF_SPI` and declare a private
`bringup::Board` using `SpiPdi::Beckhoff` with `board.beckhoff` set.
The [synthetic build input](../../tests/boards/beckhoff_compile_only.h)
shows the declaration. Match the actual SPI mode and CS polarity to the
EEPROM image and use an independently established clock limit up to 20 MHz.
The polling example supports modes 0–3 with default data sampling and
1 µs inactive CS. Use a whole number of kHz that divides the 80 MHz APB
clock exactly. The SDK truncates the readback to kHz. Leave WAIT_ACK
undeclared and bias CS to its inactive level. A late-sample declaration
needs another qualified port.

~~~sh
idf.py -C examples/esp_idf_bringup -B build/beckhoff -D IDF_TARGET=esp32s3 -D LAN925X_ENABLE_BECKHOFF_SPI=ON -D LAN925X_BOARD=/absolute/path/to/beckhoff.h build
~~~

The explicit `probe` request first checks PDI 05h. It then reads the upper
system identity registers using Beckhoff framing. A matching identity
does not validate the loaded mode, sample mode or CS polarity. Use
[controller startup](../../docs/architecture.md#beckhoff-spi) to check
0150h. EtherCAT fixture console cases remain assigned to an admitted
[case 82](../../docs/prompts/94_case-82-beckhoff-capture.md) setup.

## Optional parallel probe

Enable `LAN925X_ENABLE_PARALLEL_BUS` and supply a private board header
defining `constexpr bringup::ParallelBoard board`. The [compile-only input](../../tests/boards/parallel_compile_only.h)
shows the field order. The app uses the same explicit `probe` request for
one host identification through HBI. It does not configure GPIO while
waiting for input. The fixture exerciser still uses four-wire SPI.

~~~sh
idf.py -C examples/esp_idf_bringup -B build/parallel -D IDF_TARGET=esp32s3 -D LAN925X_ENABLE_PARALLEL_BUS=ON -D LAN925X_BOARD=/absolute/path/to/parallel.h build
~~~

Declare the fitted part, design revision, EEPROM straps and the electrical
profile. The GPIO port supports dual-ALE multiplexed `0x8A` and `0x8B`
and direct `0x92` and `0x93` where the part supports them. Supply AD0–AD7,
CS, ALELO, ALEHI, and RD/WR or RD_WR/ENB. Add AD8–AD15 for a 16-bit bus,
BE0 and BE1 if connected, and WAIT_ACK for a driven WAIT declaration.
Unused assignments are `-1`. The port checks for duplicate and missing
pins, strap pins, flash and PSRAM candidates, USB pads and UART0 pins.
Use only pins independently verified free of board functions, including
JTAG or other boot-time outputs. External bias or isolation must keep CS,
RD, WR and ALE inactive from reset until the app owns the bus. Provide the
board pull-up for open-drain WAIT_ACK. No GPIO is assigned by default.

After initialization, AD pins are inputs except while the host presents
an address or write data. The port stages write data before the strobe,
turns off host drive before any read strobe, and waits for device release
before the next address. The bounded WAIT handshake applies when the
controller has verified the loaded timing. The identification probe
uses the startup fixed-delay plans. A 6 ms deadline bounds the admitted
probe, with at most seven mapped DWORDs and 28 native cycles.
See the [SDK review](../../docs/reference/esp-idf.md#dual-ale-parallel-hbi)
for the section limits. Use case [81](../../docs/prompts/94_case-81-parallel-capture.md)
for physical timing and contention verification on an authorized fixture.

## Fixture exerciser

Use a fresh build directory. This example does not select a board.
The [build matrix](../../scripts/build_idf_examples.py) uses synthetic
compiler inputs only. Never flash them. All live use needs separate
[fixture admission](../../docs/prompts/94_case-65-fixture-admission.md).

~~~sh
idf.py -C examples/esp_idf_bringup -B build/exercise -D IDF_TARGET=esp32s3 -D LAN925X_EXERCISER=ON -D LAN925X_BOARD=/absolute/path/to/fixture.h build
idf.py -C examples/esp_idf_bringup -B build/absent -D IDF_TARGET=esp32s3 -D LAN925X_NO_DRIVER=ON build
~~~

With the exerciser selected, the private header defines one
`constexpr bringup::Fixture fixtureConfig`. See the [20 MHz READ](../../tests/boards/read20.h)
and [40 MHz FASTREAD](../../tests/boards/exerciser.h) declarations and
[admission checks](main/Exerciser.h). Supply the four-wire mode 0 board
above with 80h or select [82h at 10 MHz](../../tests/boards/direct10.h)
on LAN9253/54 with `-D LAN925X_ENABLE_DIRECT_SPI=ON`. The faster
host-only probes on 82h do not authorize startup. Include
[startup expectations](../../docs/architecture.md#compatibility-startup),
a nonzero firmware ID unique to the build, external EEPROM capacity in
words and two distinct inputs. Each input names a GPIO and whether high
means asserted. Wire IRQ and one selected SYNC channel. Check the
[pin conflicts](../../docs/hardware.md), mux, pull resistors, polarity and
level shifting independently. No internal pulls are requested.

Set `verified` only for confirmed, uncontested wiring. Declare peer and
reset isolation, MI and EEPROM assignments separately as required by the
[case owner](../common/README.md). Set `clearTimer` only to allow servicing
an enabled GP timer interrupt. Leave `drive` disabled unless the ESC IRQ
output is independently approved on an isolated net.

An absent board stays offline. A valid declaration waits for one exact
first line (LF or CRLF). A bad request cancels this boot. Only a selected
mode opens SPI2. Check the initialization result and divider before use.
The three sessions are mutually exclusive. Keep reset and power stable
throughout. The owner has no external reset detector.

### Console

Select `console`. After initialization, use the [shared commands](../01_bringup_cli/README.md#requests)
at 115200 baud. Send `1 version` to identify the boot. Match the private
firmware and board declarations independently. Reserve subsequent request
numbers under this same boot for the [host runner](../01_bringup_cli/README.md#serial-configuration).
The serial receive buffer holds 128 bytes, so send the next request only after the matching `end` record.
The initial reset generation is zero. Keep boot output and the initialization
line out of the runner stream and ensure opening a port cannot reset the board.
The 64-bit random boot ID is a correlation aid with no uniqueness guarantee.
Do not reuse a session after a missing reply or a repeated boot ID.

Enable maintenance separately with `-D LAN925X_CLI_MAINTENANCE=ON`.
Provide a non-I/O `lan925x::examples::Range reservedScratch()` in the
header. Return an empty range unless the scratch declaration is current
at LF. A reset retires this declaration and the peer assignments.
A completed digital reset advances the port generation and requires
`validate` before further live cases. An uncertain transfer stops the
session. No monitor runs during a console case.

### IRQ and SYNC

Select `monitor` for one startup on the declared PDI followed by immediate
and periodic service. This leaves IRQ routing unchanged. At cold reset
the IRQ output and source enables are off. Polling still works. A peer
must provide the chosen SYNC routing and pulse stimulus.

Only `monitor ARM` also programs the ESC IRQ output. This requires a
matching `IrqPin` drive declaration. With both inputs installed, the
owner selects EtherCAT and GP timer as ordinary sources, preserves
the software enable and enables the declared output with `interval10Us`.
This takes up to three exchanges under one 2 ms deadline. It does not
start a timer. The app reports the INT_EN operation and, if attempted,
the IRQ_CFG operation separately. Even a refusal before the final CS
can leave the new sources enabled. Keep the approved load isolated until
independent shutdown and restoration, including after any error.

Each edge records a timestamp and wakes the task. The owner polls host
status, clears only an explicitly allowed pending timer, samples and
rechecks AL events, then rechecks host status and input levels. AL
Control, SYNC status, watchdogs and other sources stay with their owners.
These reads can refresh the PDI watchdog. Each dispatch allows two passes,
up to 46 exchanges on 80h or 22 on 82h and one 4 ms deadline.
Pending work at exhaustion gets another dispatch on notification or timeout. The wait requests 50 ms rounded down
to ticks, at least one tick. After four consecutive notification wakes
the owner delays one tick so the idle task can run. Edges during that
pause join the pending batch. Include the pause, service and serial
printing when budgeting latency. A missed pulse without retained status
cannot be reconstructed.

- `irqISR` and `syncISR` are the first observations of each input in
  the batch. `edges` counts handlers, saturating at UINT32_MAX.
- `owner` is the task's batch sample. `firstCS` is the software sample
  just before the first successful assertion request. All use the same
  microsecond clock. A missing time is -1. Measure the physical edge and
  scheduling gap independently.
- `complete=1` precedes initial/residual raw host and AL words in hex,
  final asserted levels in IRQ, SYNC order and the exhaustion flag.
  A failed operation reports its open flags. A generation change, clock
  reversal or expired deadline during GPIO sampling also stops service
  with `complete=0`. Treat residuals as unknown and retain any earlier
  timer clear. Stop and follow
  [recovery](../../docs/architecture.md#recovery).

### One bench frame

A separate `-D LAN925X_BENCH_FRAME=ON` image accepts `bench CONFIRM`.
Declare the exact private `constexpr std::uint8_t measurementFrame[]`
under that switch. Provide all 1 to 64 bytes, including dummy clocks.
The console never accepts arbitrary bytes. Review the entire frame,
possible effects and suitability for immediate startup before building.
Exclude reset, bus mode changes and effects needing intervening recovery.

One closed controller permits one full-duplex attempt under 2 ms.
A complete, timely, clean frame leads immediately to fresh startup with
its own 2 ms budget and 57-exchange ceiling. Keep the wire and startup
results separate. Check `generationChanged`, `invalidTime` and
`deadlineReached` even with full byte counts and zero SDK errors.
On uncertainty, isolate the fixture, resolve CS and possible effects,
and complete a fresh startup after recovery. No
automatic recovery traffic or second frame. The session ends here.

## Optional direct transfers

Build both the library and port with `LAN925X_ENABLE_DIRECT_SPI=ON`
and `LAN925X_ENABLE_DIRECT_RATES=ON`. The [compile-only
declaration](../../tests/boards/segments_compile_only.h) shows the
profile fields and GPIO selection. Never flash this synthetic input.
The one-shot application still performs only a host probe. Use the
port with a persistent controller for [direct startup and transfers](../../docs/architecture.md#held-cs-transfers).
Open the port first, then obtain `owner.port()` and pass the same
board profile to the controller. Existing fixture modes exclude
segmented profiles, SETCFG and long frames.

- Set `profile.directWait` to `DirectWait::Pause` and
  `profile.segments` to `S3Port::segments(WaitPin::None, 0)` for timed
  pauses with the four SPI wires.
- For `DirectWait::WaitAck` supply the verified `WaitPin` choice, a
  1–64 sample cap and a separate input GPIO in `board.waitAck`.
  The input has no internal pull. Check pin 10 routing, strap,
  external pull-up, polarity and loading on the board. The port allows
  1 µs after selection and between polling transactions before a GPIO
  sample. A short pulse can disappear in this interval. The controller
  then uses the full timed guard.
- Opt into `profile.longFrames` separately. This raises the port
  command limit to 32,768 bytes, enough for a configured 8 KiB span.
  Supply the [two wire arrays](../../docs/architecture.md#direct-rate-options)
  and budget all transfers and delays. Each SDK transaction remains
  at most 64 bytes. One acquisition and manual CS assertion cover
  the entire command. Each successful polling start must retire before
  the next shift or CS release. A failed prefix closes the port.
  If a backend reports more bytes than a shift requested, the port
  discards that count and reports `invalidCount` unless the backend
  already supplied an error. Valid counts and cleanup errors survive.

The ordinary direct port accepts 10, 20 and 40 MHz in mode 0. Only
the [optional campaign build](../../tools/campaign_firmware.py) also admits
the 13,333,333 Hz profile with `higherDirectClock`. The 12 MHz campaign
profile requires an external adapter. The port checks the SDK readback
in whole kHz. The planner also checks the selected timing method.
No GPIO path, SCK or WAIT_ACK timing is qualified.

## Port contract

- Dedicate SPI2 to this device and this task for the whole boot. Keep the
  port, SDK object and transaction storage alive. No other user, background
  transfers, DMA, automatic retry or teardown. On failure leave the host
  isolated until reset. Restore inactive CS before reuse.
- [Port.h](main/Port.h) normally admits one complete 1–64 byte full-duplex frame.
  It checks the remaining wire and delay budget before acquisition, before
  CS and after setup. It requests 1 µs each for setup, hold and idle.
  The private aligned buffers separate SDK storage from caller memory.
  A successful start always leads to retirement before deassertion and
  unlock. A late reply contributes progress and cannot publish a probe word.
- Errors `-1001` and `-1002` denote local refusal and a divider mismatch.
  SDK failures retain their native codes. The first cleanup error is
  independent of transfer failure. The target unlock API returns void.
- The owner must advance generation for every observed reset. The one-shot
  probe has no external reset detector or reset command. It assumes stable
  power and reset throughout. Generation changes are tested on the host.
- **A deadline cannot stop a stuck SDK call.** The
  [wait audit](../../docs/reference/esp-idf.md#polling-port-waits) identifies
  unbounded waits. Provide an independent watchdog or reset covering the
  whole owner, including a stalled clock observation. Expiry never retires
  a transfer. Do not resume a timed-out task or reuse its storage on the
  strength of a supervisor timeout. No latency or wiring is qualified.
