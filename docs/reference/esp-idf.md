# ESP32-S3 SPI adapter review

Scope is ESP-IDF **v6.1.1** on ESP32-S3, source
[051e4c4e](https://github.com/espressif/esp-idf/tree/051e4c4eb20346e043cdd47bc388fde75ff8af63).
The [component example](../../examples/esp_idf/main/main.cpp) runs the
portable calculation offline. The separate [bring-up app](../../examples/esp_idf_bringup/README.md)
binds either the read-only probe or the fixture exerciser to SPI2
only on explicit request. A separate board declaration selects HBI.

## Dual-ALE parallel HBI

The S3 [i80 configuration](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_lcd/include/esp_lcd_io_i80.h)
supplies WR, DC, data pins and a DMA transmit queue. The
[i80 implementation](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_lcd/i80/esp_lcd_panel_io_i80.c)
registers transmit operations. The S3 camera input samples against an
external pixel clock and provides no HBI ALE, RD or WAIT_ACK sequencer.
The [example port](../../examples/esp_idf_bringup/main/ParallelPort.h)
uses banked GPIO level and output-enable registers through the
[SDK LL implementation](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hal_gpio/esp32s3/include/hal/gpio_ll.h).
The pad filter starts from the SDK's 49-pin S3 mask and excludes straps,
native USB, flash and PSRAM candidates, and the UART0 console pair.

Initialization configures the GPIO mux with outputs disabled, sets idle
control levels, then enables only controls. A section saves and restores
the local interrupt mask. There are at most two ALE phases with 16 AD
pins, one data strobe, and one release. Each programmed pin delay is
at most 1 µs. A handshaked strobe can poll at most 32 times after the
planner's WAIT validity delay and stops polling after 8 µs or the operation deadline,
whichever comes first. The cycle advertises a 200 µs admission budget
for latch, data, release and recovery. MMIO and clock sampling add
execution time. The owner must serialize the bus, allow for preemption
between callbacks, and qualify the budget on the target. The port checks
time and generation at the address boundaries, before the data strobe,
while polling WAIT_ACK and before publishing the sample. On a fault it
finishes any active strobe and parks the pins. The release callback
can confirm that cleanup after the deadline.

The adapter measures minimum pin delays with CCOUNT using the S3 maximum
240 MHz conversion. It orders GPIO writes before the delay. After ALE
falls, it observes the hold time, turns off AD drive and observes the
ALE-to-strobe interval. It samples a read with the host's data drivers
disabled. It ends the strobe and waits for recovery and high impedance
before it can drive AD again. A posted write with WAIT enabled also meets
the fixed bound for a possible preceding write before accepting an idle
WAIT input. No clock rate, electrical margin or worst-case interrupt
latency is inferred from a compiled image.

## First high-speed trial

Use a dedicated general-purpose host. Keep clocks, pins, reset control
and device selection with the board owner. Compare an actual 20 MHz
READ with a 40 MHz FASTREAD before any attempt at higher rates.
For LAN9252 at 40 MHz issue the [eight-byte probe frames](../host-probe.md)
with both lengths set to 64 bits. Reject a clock mismatch before CS.
The SDK reports its divider calculation. A scope at the receiver must
still establish setup margin and the effect of routing and load.
At 80 MHz the nominal half-period is shorter than even the fastest
[listed worst-case output delay](../spi.md#pin-and-register-timing).

## One owner, one wire command

Use the [ESP32-S3 SPI master guide for this SDK](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/api-reference/peripherals/spi_master.html)
with the exact target source. Let one application service serialize access
to a device, protect a whole operation on that ESC and account for other
devices sharing the bus. A device with the wrong clock phase, pin route or
chip select cannot stand in for the ESC. Keep any ISR to a notification.

A simple candidate for four-wire SPI is one full-duplex transaction for
each complete command. Set SDK command, address and dummy lengths to zero.
Build all wire bytes in TX. This preserves incoming address-phase status
and allows explicit MOSI values during reads. SDK command and address
phases discard simultaneous input. ESP32-S3 half-duplex cannot combine
both TX and RX data phases in one transaction. See the [transaction
checks](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1094-L1148).

For a standard LAN9253 `0x80` BYTE_TEST read with default dummy settings,
the [seven wire bytes](../spi.md#cold-start-and-register-spaces) are
`03 00 64 00 00 00 FF`. Set both `length` and `rxlength` to **56 bits**.
Keep CS low throughout. Check RX bytes 3–6 against `21 43 65 87`.
The four-byte inline fields cannot hold this frame. For LAN9252 the last
TX byte is zero in this vector. Never use an RX-only operation that leaves
the required last-byte value uncontrolled.

## Fit the controller and the adapter

The [S3 peripheral buffer](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/soc/esp32s3/include/soc/soc_caps.h#L294)
is 64 bytes. [Bus initialization](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_common.c#L936-L951)
sets this limit when DMA is disabled. A caller can impose a smaller limit.
With headers included as data and a 64-byte limit, use the smaller of the
wire capacity and the **current** number of FIFO words available.

| 0x80 example with default dummy settings | Bytes before data | Maximum whole FIFO words per call |
| --- | ---: | ---: |
| Standard READ or WRITE | 3 | 15 |
| LAN9252 FASTREAD | 4 | 15 |
| LAN9253/54 FASTREAD with a one-byte length | 5 | 14 |

For the [112-byte aligned write](../spi.md#indirect-access-on-0x80),
15 + 13 words require two data commands of 63 + 55 bytes if credits permit.
At 20 MHz they occupy 47.2 µs of wire time, or 23.6 µs at 40 MHz. Add the separate
setup, launch, credit checks, completion, CS gaps and scheduling. The
[two-direction example](../spi.md#what-a-complete-exchange-costs) includes
the register commands. For
`0x82` verify [first data and inter-word waits](../spi.md#direct-timing)
independently. A clean host ID read cannot validate direct RAM timing.

If a frame spans SDK transactions, `SPI_TRANS_CS_KEEP_ACTIVE` requires
prior acquisition for [queued](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1214-L1221) and
[polling](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1383-L1399) calls. Manual GPIO CS also needs
exclusive bus access across the entire frame, defined idle levels and
a recovery plan for a delayed final clock. Prefer a legal shorter command
where possible. Never split the middle of an operation by pulsing CS.

## A timeout leaves work to finish

The [portable contract](../architecture.md#driver-contract)
requires bounded calls and no retained borrowed buffers. SDK timeouts are
specific to the operation being waited on. Inspect these functions before
claiming a deadline.

| v6.1.1 source | Consequence for the binding |
| --- | --- |
| [Queue and result](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1206-L1280) | A queue-space timeout leaves the new request unsubmitted. After successful enqueue, a result timeout leaves the request outstanding until its completion is retrieved. |
| [Transmit and acquire](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1283-L1315) | `spi_device_transmit` uses `portMAX_DELAY` twice. `spi_device_acquire_bus` rejects a finite wait. |
| [Polling start](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1366-L1409) | Also requires `portMAX_DELAY`. Checking a deadline before the call cannot bound lock acquisition. |
| [Polling end and polling transmit](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1413-L1459) | The timeout return precedes descriptor cleanup, clearing polling state and releasing the implicit lock. The convenience wrapper uses indefinite waits. |
| [DMA setup](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1178-L1203) and [alignment handling](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_common.c#L429-L475) | Unsuitable buffers can cause allocation and copying. `SPI_TRANS_DMA_BUFFER_ALIGN_MANUAL` asks the driver to reject incompatible buffers. Check target, memory and cache alignment. |

## Polling port waits

The [S3 implementation](../../examples/esp_idf_bringup/main/main.cpp)
uses one device with explicit acquisition. In the minimal build the
[console](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_stdio/stdio_syscalls_simple.c#L20-L62)
reads up to the requested byte count and returns an error on empty input.
The one-shot probe clears the stream error and requests a one-tick delay each time.
The request loop has no overall limit. Neither that loop, SDK resource
allocation nor console output runs inside the probe budget. The
[ROM character calls](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_rom/include/esp_rom_serial_output.h#L30-L57)
give no wall-time guarantee. Registration allocates
[internal queues](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L521-L535)
even for a polling device. The example uses the minimum depth of one and
never submits a queued transaction. No PM lock is enabled in the tested build.

| Path in the pinned SDK | Wait and consequence |
| --- | --- |
| [First device registration](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L433-L445) → [driver setup](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L313-L334) → [HAL initialization](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hal_gpspi/spi_hal.c#L14-L38) | Zero-initialized interrupt affinity avoids the cross-core call. On [S3](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hal_gpspi/esp32s3/include/hal/spi_ll.h#L51) both initialization and idle-level setup spin on the same update bit as launch. Supervise initialization before the probe deadline starts. |
| [Clock sample](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_timer/src/esp_timer_impl_systimer.c#L68-L75) → [SYSTIMER](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hal_systimer/systimer_hal.c#L44-L60) | No timeout on snapshot validity or the consistent low/high/low read loop. Cover observations with the supervisor too. |
| [Acquire](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hw_support/spi_bus_lock.c#L770-L806) → [device semaphore](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hw_support/spi_bus_lock.c#L604-L616) | Preparation takes zero ticks. Contention can wait indefinitely. Reserve SPI2 even between commands. |
| [GPIO level](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_gpio/src/gpio.c#L249-L254) and [ROM delay](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_rom/include/esp_rom_sys.h#L85-L91) | Direct level write. Finite 1 µs delay requests once after configuring CS high and three times per complete frame. Scheduling, ROM calibration and electrical timing require independent evidence. |
| Polling start with [bus already acquired](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hw_support/spi_bus_lock.c#L834-L859) | Skips the second acquisition. No background work is expected, but waiting for it requires an infinite timeout. |
| [Launch](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L802-L842) → [HAL](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hal_gpspi/spi_hal_iram.c#L228-L232) → [S3 hardware](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hal_gpspi/esp32s3/include/hal/spi_ll.h#L287-L313) | CPU buffer copies are length limited. The configuration update bit can stall before launch. There is no timeout. |
| Polling end and [explicit release](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1337-L1364) | Completion spins on hardware. The unsigned tick difference cannot exceed `portMAX_DELAY` here. Success fetches RX and clears polling. Unlock has no completion wait or return code. SDK critical sections carry no wall-time guarantee. |

The binding always calls polling end after successful start, including a
late start. A finite end timeout would leave a live borrow. Unexpected
failure of this indefinite non-DMA end enters the fatal path without
returning a transfer. The independent watchdog or reset must cover stuck
calls and isolate the device. A supervisor timeout never proves retirement.

For [optional direct transfers](../../examples/esp_idf_bringup/README.md#optional-direct-transfers)
the port acquires SPI2 once. Hardware CS remains disabled. Manual CS stays
low across successive polling transactions. In v6.1.1
[polling end](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L1413-L1449)
clears the polling state while retaining the explicitly acquired bus.
Retire each slice before reusing the 64-byte staging arrays. Check the
deadline and generation again before starting another slice. A GPIO
sample after software and driver delay can miss a short WAIT pulse.
Include the [timed fallback](../spi.md#direct-timing) in the budget.
The same independent supervisor requirement applies across the entire CS.

## Half-duplex lane mapping

The [optional S3 port](../../examples/esp_idf_bringup/README.md#optional-multi-lane-probe)
uses SPI2 in mode 0. Wire SIO0 through SIO3 to D, Q, WP and HD.
Leave the bus capability flags zero after validating the GPIOs.
In v6.1.1 the [QUAD bits also occur in OCTAL](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/include/driver/spi_common.h#L61-L65).
The [routing code](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_common.c#L690-L797)
detects the four pins automatically. Explicit QUAD flags can also
select the octal mux after quad setup. For example, on GPIO12 this
would replace FSPICLK with FSPIIO6. See the [S3 mux functions](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/soc/esp32s3/register/soc/io_mux_reg.h#L241-L245).

The [planner](../../examples/esp_idf_bringup/main/LanePlan.h) translates
the [wire phases](../spi.md#multi-lane-instructions) to extended polling
descriptors. DIO or QIO selects two or four lines. Separate
[multiline flags](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L765-L798)
apply that width to the command and address independently. Pack the
address and any length most significant byte first. Leave payload
bytes in wire order. Each launch enables at most one data direction.

| Opcode hex | S3 mapping at the admitted clocks |
| --- | --- |
| 3B / 32, 6B / 62 | Serial opcode and address, dual or quad data. For reads append one zero byte to the address field. |
| BB / B2 | Serial opcode, dual address and data. For BB append two zero bytes on LAN9252. On LAN9253/54 send them in a second launch. |
| EB / E2 | Serial opcode, quad address and data. EB sends four zero bytes in the second launch. |
| 0B / 02 in SQI | All quad. 0B sends three zero bytes in the second launch. |
| 38, FF | Command only. Serial EQIO. RSTQIO uses serial in SPI or quad in SQI. |
| 01 | Command then 39 output bytes at the command width. The direct rate option can issue serial SETCFG during startup on LAN9253/54 at 10 MHz. |
| 03, serial 0B and serial 02 | Outside the lane interface. Use the four-wire port. Half duplex cannot provide simultaneous MOSI and MISO for READ termination or early samples. There is no SQI 03. |

No opcode emitted by the lane controller at these settings needs a
third launch. The [S3 register](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/soc/esp32s3/register/soc/spi_struct.h#L29-L103)
has a five-bit address length minus one. The [low-level driver](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hal_gpspi/esp32s3/include/hal/spi_ll.h#L1008-L1083)
left-aligns at most 32 bits. Hardware dummy output defaults off.
Use zero SDK dummy cycles and `SPI_DEVICE_NO_DUMMY` to suppress
[automatic compensation](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hal_gpspi/spi_hal_iram.c#L137-L181).
Drive the required zeros explicitly. If the combined field exceeds
32 bits, retire the header under low CS, check time and generation
again, then use an eight-bit zero command and the remaining zeros
as address bits immediately followed by RX. The pause precedes all
initial dummy clocks. There are eight such clocks in SPI and six in SQI.

Release the data lines after the final rising dummy edge and before
the falling edge that launches data. No software intervention occurs
at that boundary. The register setup cannot prove electrical release,
line order or sample margin. Measure these and the pause under load in
[case 80](../prompts/94_case-80-lanes-capture.md). Apply the same independent
supervisor, retirement and CS rules as for four-wire polling.

## Exerciser waits

The [exerciser](../../examples/esp_idf_bringup/README.md#fixture-exerciser)
uses raw ROM RX to preserve CR until LF. The minimal stdin above turns
each CR into LF. Empty input costs a one-tick delay request. Input,
boot identification and synchronous printing run outside chip operations.
The [random sampler](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_hw_support/hw_random.c#L53-L102)
waits on the CPU cycle counter. Supervise these calls too.

The [GPIO service](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_gpio/src/gpio.c#L517-L606)
allocates handlers at registration. Use ordinary edge interrupts on the
owner core. Flash activity can delay service. Inside a critical section
the ISR samples the same SYSTIMER as the owner. Its snapshot loop has
no timeout. An independent supervisor must cover the ISR and task,
including spin locks. The ISR sends a task notification after releasing
the lock. A pending notification can cause an extra poll. One batch
preserves the first timestamp per source, with no promise of capturing
every edge. The finite tick wait covers only the interval between
reporting and the next poll. Leave the owner alive on failure if a
handler may still hold its task handle.

With the default CPU0 affinity the
[main task](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_system/include/esp_task.h#L54-L57)
outranks idle. A nonzero
[notification count](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/freertos/FreeRTOS-Kernel/tasks.c#L5741-L5785)
skips the blocked state. Under sustained input, even a long UART print
can leave the task runnable and starve the watched idle task. After
four consecutive notified waits the owner requests a
[one-tick delay](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/freertos/FreeRTOS-Kernel/tasks.c#L1579-L1611)
outside the dispatch. This gives idle a scheduling opportunity. Measure
actual latency, coalescing and watchdog margin under the declared load.

## Other designs

A possible application design uses a bounded queue and preallocated
adapter-owned descriptors and buffers. Copy TX before acceptance. Keep
the descriptor, both buffers and any callback context alive until completion
is retrieved. On expiry return an uncertain result, inhibit reuse of the
device and let the owner finish or isolate the failed path within a separate
recovery bound. Never let a late RX write reach a returned stack frame.
Do not start a new generation until the old hardware transaction is retired.
A worker blocked inside an SDK call still needs an independent recovery
mechanism. This design remains to be demonstrated.

For DMA start with internal DMA-capable storage, 32-bit alignment and
sufficient rounded storage for RX. Validate the actual alignment rules
against the chosen configuration. Round **storage**, never add unrequested
wire bytes. Exercise the short seven-byte case, misaligned buffers,
allocation failure and an expired queued operation before enabling DMA.

## Evidence for a target claim

- Record SDK commit, target, tick rate, bus and device settings, interrupt
  core, GPIO routing, CS ownership and load. Log the [actual frequency in
  kHz](https://github.com/espressif/esp-idf/blob/051e4c4eb20346e043cdd47bc388fde75ff8af63/components/esp_driver_spi/src/gpspi/spi_master.c#L639-L648) and compare the measured clock.
- Scope first-bit timing, last-byte MOSI, CS setup and release and any
  inter-call pause. Include the ESC output delay, PCB, level shifters,
  routing and receiver setup in the [timing budget](../spi.md#pin-and-register-timing).
- Measure blocking and completion separately under other bus activity,
  flash operations and interrupt load. Force queue saturation, lost or
  late completion and reset during transfer. Check for stale publication,
  retained grants, buffer reuse and unintended write replay.
- Keep the ESC-only and no-ESC application builds separate from the
  [offline package checks](../verification.md). Record the qualified maximum
  command and end-to-end times only after a test on the declared hardware.
