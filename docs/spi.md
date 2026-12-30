# MCU interface and SPI limits

The [host probe](host-probe.md) uses the system read vectors.
[Compatibility startup](architecture.md#compatibility-startup) adds the required
indirect core reads. [Direct startup](architecture.md#direct-startup)
uses one FASTREAD per core field.
No board captures or timing qualifications are available. The [register
reference](reference/registers.md) gives field meanings, access effects,
source pages and worked CSR and FIFO transactions. Throughout this guide
52, 53 and 54 refer to Microchip [DS00001909A, DS00003421B and
DS00003422B](reference/README.md), respectively.

## Choose a host interface before issuing traffic

The PDI is the local process data interface between the MCU and the EtherCAT
controller. Order code, straps, loaded configuration and controller reset state
matter. The application declares the expected part and mode. Never probe an
unfamiliar board by writing alternate mode selections.

| PDI selection | Parts | Meaning |
| --- | --- | --- |
| 0x80 | 52, 53, 54 | Microchip SPI access through the original system register map. |
| 0x82 | 53, 54 | Direct EtherCAT register and process RAM addressing. System registers move. |
| 0x05 | 53, 54 | [Optional Beckhoff SPI](architecture.md#beckhoff-spi) with separate framing and direct-map access. |
| 0x04 | 52, 53, 54 | Direct digital I/O. The chip then has no host interface. |

The parallel bus uses `0x88–0x8D` on all parts, `0x8E/0x8F` on 54, the direct
mapped `0x90–0x95` on 53 and 54 and `0x96/0x97` on 54 (52 p. 296, 53 p. 368,
54 p. 390). See [compatible HBI](architecture.md#compatible-parallel-controller)
and [direct HBI](architecture.md#direct-parallel-controller). Select the register map by PDI
and the command framing by part. In particular 53/54 still use their own
read termination and length rules in 0x80.

## Cold start and register spaces

For Microchip SPI with external EEPROM, verify the host interface before
the device ID. Use a single absolute deadline across all polling and transfers.
The [Beckhoff probe](architecture.md#beckhoff-spi) reads PDI Control first.

| Step | SPI 0x80 address | SPI 0x82 address | Acceptance |
| --- | --- | --- | --- |
| 1. BYTE_TEST | 0x0064 | 0x3064 | 32-bit value 0x87654321. SPI payload bytes 21 43 65 87 in hex. |
| 2. HW_CFG | 0x0074 | 0x3074 | READY bit 27 is set. Other bits have independent meanings. |
| 3. ID_REV | 0x0050 | 0x3050 | Bits 31–16 match 0x9252, 0x9253 or 0x9254. Save the low 16-bit revision. |
| 4. ESC PDI and configuration | Indirect | 0x0140, 0x0141 | Check the loaded PDI and record Device Emulation. On 53/54 also compare PDI Configuration 0x0150. |
| 5. ESC DL and EEPROM status | Indirect | 0x0110–0x0111, 0x0502–0x0503 | Require DL bit 0 and check busy, loading, errors, expected memory and emulation. |
| 6. ESC identity and capabilities | Indirect | 0x0000–0x0006 | Compare type, revision, build, FMMU count, SM count and RAM size with the expected part. |
| 7. Product ID | Indirect | 0x0E00, 0x0E04 | Check the silicon revision and sampled straps as separate words. |

Reject missing, inconsistent or unsupported declarations before traffic.
The [read-only host probe](host-probe.md) ends after step 3.
Check the ID against the declared part and allowed revision. A host match
alone cannot confirm the loaded PDI or authorize application writes.

Steps 4–7 follow the [field order](reference/registers.md#offline-read-order)
for the selected access path. In 0x80 even a core *read*
requires a host write to ECAT_CSR_CMD. After a host match, [indirect
validation](architecture.md#compatibility-startup) may issue only the reviewed read commands
needed for validation. Check idle before issuing each command, poll busy
with a bound and read the data only on completion. Use legal widths of
1, 2 or 4 bytes with the required alignment. Read the three capability
bytes individually or as an aligned pair and a byte. A size of 3 is invalid.
For 0x82 use the [direct path](architecture.md#direct-startup).
Keep general writes and image transfers closed until the PDI, EEPROM load
and resource checks pass for this reset generation. An ambiguous timeout
leaves the outstanding command to reconcile.

See the [per-part checks](reference/registers.md#address-spaces-and-readiness)
and [EEPROM status masks](reference/registers.md#external-eeprom-status)
before using the [indirect example](reference/registers.md#indirect-core-registers).

For [explicit sleep and wake](architecture.md#power-states), chapter 6
(52 p. 46, 53/54 p. 55) describes manual wake by SPI activity. AN1911
p. 5 also specifies a BYTE_TEST read. The SPI sections below say pin
activity has no effect outside D0. Treat the first read as an attempted
wake with no usable reply. [Bench 77](prompts/94_case-77-wake-capture.md) must
distinguish a manual wake from a concurrent PME event.

After initialization or wake, the SPI interface waits for a rising CS edge.
Allow for an ignored first transaction. Use one register read per CS assertion
when polling BYTE_TEST (52 §§10.2.1–2 p. 104, 53/54 §§9.2.1–2 pp. 145, 166).
Before READY, limit this probe to steps 1–2. Reject a READY bit from an
all-ones floating bus. Loss of readiness invalidates cached state.
An MCU-emulated EEPROM needs its own startup procedure.

For the first standard READ of BYTE_TEST with default zero dummy bytes, test
these full-duplex MOSI vectors. Assert CS for the complete seven bytes and
ignore the first three received bytes. Validate against a logic analyzer trace
including CS setup, hold and the last transmitted byte.

| Model / PDI | MOSI bytes, hex |
| --- | --- |
| 52 / 0x80 | 03 00 64 00 00 00 00 |
| 53 or 54 / 0x80 | 03 00 64 00 00 00 FF |
| 53 or 54 / 0x82 | 03 30 64 00 00 00 FF |

On 53/54, if enabled, AL Event Request bits 15–0 can appear on MISO during
the address phase and INT_STS bits during the first dummy byte of
listed instructions (§9.2.7, 53 p. 166, 54 p. 187).
Exclude it from the payload. On a direct map a read at 0x0064 addresses
the ESC. Never try alternative maps as a fallback.

## Instructions

For four-wire SPI, hold active-low CS through each command. The device
samples SI on rising SCK edges and launches SO on falling edges. Send the
opcode, then the **high address byte first**. Within each byte send the most
significant bit first. Reconstruct multi-byte register values with the **low
data byte first**. The address field contains a 14-bit byte address plus two
control bits. Reject out-of-range addresses before inserting those bits.

| Microchip operation | LAN9252 | LAN9253 and LAN9254 |
| --- | --- | --- |
| SPI READ 0x03 | Up to 30 MHz, two address bytes. | Up to 30 MHz. During data output drive SI low on earlier bytes and high for the final byte. |
| SPI FASTREAD 0x0B | Up to 80 MHz, two address bytes, one dummy byte. | Up to 80 MHz. After address send one or two length bytes, then configured dummy bytes. |
| SPI WRITE 0x02 | Up to 80 MHz with two address bytes. | Up to 80 MHz. Two address bytes, configured dummy cycles and data. No length field. |
| SQI | Four lanes, fast read uses three dummy bytes. | Four lanes. FASTREAD carries length and at least three initial dummy bytes. |

SPI also supports opcodes with dual or quad data phases. For example, 1-1-4
sends command and address serially then transfers four data bits per clock.
SQI uses 4-4-4. Standard READ is unavailable in SQI. See 52 §§10.2,
10.2.4, 10.2.6 pp. 102–104, 106–108, 113 and 53/54 §§9.2, 9.2.5–6,
pp. 141–144, 150–153, 159–160 and 162–165, 171–174, 180–181.

**FASTREAD of ID_REV in 0x80.** With default dummy counts and after READY,
clock `0B 00 50 00` then four data bytes on 52. On 53/54 clock
`0B 00 50 04 00` then four data bytes. The extra `04` is the payload
length. The last-byte SI rule belongs to READ alone.

For 53/54, §9.2 (pp. 142, 163) pairs an MSB-first description of the
length with the abbreviation LSB. Use the explicit field definition for
test vectors. The first byte holds the low seven bits and bit 7 indicates
a second byte for the high seven.
Lengths 127, 128 and 16,383 encode as `7F`, `80 01` and `FF 7F`.
The last is the encoding limit, independent of narrower address and
transaction limits. Exclude padding and dummy bytes. Check the transition
at 128 against a capture before enabling long reads.

**Dummy bytes on 53/54.** Table 9-3 (pp. 146–147, 167–168) specifies
initial, within-DWORD and between-DWORD counts per instruction. Default
SPI counts are `0/0/0` for READ and WRITE and `1/0/0` for FASTREAD.
Drive zero during dummy input. At a DWORD boundary use the third count
alone. Track the actual address, especially for unaligned starts. Omit
trailing dummies. READ and byte-buffered direct writes disallow a zero
second count paired with a nonzero third. Extra idle time cannot replace
required dummy clocks at system registers (§9.3.1, pp. 166, 187).

### Multi-lane instructions

For the optional [controller binding](architecture.md#multi-lane-spi),
the same pairs apply on LAN9252, LAN9253 and LAN9254. At reset
counts only the read has initial dummies. The middle width covers the
two address bytes, any transfer length and the initial dummies.

| Format | Read / write hex | Command, address, data lanes | Read dummy bytes | Dummy clocks |
| --- | --- | --- | ---: | ---: |
| DualData | 3B / 32 | 1, 1, 2 | 1 | 8 |
| DualIo | BB / B2 | 1, 2, 2 | 2 | 8 |
| QuadData | 6B / 62 | 1, 1, 4 | 1 | 8 |
| QuadIo | EB / E2 | 1, 4, 4 | 4 | 8 |
| Sqi | 0B / 02 | 4, 4, 4 | 3 | 6 |

Send the most significant group first, with bit zero of each group
on SIO0. LAN9252 omits length. On LAN9253/54 compatibility reads the
length is one byte counting all DWORD payload bytes including FIFO edge
padding. Writes omit length. Drive dummy inputs low and release the
read lanes after the last rising dummy edge, before the device drives
the first data group on the falling edge. A write stays host-driven.
EQIO (`38`) takes eight clocks on SIO0. RSTQIO (`FF`) takes eight
clocks in SPI or two clocks on all four lines in SQI.

The [wait calculator](../src/SystemTiming.h) checks every dependent
read against the guaranteed interval from the previous command's final
sample to the last address sample. For N header samples, count N−1 full
periods, CS inactive time and up to one more period for the transition.
The [lane check](../src/MultiLane.cpp) credits at most 15 ns for it.
For every `LanePort` transfer, allow at least 5 ns from CS assertion
to the first SCK transition and at least 5 ns from the last SCK
transition to CS release. Mode 0 then includes the final high phase
and mode 3 the first low phase, each at least 5.5 ns.
Round down to whole nanoseconds. Ignore length and dummy clocks.
DS00003421B and DS00003422B show both polarities in figure 9-22
with limits in table 9-4 (pp. 177–178 and 198–199). DS00001909A
figure 10-17 shows setup and hold relative to rising edges (p. 119,
table 10-3). For LAN9252 the first and last transition requirement
is a conservative port guarantee. Verify it on the board before use.

The longest requirement is 180 ns. At 80 MHz with 50 ns inactive,
the shortest SPI header gives 200 ns and SQI gives only 125 ns.
Declare and enforce at least 105 ns inactive for 80 MHz SQI.
At 46 MHz SQI the check requires 57 ns inactive. At 40 MHz the
50 ns minimum suffices. The board and instruction limits still apply.
See [source pages and hand calculations](reports/prompt_55.md).

#### Direct lane timing

For LAN9253/54 `0x82`, the transfer length counts valid bytes only.
After the length, wait for the initial dummies at address width. The
first pad or data sample must be at least 610 ns after the final
length sample. At reset counts SPI provides nine clocks and SQI
seven. The respective limits are 14,754,098 and 11,475,409 Hz.
Leading pads are receive slots, one per low address offset within
the DWORD. Include them in the first group of four when checking
the next fetch. Each following fetch needs 610 ns too. At quad
width a DWORD supplies eight clocks, limiting a continuous reset-count
read across a boundary to 13,114,754 Hz.

At 80 MHz the [SETCFG planner](../src/DirectRates.cpp) chooses these
triples in initial, within-DWORD and between-DWORD order. A serial
SETCFG sets the selected pair and the SQI pair before EQIO. Other
slots retain their defaults. On lane profiles `DirectCounts::read`
stays zero and `fastRead` describes the selected read opcode.

| Format | Read | Write |
| --- | --- | --- |
| DualData | 6/0/9 | 0/4/9 |
| DualIo | 12/0/9 | 0/4/9 |
| QuadData | 6/0/21 | 0/9/19 |
| QuadIo or SQI | 24/0/21 | 0/9/19 |

For example, quad input uses 24 initial bytes for 48 clocks before
the first sample on clock 49. Four data bytes and 21 gap bytes
give 50 clocks before the next DWORD. A write ending one byte
into a new DWORD has 19 boundary dummies and one data byte for
40 clocks, covering the 490 ns partial flush. Keep the final
[posted write hold](architecture.md#direct-ram-transfers) as well.
A configured 8192-byte aligned quad write needs 102384 slots.
Use `planDirect` with the actual port and storage capacities.

Sources are DS00003421B pp. 142-147, 167-178 and DS00003422B
pp. 163-168, 188-199, including tables 9-1 to 9-4 and figures
9-19 to 9-24. The internal timings remain preliminary. Verify the
asynchronous first output and sampling margin on the board.

## Pin and register timing

| Constraint | LAN9252 | LAN9253 and LAN9254 |
| --- | --- | --- |
| SCK high and low, minimum each | 5.5 ns | 5.5 ns |
| CS setup / hold / inactive minima | 5 / 5 / 50 ns | 5 / 5 / 50 ns |
| Data input setup / hold minima | 3 / 4 ns | 3 / 4 ns |
| SCK to output valid, maximum at 30 / 10 pF | 11 / 9 ns | 9 / 8.5 ns at 3.3 V, 13 / 12 ns at 1.8 V |
| CS inactive to output disabled, maximum | 20 ns | 20 ns |

See table 10-3 (52 p. 119) and table 9-4 (53 p. 178, 54 p. 199).
Use 20 MHz READ as a reference and **40 MHz FASTREAD** as the first
higher-rate target. At 40 MHz a half-cycle lasts 12.5 ns. A LAN9252
at 30 pF can use 11 ns of that, leaving only 1.5 ns for all other delays
at the nominal sampling edge. A LAN9253/54 at 1.8 V and 30 pF can take
13 ns. Establish the sampling point and board limit before enabling I/O.

At 80 MHz with 50% duty the half-cycle is 6.25 ns. Even 8.5 ns exceeds
that interval before trace delay and MCU setup time. Check the actual
sample point at the receiver. A serial clock ceiling alone gives no margin.

Separately, tables 5-2 and 5-3 (52 pp. 35–36, 53/54 pp. 43–44) give the
minimum time from one access until a dependent register reads correctly.

| After | Before reading | Minimum |
| --- | --- | --- |
| Write to any register | Same or affected register, unless listed below | 45 ns |
| FIFO data transfer, either direction | Its PRAM command register | 50 ns |
| Write IRQ_CFG | IRQ_CFG | 60 ns |
| Write INT_EN | INT_STS / IRQ_CFG | 60 / 90 ns |
| Write INT_STS | INT_STS / IRQ_CFG | 170 / 180 ns |
| Write PMT_CTRL | INT_STS / PMT_CTRL / IRQ_CFG | 160 / 165 / 170 ns |
| Write GPT_CFG | GPT_CFG / GPT_CNT | 55 / 170 ns |

The [private system executor](../src/SystemAccess.cpp) transfers one
aligned register DWORD or one FIFO burst in either direction per CS. After the final
DWORD the [compile-time check](../src/SystemTiming.h)
counts 50 ns with CS inactive and 24 clocks for the next opcode and address.
Even at 80 MHz this provides 350 ns against a maximum requirement of 180 ns.
SQI needs only about 125 ns, so a four-lane port must check the interval.
A BYTE_TEST dummy read is a complete command, distinct from dummy clocks
inside a command. The board owner certifies the sampling limit in
`boardLimitHz`. The driver compares actual SCK against that frequency
and the instruction ceiling.

The [host probe](host-probe.md) uses only the executor's read path.
Writes require a writable system selector. A single register write takes
seven bytes. A FIFO write takes three header bytes plus four bytes per
granted word sent. The enclosing operation owns field permissions and any engine
state. A failed write with possible bus activity leaves
`writePossiblyCommitted` set. Verify device state before any repeat.
In particular, raising CS during a partial direct-map system write can
corrupt the target (53 p. 166, 54 p. 187). Restore CS and bus ownership
first if `busNotReleased` is also set. A failed exchange ends that operation.

## Indirect access on 0x80

| Host address | Role |
| --- | --- |
| 0x0300 / 0x0304 | ESC control and status register (CSR) data / command |
| 0x0308 / 0x030C | Process RAM read address and length / command and availability |
| 0x0310 / 0x0314 | Process RAM write address and length / command and space |
| 0x0000 / 0x0020 | Read FIFO / write FIFO bases |

The chips allow access to process RAM through CSR DATA and CMD as well as
the FIFOs (52 p. 209, 53 p. 277, 54 p. 298). The driver uses CSR
commands for registers below `0x1000` and [FIFO transfers](reference/registers.md#indirect-fifo-transfers)
for images, reducing repeated setup. Check the [conflicting upper address
limits](reference/registers.md#process-ram-limits) before sizing a 53/54
compatibility transfer. Never switch paths automatically after a timeout.

For aligned DWORD transfers, address bits 15–14 select fixed (`00`),
increment (`01`) or decrement (`10`). Keep `11` out of this path.
Use fixed-address FIFO bursts or stop at the last alias. Eight consecutive
port addresses span only 32 bytes even when 16 words are available.
For a 96-byte aligned image, 24 DWORDs are needed. An initial count of
16 allows at most 16 before rechecking availability for the final eight.

**Worked call limit.** With one CS assertion per 64-byte full-duplex call,
an aligned WRITE with no dummy bytes fits `floor((64 - 3) / 4) = 15`
FIFO words. For a 112-byte image with sufficient live credits, the two
data commands can cost 63 and 55 bytes (15 + 13 words, each with a
three-byte header). Recheck credits before the second command. Smaller
counts require shorter bursts. Count address setup, command launch,
status polls and final completion separately. See the [owner
contract](architecture.md#driver-contract).

[`Controller::FifoWrite`](architecture.md#compatibility-fifo-control) sends
each granted burst to fixed address `0x0020` with the WRITE header
`02 00 20` and zero padding in unused lanes. With only five free slots
on the second grant, the example above takes 63, 23 and 35 wire bytes
if the next grant covers eight words.
Wait for BUSY clear and all 16 slots free before reporting completion.

The offline [`planFifoBurst`](../include/LAN925x/FifoPlan.h) helper takes
a validated profile, direction, original address and length, completed
DWORDs, current credits and total wire capacity. With a 64-byte call at
40 MHz a read fits 15 words on 52 and 14 on 53/54. Use `imageOffset`
and `imageBytes` for the logical slice. Skip or zero the first `firstLane`
lanes and unused trailing lanes. An empty result allows no transfer.
Distinguish zero credit from a bad declaration or completed range at
the caller. Keep the start and length unchanged across bursts. The
[regression tests](../tests/test_fifo_plan.cpp) exercise all four lanes
and offsets beyond 255. No FIFO engine is started.

`planFifoBurst` always uses the lower 4 KiB. For a declared
[process RAM window](architecture.md#process-ram-windows), pass the
same `FifoWindow` immediately after the profile to `planWindowBurst`.
Both helpers size a burst without checking manager ownership.

[Controller::FifoRead](architecture.md#compatibility-fifo-control) calls
the planner after each positive grant. At a 64-byte limit with enough
credits, 112 aligned bytes take two bursts. Each row gives the header
for the first command, followed by its data clocks. The second command
also addresses `0000`. Set the length to the new payload on 53/54 FASTREAD.

| Part and instruction | First MOSI header | Payload bytes per burst | Total wire bytes per burst | SI during data |
| --- | --- | --- | --- | --- |
| 52 READ | `03 00 00` | 60, 52 | 63, 55 | All zero |
| 53/54 READ | `03 00 00` | 60, 52 | 63, 55 | Zero except FF on the final byte of each burst |
| 52 FASTREAD | `0B 00 00 00` | 60, 52 | 64, 56 | All zero |
| 53/54 FASTREAD | `0B 00 00 38 00` | 56, 56 | 61, 61 | All zero |

The length counts every clocked payload lane, including discarded lanes.
Keep the one initial FASTREAD dummy even at a fixed port. See figures
10-4 and 10-5 on 52 pp. 107–108 and 9-6 and 9-7 on 53 pp. 152–153
and 54 pp. 173–174. A short frame can consume its last started DWORD.
Treat the entire attempted burst as possible when progress is uncertain.

### What a complete exchange costs

Take the [four-block memory map](reference/process-data.md#place-a-concrete-image)
and a LAN9252 in `0x80`. Read 16 command bytes at `0x1100` and write 112
measurement bytes at `0x1130`. Use standard READ, zero dummy bytes, fixed
FIFO addresses and a 64-byte call limit. Assume each status check succeeds
on its first attempt. The read has four words available. The write has at
least 15 free slots, then at least 13 on recheck. Every listed operation
has its own CS assertion.

| Phase | Read commands from SM2 | Write measurements to SM3 |
| --- | --- | --- |
| Confirm idle | Read `0x030C` | Read `0x0314` |
| Set address and length | `02 03 08 00 11 10 00` | `02 03 10 30 11 70 00` |
| Launch | `02 03 0C 00 00 00 80` | `02 03 14 00 00 00 80` |
| Confirm available words | Read `0x030C` | Read `0x0314` |
| First burst | `03 00 00` then transmit 16 zero bytes to receive the data | `02 00 20` plus 60 data bytes |
| Recheck and finish the payload | No further burst | Read `0x0314` then `02 00 20` plus 52 data bytes |
| Confirm completion | Read `0x030C` | Read `0x0314` |
| Total | 6 assertions, `5 × 7 + 19 = 54` bytes | 8 assertions, `6 × 7 + 63 + 55 = 160` bytes |

This script clocks **214 bytes for 128 cyclic bytes**. At 20 MHz the clocks
alone occupy 85.6 µs. At 4 MHz they occupy 428 µs. Each extra seven-byte
status read adds 2.8 µs at 20 MHz. Simultaneous RX and TX share the same
clocks. Add CS intervals, device waits, event service, stack work,
contention and acquisition separately. The example gives a lower bound
for this script under those assumptions. It cannot establish a cycle rate.

At **40 MHz** switch all eight reads (seven status words and one FIFO
read) to FASTREAD. Each adds one byte on LAN9252, giving **222 bytes
in 44.4 µs**. With the same `0x80` transactions on 53/54 each adds two
bytes, giving **230 bytes in 46.0 µs**. The six writes retain their
three-byte headers. These calculations assume default dummy counts and
the stated credits. They exclude every non-clocked interval.

## Direct access on 0x82

Only LAN9253/54 support this path. Use aligned, complete DWORDs for
system registers. A truncated direct-mode system write can corrupt a
register. In compatibility mode an incomplete final DWORD is invalid,
but prior complete writes can already have taken effect (§9.2.6.1 and
§9.3.1.2, 53 pp. 160, 166 and 54 pp. 181, 187).

For the core and process RAM, §§9.3.2.1–2 (53 pp. 167–172, 54 pp. 188–193)
change the meaning of address bits 15–14.

| Operation | Address control and edges |
| --- | --- |
| READ | `00/01/10` repeat, increment or decrement **bytes**. Drive FF on the final byte, even for one byte. |
| FASTREAD | `01` advances by DWORD and permits partial words. `00/10` require aligned full words. Discard `address & 3` initial pad bytes on an unaligned start. |
| WRITE | `00/01/10` select byte buffering with fixed, increasing or decreasing addresses. `11` selects incrementing DWORD buffering. CS release can commit a partial word. |

For example, FASTREAD of five bytes from `0x1001` starts with
`0B 50 01 05`. Account for the initial dummy clocks, one alignment byte,
five data bytes and any configured spacing. The alignment byte is absent
from the length field. A DWORD-buffered write starting at `0x1000` has the
header `02 D0 00`. These are framing vectors. Both require timing review.

### Direct timing

Enable `LAN925X_ENABLE_DIRECT_SPI` (off by default) for
[`planDirect`](../include/LAN925x/DirectPlan.h). It performs zero
exchanges. For example, on a synthetic LAN9253 profile with an external
configuration EEPROM and an opaque 64-byte port, plan a five-byte read.

```cpp
using namespace lan925x;
SpiProfile spi{Device::Lan9253, SpiPdi::Direct, 0x1234,
               0, 12'000'000, 12'000'000, true};
auto plan = planDirect(spi, {DirectCommand::FastRead, 0x1001, 5}, 64);
```

Only `plan.ready()` supplies a layout. Here `headerBytes` is four
(`0B 50 01 05`). Shift one zero dummy, discard one alignment byte,
then take five valid bytes. The entire session needs 11 bytes in each
direction. With `DwordWrite` at the same address the header is `02 D0 01`,
followed immediately by five payload bytes. The chip receives three
bytes in the first DWORD and two in the last. Allow 490 ns from the
third byte to CS rising, then keep CS inactive for `idleNs` (330 ns)
before **any** command, including an ID read. The returned gap includes
the 50 ns pin minimum. After an interrupted write the final unit can
differ. Resolve CS and allow for a possible full write before recovery.

The static planner accepts FASTREAD, byte and incrementing DWORD writes at
10 through 12 MHz with continuous clocks and reset dummy counts.
Pass the actual clock and the complete session capacity. Limit each
payload to 1–127 bytes within either the core (`0000–0FFF`) or process
RAM (`1000–2FFF`). A FASTREAD from `1003` with 127 valid bytes takes
135 wire bytes. Use the existing aligned system path above `2FFF`.
Planning checks address progression and timing only. Field permissions,
startup validation, buffer ownership and electrical margins still apply.
[Direct startup](architecture.md#direct-startup), passive reads,
User RAM and [process transfers](architecture.md#direct-ram-transfers)
use this profile. For every core or RAM write the controller reserves
two microseconds and checks for two observed ticks after retirement.
That covers 490 ns even when the first tick arrives immediately.

With the [long frame option](architecture.md#direct-rate-options) at reset counts,
`encodeDirectLength` covers 1 through 16,383. For 128 bytes from
`1003`, send the four `headerBytes` (`0B 50 03 80`), then the nonzero
`lengthHigh` (`01`), one dummy, three pads and 128 data bytes.
The total is 137 bytes. Figure 9-7 puts the status sample in
the first dummy at zero-based index 5. A WRITE uses `02 D0 03` and
128 data bytes. It has no length field. Even a valid wire length must
fit the requested window. A fixed FASTREAD can repeat an aligned DWORD
up to 4095 times. Consecutive RAM addresses cover at most 8192 bytes.

Static discovery uses upper-window system READ, starting at
`3064`. The first core request is `0B 41 40 01 00 00`. It requests one
PDI Control byte with incrementing address and one reset dummy. At
12 MHz the nine clocks after length allow 750 ns. No WAIT_ACK level,
event output or loaded configuration bit is needed. Compare `82`
before interpreting `0150`. Its polarity and drive bits describe the
pin even when the host never uses it. EEPROM status at `0502` uses
`0B 45 02 02 00 00 00 00 00`. Discard the dummy and two pads before
decoding the word.

`InsufficientClocks` identifies an internal wait violation.
`OutsideStaticProfile` means the checked intervals fit but the rate or
instruction lies outside the supported profile. READ is diagnostic only.
Check the `first`, `following` and `finalPartial` intervals separately.
Absent intervals are zero. Explicit dummy counts must match the selected
profile. With [held CS](architecture.md#held-cs-transfers), the reported
clock intervals exclude stops. Include `waitUs` for the additional budget.

Microchip labels the §9.3.2.3 timing values **preliminary** (53 pp. 172–175,
54 pp. 193–196). A host can wait or use a sufficiently slow clock, add dummy
bytes or use WAIT_ACK (53 p. 173, 54 p. 194). Count any overlap with serial
shifts only once.

**Start with the slow clock.** The table gives the highest clock that
covers each interval without WAIT_ACK, a pause or a changed dummy count.
The limits are derived from the values below, counted between sampling
edges, before output delay and receiver setup. They have not been measured.

| Command with default dummy counts | Limiting interval | Highest clock |
| --- | --- | --- |
| FASTREAD, first data or pad | 610 ns over 9 clocks | 14,754,098 Hz |
| FASTREAD, each further DWORD | 610 ns over 32 clocks | 52,459,016 Hz |
| READ, first byte | 370 ns over 1 clock | 2,702,702 Hz |
| READ, each further byte | 370 ns over 8 clocks | 21,621,621 Hz |
| WRITE, each further buffered byte | 250 ns over 8 clocks | 32,000,000 Hz |
| WRITE, each further full DWORD | 490 ns over 32 clocks | 65,306,122 Hz |
| WRITE, following partial DWORD of 1, 2 or 3 bytes | 490 ns over 8, 16 or 24 clocks | 16,326,530 / 32,653,061 / 48,979,591 Hz |

Divide clocks times one billion by the required nanoseconds and round
down to whole hertz. Figures 9-19 to 9-21 place the first sample one
clock after the last input bit plus any initial dummy clocks. The
first pad starts prefetch, so the pad belongs to the 32-clock interval.
A lone partial write has no preceding wait. Count only complete clocks
before CS rises for a following partial write.

The first `0x82` profile stops at 12 MHz. At that clock FASTREAD has
750 ns for the initial 610 ns wait. The nine clocks cover this internal
wait through 14,754,098 Hz. Electrical margins remain unverified. If a
clock exceeds an applicable limit in the table, meeting the wait requires
extra dummy bytes through SETCFG, a clock pause or WAIT_ACK.

After a core or RAM write, keep CS inactive for at least 250 ns plus
80 ns per additional byte in the **last internal write**. Byte buffering
always needs 250 ns, regardless of the total payload length. With DWORD
buffering, a final group of one to four bytes needs 250, 330, 410 or
490 ns respectively.

The SETCFG payload has 39 bytes. Tables 9-1, 9-2 and 9-3 agree
on indices 0 to 38. Only the last index printed in the command figures
differs. No instruction reads the settings back. Confirm them on a fixture by
counting the dummy bytes the chip expects.

With `LAN925X_ENABLE_DIRECT_RATES`, `planDirectConfig(spi, capacity)`
builds the 40-byte command **offline**. A third argument
of type `DirectCounts` checks a proposed configuration. The function
requires room for the whole command. It keeps unused instructions at
their reset counts. READ above 30 MHz remains unavailable. The table
shows the automatically selected initial, within-DWORD and between-DWORD
counts for four-wire SPI in that order. See [direct lane timing](#direct-lane-timing)
for the other formats.

| Actual SCK | READ | FASTREAD | WRITE |
| --- | --- | --- | --- |
| 12 MHz | 1/0/0 | 1/0/0 | 0/0/0 |
| 20 MHz | 1/0/0 | 2/0/0 | 0/1/1 |
| 40 MHz | unavailable | 3/0/0 | 0/1/2 |
| 80 MHz | unavailable | 6/0/3 | 0/2/4 |

At 80 MHz the first FASTREAD sample has 49 clocks and the next
DWORD has 56. WRITE shares one triple across both buffering modes.
Allow for CS rising after just one byte of a following DWORD. Four
boundary dummies and that byte give 40 clocks for the 490 ns wait.
The boundary count replaces the within-DWORD count after lane 3.
Insert no gap after the last byte. The same triples apply to system
registers. For example, at 25 MHz a system READ uses two initial
dummies, then four data bytes separated by one dummy each. Drive
SI high only during the last data byte. The idle gaps count toward
wire time and stay outside the FASTREAD length.

With [SETCFG startup](architecture.md#direct-rate-options) at 80 MHz,
first check BYTE_TEST, HW_CFG and ID_REV using nine-byte FASTREADs.
Send `01` and the 39 counts under one CS. Then send `0B 30 64 04`,
six dummy bytes and four data bytes with SI low. Expect
`21 43 65 87` in the last four bytes. Next send `0B 41 40 01`, six
zeros and one more byte for `82`. A failure at either check leaves
framing uncertain. Verify pin margins separately on a fixture.

| Interval | Timing requirement |
| --- | --- |
| Last address or length bit sampled to first read data ready | 370 ns for READ, 610 ns for FASTREAD |
| Rising edge after the first bit of the present unit launches to next unit ready | 370 ns per READ byte, 610 ns per FASTREAD DWORD |
| Last bit sampled to next last bit sampled | 250 ns between byte writes, 490 ns between full buffered DWORD writes |
| End of preceding DWORD to CS rising for a final partial DWORD | 490 ns |
| Pending core write before **any** new command | Allow 250 ns for the first byte plus 80 ns for each additional byte in that internal write |

WAIT_ACK must match the EEPROM setting, pin mux, polarity and drive.
Check pin 10 against PME and the emulation strap (53/54 tables 3-1 and
3-7 pp. 13, 24). Both configuration bits low disable it. On a reused
52 design check for a ground connection before enabling it. Allow up to
15 ns for a valid level after CS assertion or a wait assertion after SCK.
For a paused clock, the first data bit can appear asynchronously. Check
the actual sampling edge even with WAIT_ACK. CS release removes the drive,
so a level between commands cannot prove completion. See §§9.2.3, 9.3.2.1,
9.5 (53 pp. 145, 167–168, 177–178, 54 pp. 166, 188–189, 198–199).

Check PMT_CTRL bits 9:7 even when PME is disabled. A mapping of `010`
can remove the normal output (both pp. 52, 58). Figures 9-20/21 show
ACK high in the initial interval despite their active-high captions.
Use table 3-7, §9.2.3 and `0150` (53 p. 315, 54 p. 336) for the active
WAIT level. With open drain WAIT pulls low. Only push-pull has selectable
polarity. The driver declines the ambiguous `11` combination and the
disabled `00` combination for handshakes. Confirm levels and settling
on the actual board. If only ACK is sampled, the driver independently
waits two microsecond ticks before further data clocks. A stuck ACK
therefore cannot shorten the internal wait.

At 80 MHz with reset counts, a six-byte FASTREAD from `1003` sends
`0B 50 03 06 00` before the first stop. Receive three pads and one
byte, then four bytes, then one. Stop before each group. The first
nine clocks cover 112.5 ns, leaving 497.5 ns. Each further 32 clocks
leaves 210 ns. For WRITE send `02 D0 03` and the first byte together,
then four bytes, then one. The next DWORD needs another 90 ns, and
the final byte needs 390 ns more before CS rises. Waiting before
shifting that tail also covers an interrupted transfer. With SETCFG,
shift boundary dummies with the previous group so their clocks can
overlap the internal wait. See figures 9-19 to 9-21 and table 9-4.

At 80 MHz a single-lane DWORD takes 400 ns. Consecutive words alone
cannot cover either 610 ns or 490 ns. Slowing to 20 MHz still leaves
only 50 ns between sampling the final address bit and the next rising
edge. A continuous direct core READ with zero dummy bytes would sample
too soon for the 370 ns first-byte bound. The system-register BYTE_TEST
vector exercises a different path.

At 20 MHz a 96-byte payload takes 38.4 µs. An aligned write with a
three-byte header and zero dummies takes 39.6 µs of clocks, or 46.0 µs
for 112 bytes. Include arbitration, CS, waits, software, posted write
completion and other traffic in the deadline.
On failure preserve [possible effects and diagnostics](reference/registers.md#side-effects-and-diagnostics).
