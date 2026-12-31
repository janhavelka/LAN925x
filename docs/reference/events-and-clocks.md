# Interrupts, watchdogs and distributed clocks

A sensor can finish a conversion, receive a network command and lose clock
synchronization in the same service interval. Preserve each fact separately.
See [AL event service](../architecture.md#al-event-service) for the bounded pass.
[Host interrupt operations](../architecture.md#host-interrupts) run in the bus
owner. The library installs no IRQ handler, clock service or stack.

Page numbers refer to the [pinned Microchip data sheets](README.md).
Use [the register map](registers.md) to translate a **core** offset into
operations for the declared PDI. The host interrupt controller has its own map.

| Look up | LAN9252 DS00001909A | LAN9253 DS00003421B | LAN9254 DS00003422B |
| --- | --- | --- | --- |
| Host IRQ output, status and enable | 57–61 | 64–67 | 64–67 |
| SYNC routing, event masks and requests | 247, 250–253 | 317, 321–324 | 338, 343–346 |
| Watchdogs and counters | 257–259 | 329–330 | 351–352 |
| SyncManager control, status and activation | 273–276 | 344–347 | 366–369 |
| System time and control loop | 278–282 | 349–353 | 371–375 |
| Cyclic unit, pulses, acknowledgement and cycle times | 282–286 | 353–357 | 375–379 |
| Latch configuration, status, timestamps and buffer events | 287–291 | 358–362 | 380–384 |

## Follow the interrupt to its source

1. Configure the physical IRQ type, polarity and MCU input for the exact
   [board](../hardware.md). Host `IRQ_CFG[8]` gates the output pin. Check
   `INT_EN[0]` and `INT_STS[0]` for the EtherCAT source. That status bit
   is read-only. Echoing the status word back can clear unrelated events.
2. The core **AL Event Mask** at `0x0204` selects which bits of the
   32-bit **AL Event Request** at `0x0220` contribute to the PDI interrupt.
   Read the request, retain the raw value and dispatch the enabled sources.
   The mask resets to `0x00FFFF0F` (52 p. 250, 53 p. 321, 54 p. 343). Bits
   4, 5 and 6 of the table below therefore never raise the IRQ until the
   host enables them. Poll them or change the mask.
   The ECAT mask/request at `0x0200` and `0x0210` serve the network side.
3. On 53/54 with SPI PDI configuration `0x0150[2]` set, certain commands
   also return the low 16 AL event bits during the address phase, low byte
   first, and selected host status bits during the first dummy byte if present.
   See §9.2.7 pp. 166 / 187 and pp. 315 / 336. Preserve these bytes only
   for the declared framing. Later events can make that early sample stale.
4. Let the ISR record a wakeup. One bus owner reads, services and rechecks
   under an elapsed-time bound and a pass limit. On exhaustion retain pending
   work and schedule another pass even if the GPIO stays asserted. A lost
   edge, masked source or coalesced wakeup requires a periodic fallback.

### Who acknowledges each AL event

| Bit in 0x0220 | Meaning | Operation that can consume it |
| --- | --- | --- |
| 0 | AL Control written with Device Emulation off | [Consume the word once](../architecture.md#link-and-al-registers) at `0x0120`, the low byte alone on an 8-bit direct host bus. Keep both bytes out of generic dumps. |
| 1 | PDI-controlled DC latch event | Check [LATCH status](../architecture.md#latch-capture), consume selected edge times and recheck pending flags under a caller-supplied bound. ECAT event bit 0 belongs to network-controlled units. |
| 2, 3 | SYNC0, SYNC1 routed by `0x0151` bits 3 and 7 respectively | Only for zero pulse length, use [startAcknowledge](../architecture.md#sync-pulses) to read the matching byte at `0x098E` or `0x098F` and release that signal. |
| 4 | One or more SyncManager activations changed | Read +6 through [consumeActivation](../architecture.md#syncmanagers-and-fmmus) for a known manager or use [the explicit sweep](../architecture.md#one-pass). Pass captured values and any uncertainty to the stack. |
| 5 | EEPROM command for emulation | Only the emulation owner may acknowledge through EEPROM Control/Status. It is masked by default, so an emulated boot must poll it. The common event table alone does not establish support. See [AN4311 and device limits](../device-support.md). |
| 6 | Process data watchdog expired | Use [startConsumeProcessStatus](../architecture.md#watchdog-diagnostics) to read `0x0440` once and preserve the result with the event. |
| 8 + n | SyncManager n interrupt | Inspect the corresponding status at +5 and perform the agreed buffer transfer. Managers 0–3 exist on 52 and 0–7 on 53/54. |

The [data sheets](README.md) on pp. 253, 324 and 346 refer to ESC
Configuration bit 8. The byte at `0x0141` has Device Emulation at bit
0 (pp. 243, 312 and 333), bit 8 of the word starting at `0x0140`.
Use the byte definition. Despite the AL Control PDI column's R/WC
label, note 8 on pp. 239, 308 and 329 explicitly assigns release to
a PDI read of either byte. Use that read alone. Only bit 0 of
`0x0220` is acknowledged. Other causes remain with their owners.

The AL request tables describe a status read to clear each SYNC event.
The SYNC status tables (52 p. 285, 53 p. 356, 54 p. 378) restrict that
read to acknowledge mode. Leave timed pulses alone and verify how their
mapped events clear on [bench 71](../prompts/94_case-71-clock-capture.md).

For a manager at `0x0800 + 8 × n`, Control bit 5 routes the PDI interrupt.
Status bit 0 follows a successful complete write and clears on the first
byte read. Bit 1 follows a successful complete read and clears on the first
byte written. A failed transfer can therefore consume a notification before
the application has a usable image. Keep the [buffer lifecycle](process-data.md)
and any recovery obligation separate from the IRQ state.

**Failure test.** Arrange simultaneous AL Control and SM2 write events
(`0x0401`). Let the stack read AL Control once. Fail the data read just
after opening SM2 and inject a watchdog event while IRQ remains asserted.
Require an invalid command image, a recorded possible acknowledgement and
a bounded recheck that sees bit 6 if access remains valid. Repeat with
a transport failure. In that case preserve uncertainty and defer further
event reads until fresh startup and reconciliation. A cleared IRQ alone
cannot prove a successful transfer.

## Two hardware watchdogs and a separate application deadline

The common tick is `(divider + 2) × 40 ns` from `0x0400`. A divider of
2498 gives 100 µs. A programmed count of 1000 then gives 100 ms. Use
readback from the tested configuration before assuming either interval.

| Timer | What restarts it | What to record |
| --- | --- | --- |
| PDI, `0x0410` | PDI accesses, which can include diagnostics while the producer has stalled | DL Status `0x0110[1]`, PDI counter `0x0443` and time of last successful image |
| Process data, `0x0420` | Writes to managers with Control bit 6 set. One timer is shared across those managers. | AL bit 6, status `0x0440[0]` and counter `0x0442` |

Process data status 0 means expired. A 1 also covers the disabled case.
Both counters saturate at 255. A network-side write to either counter
clears both. Collect a baseline before asking the master to clear evidence.

**Ambiguous disable note.** Zero at `0x0410` disables the PDI watchdog
according to all three data sheets (52 §§12.14.42–43 p. 258, 53/54
§§11.16.43–44 pp. 329/351). The process data note at `0x0420` also
names the PDI count. [Beckhoff section II §2.10.2–4](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_esc_datasheet_sec2_registers_v3.3.pdf#page=83)
describes independent settings for Beckhoff controllers. Which zero
setting disables the LAN925x process watchdog remains open. The
[driver](../architecture.md#watchdog-diagnostics) withholds the process
interval if either count is zero.

On an isolated fixture first establish expiry with both counts nonzero.
Then set each count to zero in turn with the other still nonzero.
Stop master writes and local accesses independently. Check expiry
counters as well as status. Observing a stopped PDI via that same PDI
can restart its timer.

The [ordinary snapshot](../architecture.md#watchdog-diagnostics) reads
DL first and skips the acknowledging register. Both the snapshot and
the separate status read can restart the PDI timer. The catalog describes
the full 16-bit process status register. The consume reads only its low
byte. Confirm the acknowledgement granularity and the order of DL
sampling and reload in [case 70](../prompts/94_case-70-interrupt-capture.md).

Keep a local monotonic expiry for commands. Valid repeated bus writes can
keep the hardware watchdog alive while a command or measurement ages.
The application decides what expires, how to inhibit outputs and when
a fresh command is required after recovery.

## Read the right clock

Two time bases exist. Receive and processing times at `0x0900–0x0908` and
`0x0918` and the buffer event times are **local time**. `0x0910`, the latch
times, the start time and the next SYNC times are **system time**. Never
subtract one from the other.

| Observation | Core address | Interpretation |
| --- | --- | --- |
| Port receive times | `0x0900`, `0x0904`, `0x0908` | Local 32-bit times at preamble start. Initial values are undefined. A qualifying network write to `0x0900` captures the times. Read in a later frame. |
| System time | `0x0910–0x0917` | PDI read latches the local copy on access to `0x0910`. Network reads have a frame-related reference instant. |
| Processing unit receive time | `0x0918–0x091F` | Local 64-bit capture from the same trigger. Reflects port 0 when open. No PDI read latch is specified. |
| System time difference | `0x092C–0x092F` | Bits 30–0 hold the mean difference magnitude. When the local copy of system time is smaller than the received system time, bit 31 is **set** on 52 and **clear** on 53/54. Keep the raw word. A write to `0x0930` or `0x0934` clears it. |
| Speed counter difference | `0x0932–0x0933` | Signed 16-bit two's complement counts. The valid magnitude depends on Speed Counter Start. |
| Cyclic unit control | `0x0980` | Read-only for the PDI. Bit 0 assigns SYNC control. Bits 4 and 5 assign latch 0 and 1. Bit 4 is always 1 when the PDI controls system time. |
| Activation and cycles | `0x0981`, `0x09A0/4` | PDI writes require `0x0980[0]` set. SYNC0 interval zero selects single shot. The SYNC1 value is relative to SYNC0. Both use ns. |
| Activation status | `0x0984` | Bits 0 and 1 mark pending first SYNC0 and SYNC1 pulses. Bit 2 records a start outside the selected horizon at activation. |
| Next pulses | `0x0990`, `0x0998` | Read each as independent 64-bit system ns. Neither describes a PDI latch, so a direct host bus reads the lower word twice. [SYNC pulse operations](../architecture.md#sync-pulses) only read these fields. The separate [SYNC start option](../architecture.md#clock-controls) writes `0x0990` with `0x0980[0]` clear under the disputed ECAT assignment rule below. |
| Pulse length | `0x0982–0x0983` | Nonzero values use 10 ns units. Zero selects acknowledge mode. Separate the two one-byte status reads. |
| Latch controls and status | `0x09A8/9`, `0x09AE/F` | Both edges are always captured. Control bits 0 and 1 set the mode of the rising and falling edge: 0 continuous, 1 single event. Status bits 0 and 1 flag single events only. Bit 2 samples pin state. |
| Latch 0 rising / falling | `0x09B0` / `0x09B8` | Each time is 64 bits. Reading a time may clear its event according to ownership. |
| Latch 1 rising / falling | `0x09C0` / `0x09C8` | Same read rule. Continuous capture can overwrite a previous edge. |
| Buffer event times | `0x09F0`, `0x09F8`, `0x09FC` | 32-bit ECAT frame start for a buffer event, PDI buffer start and PDI buffer change respectively. Several managers can contribute. |

The port tables list BWR and addressed FPWR on all three parts. Only
LAN9252 lists APWR. Use the offset and low-byte trigger `0x0900` on
LAN9253/54 despite the extra zero in the upper-field description.
Exclude new triggers during a [processing read](../architecture.md#clock-observations).

The network enables ECAT buffer capture with SyncManager Activate bit 6
and both PDI captures with bit 7. Both default to zero. Reading that byte
can acknowledge an activation change. Each buffer timestamp has its own
low-byte latch, independent for the PDI and ECAT readers. A read neither
identifies the originating manager nor proves a new event occurred.

For system time through `0x80`, read the low DWORD at `0x0910` then the
high DWORD at `0x0914` under one owner. Decode little-endian bytes and
combine as `(uint64_t(high) << 32) | low`. Edge times also latch the upper
bytes on the low byte read, independently for ECAT and PDI. Protect that
sequence against another reader relatching the value. Reject the pair
on a short read, timeout or reset. Record a possible consumed edge. Keep
writes out of the observation API. On 53/54 a PDI write to `0x0910` is
compared with the LATCH0 positive edge time and feeds the clock control
loop (53 p. 349, 54 p. 371). It does not set the clock. Use the explicit
PDI description for this comparison. The same tables discuss a frame
start comparison for the network write. Note 42 refers to ECAT.

The [optional controls](../architecture.md#clock-controls) follow the PDI
columns on 52 pp. 278–281, 53 pp. 349–352 and 54 pp. 371–374. Only 53/54
allow the comparison, offset, delay, speed start and filter writes.
Speed start also resets Speed Counter Diff. Writing the speed filter at
`0x0935` resets its internal filter. Keep the upper nibbles of both filter
bytes zero. No assignment bit for these fields is documented.

**System Time Offset.** All three sheets define `0x0920` as a 64-bit
offset added to local time. Each then repeats the frame capture text
and port 0 note from `0x0918` (52 pp. 278–279, 53 pp. 349–350,
54 pp. 371–372). The driver follows the offset definition and PDI
columns. It writes the low and high DWORDs separately on 53/54.
Treat the first write as a possible clock change. The model checks
register contents only. Verify the effect on system time and when each
half takes effect with the reference peer in [case 71](../prompts/94_case-71-clock-capture.md).

The [capture operation](../architecture.md#latch-capture) treats a
PDI-owned single event as possibly consumed as soon as the low command
could have reached the engine. The time tables specify coherence at
the low byte and clearing on a time read. The precise clearing point
for partial reads and the fate of a pending flag across mode changes
need [bench verification](../prompts/94_case-71-clock-capture.md).

**Documentation conflict.** The start time note ties the extension of a
32-bit start time to Auto-activation, Activation bit 3. The Activation
table assigns the extension to bit 4 (52 pp. 283, 285, 53 pp. 354, 356,
54 pp. 376, 378). All three give the PDI a write right at `0x0990`
while requiring ECAT assignment. The separate start option requires
both bits clear and writes both DWORDs under inactive guards. Resolve
ownership, extension and inactive readback on [bench 71](../prompts/94_case-71-clock-capture.md).

**Rollover test.** Sample low `0xFFFFFFF0` with high `0x00000007`. Advance
the live clock by 32 ns before the high read. The result must still be
`0x00000007FFFFFFF0`. The next complete sample is `0x0000000800000010`.
A nanosecond low word wraps every 4.294967296 s. Reconstruct differences
only over a known interval within the wrap and the same clock generation.

For a measurement record the trigger edge, conversion or filter delay,
data-ready edge, transfer completion and publication time. Compare timestamps
only after establishing a common time base and its uncertainty. A coherent
64-bit read alone says nothing about synchronization quality. Test loss of
clock lock, skipped captures, reset and reacquisition alongside the
[qualification plan](../verification.md).
