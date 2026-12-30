# Prompt 40 — Run the console and cases on ESP32-S3

Status: COMPLETE
Revision: 1bf8b551424fc73f87a75d55420dcbae436779d6
Output: idf-exerciser
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the phase b base
`5ccd0d49b31e2c1c783fd6f1b35a6a2168ffbf38`.
Eligibility selected [40](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/40_idf-exerciser.md) with 39 complete.
Checked the [port](prompt_7.md) and [fixture runner](prompt_38.md) contracts,
the shared cases and console, SDK wait audit, package inputs and build list.
Results cover the working changes on this base. No public API, library
source, package inventory or workflow change. Prompt 40 owns no register
row. The example uses existing operations and the same case names.

The [checkout-only app](../../examples/esp_idf_bringup/README.md)
keeps the original one-shot probe. The exerciser needs a separate switch,
a board declaration and an exact first request. The non-I/O admission
check covers both revisions, compatibility PDI, four-wire SPI, board
ceiling, external EEPROM and six distinct GPIOs. The console uses one
application-owned polling port, the shared generation and firmware and
boot identities. Monitor output stays outside the runner stream.

- [Input service](../../examples/esp_idf_bringup/main/main.cpp) timestamps
  IRQ and one SYNC input and notifies the owner. No SPI in the ISR.
  [Service](../../examples/esp_idf_bringup/main/Exerciser.h) runs immediately,
  on wake or after a 50 ms tick wait. Two passes share a 4 ms deadline
  and at most 46 exchanges. Leave AL and SYNC causes with their owners.
  Only an explicitly allowed enabled timer cause gets a selective W1C.
  A failed dispatch stops service. The first CS time is the last software
  admission sample before a successful assertion request. Compare against
  physical CS in [70](../prompts/94_case-70-interrupt-capture.md).
- The separate bench build accepts one private frame only on explicit
  confirmation while closed. One clean exchange leads to fresh startup.
  A failed exchange stops without replay. Isolate, resolve bus and chip
  uncertainty and perform a fresh startup before subsequent use. An
  unconfirmed write can already have changed the chip. Follow the
  [recovery table](../architecture.md#recovery).

### Sources and review

Verified the local reference cache. Checked Microchip DS00001909A,
DS00003421B and DS00003422B in that order. Pin mux pages 12–16, 13–14
and 13–15 include the shared SYNC nets. IRQ configuration, NASR note 1,
status and enables on pages 57–61, 64–67 and 64–67 distinguish the
timer latch from reflected EtherCAT status. Checked AL mask and request
on pages 250/252, 321/323 and 343/345. READ stops at 30 MHz per table
10-3 note 3 on page 119 and table 9-4 note 11 on pages 178 and 199.
Load and sampling caveats remain in notes 4–5 and 12 respectively.
No board timing or pin assignment inferred.

Two parallel read-only reviews covered sources and rights, and independent
vectors. Verified findings in the pinned SDK and model.

- The cold IRQ gate and sources were disabled while the original model
  setup supplied both. Ordinary monitoring preserves the disabled default.
  Added an explicit `monitor ARM` selection requiring a compatible declared
  drive and isolated load. It enables EtherCAT and GP timer sources and
  sets the gate in at most three exchanges. Tests include the disabled
  default and lost replies to each setup write.
- Failed rechecks could print zero residuals. The app now marks completion,
  withholds unverified residuals and levels, and reports the failure offset.
  Tick conversion truncates at low rates. Clamp the wait to at least one
  tick. See the [wait audit](../reference/esp-idf.md#exerciser-waits),
  including timer sampling inside the ISR critical section. Independent
  supervision remains required.

### Local checks

- Strict GCC C++17 Debug, trapping UBSan, libstdc++ assertions, RTTI
  and exceptions off. With library options and console maintenance both
  off, then both on, six focused CTest suites passed in each configuration.
  Ran [idf_exerciser](../../tests/test_exerciser.cpp), idf_port,
  fixture_cases, console_wire, console_transcript and fixture_runner.
  All three model parts used synthetic revisions 1234h and 5678h, SPI
  80h mode 0, external EEPROM and both 20 and 40 MHz for exercise tests.
- Checked no board, bad pins and rate, coalescing, a wake during service,
  an asserted line, a missed edge, masked SYNC, repeated timer wrap,
  exact MOSI, CS and RX counts, exhaustion and subsequent polling.
  Interrupted timer clears and raw attempts cover refusal, short transfer,
  lost reply, late return, generation change and failed release. Checked
  open-controller refusal, independent controllers, one-shot startup and
  separate startup failure. Digital reset requires a new validation.
- A temporary SDK stub exercised the actual application entry point in
  42 host trials across READ, FASTREAD and bench configurations. Checked
  malformed selection, bare CR and CRLF, console generation, simulated
  GPIO callbacks, timeout service and bench selection. Corrected a test
  that inadvertently supplied LF after the intended bare CR.
- Both package extractions verified 62 files each. The standalone package
  check passed extracted header compilation, CMake target and source
  clients, disabled client and archive checks. Managed PlatformIO 6.2.0
  with native 1.2.1 ran the extracted 112-byte measurement consumer.
- The SDK wrapper could not activate esp-clangd. Process-local paths used
  installed ESP-IDF 6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`
  and Xtensa GCC 15.2.0. Supplied the installed ROM ELF directory on final
  reconfiguration to resolve the initial GDB initialization warning.
  No installation or global change. All seven ESP32-S3 builds passed.
  Matched copied code and selected board headers to the checkout.
  Three conflicting build selections failed configuration as intended.

[Map and binary checks](../../scripts/build_idf_examples.py) and Xtensa
nm confirmed the following. No image linked queued SPI submission.

| Image | Component objects built | Linked LAN925x code | Polling port | Console and GPIO handlers | Bench frame |
| --- | ---: | --- | --- | --- | --- |
| Packaged consumer | 31 | Yes | No | No | No |
| Offline exerciser | 31 | No | No | No | No |
| Driver omitted | 0 | No | No | No | No |
| Original declared probe | 31 | Yes | Yes | No | No |
| 20 MHz READ and 40 MHz FASTREAD | 31 each | Yes | Yes | Yes | No |
| 40 MHz bench with maintenance | 31 | Yes | Yes | Yes | Yes |

### Phase c review and corrections

The wrapper verified main equal to origin/main at the phase c base
`62ee0f50f84844edca2390b2aa092e3ebef6dcf5`.
Its phase b edit receipt on `5ccd0d4` passed inventory, whitespace,
native configure and build, 44 tests, eligibility, reports and repository
checks. Two fresh parallel read-only reviews covered sources and rights
and independent test vectors across the 17 changed paths. Rechecked
the default offline build, explicit board and mode selection, case
ownership, ISR separation, recovery and bench exclusion. Verified all
32 cached PDFs and revisited the data sheet pages above. The SYNC
acknowledgement notes extend to DS00003421B p. 324 and DS00003422B
p. 346. The monitor leaves both status reads to their owners.

Reproduced three reporting gaps with the chip model. Verified the
scheduling finding against the pinned SDK and image configuration.
The changes on this base affect the [monitor](../../examples/esp_idf_bringup/main/Exerciser.h),
[application](../../examples/esp_idf_bringup/main/main.cpp),
[tests](../../tests/test_exerciser.cpp), example guide, SDK audit and
this report and index. No package or driver change.

- A refused IRQ_CFG write hid the completed INT_EN update on all six
  part and speed combinations. Keep and report both operation results.
  The new sources can remain enabled even with zero bytes on the last call.
- Deadline expiry, clock reversal or a generation change during GPIO
  reads could leave the dispatch marked complete. Check all three
  through the last input sample. Preserve a completed timer clear and
  withhold residuals on failure. A stale dispatch stops before CS.
- Full-length late and reset bench transfers previously printed identical
  counts and zero errors. Record the independent observations including
  simultaneous reset, lateness and failed release. Never replay the frame.
- Continuous wakes can bypass every timed wait while the main task
  outranks the watched CPU0 idle task. The image uses 100 Hz ticks and
  a five-second task watchdog. Request one tick after four consecutive
  notified waits. Keep pending edges through that pause. See the
  [SDK audit](../reference/esp-idf.md#exerciser-waits).

### Phase c local checks

- Strict GCC C++17 Debug with trapping UBSan and libstdc++ assertions
  passed 44/44 with library options and maintenance off and 44/44 with
  both on. The temporary SDK stub passed 51 application trials, including
  twelve consecutive wakes per image with three pauses and retained edges,
  late GPIO sampling, final gate refusal and a late bench frame.
- Matched 62 inputs per existing extraction. Both CMake consumer modes
  passed for each. The native PlatformIO executable failed to load with
  Xtensa runtime DLLs first on PATH. It passed with the native compiler
  runtime first and in the ordinary host environment, reporting 112 bytes.
- The SDK wrapper still missed esp-clangd. Used process-local paths to
  the same installed 6.1.1 toolchain. Incremental builds of all seven
  images passed. Matched board headers and checked maps, binaries and
  Xtensa nm symbols against the table above. No trigger or SDK changes.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. The edit receipt on `62ee0f5` passed inventory, native build,
44 tests and repository checks. Clean acceptance on `1bf8b55` passed
whitespace, strict C++17 Release with options and maintenance off, 44/44
tests, the offline budget example, eligibility, reports, repository
integrity and 17 repository tests. The LAN9253 layouts used 592 and
640 bytes with four SyncManagers.

Two fresh parallel read-only reviews covered sources and rights and
independent vectors across all 17 prompt paths. Neither found a blocker.
Rechecked the SDK wait audit, component builds and the 32 cached PDFs.
For the timer clear, DS00001909A table 1-3 on p. 7 and INT_STS on p. 59
define WC. DS00003421B and DS00003422B p. 66 mark the same bit W1C.
The test frame selects only bit 19.

- Trapping UBSan passed 44/44 with both switches off and 44/44 with both
  on. Rebuilt the SDK stub and passed 51 application trials. In 24 more
  simulated boots, all four requests left GPIO and SPI untouched with
  no board, an invalid or shared pin, an unsupported rate, a low board
  ceiling or unverified wiring.
- A temporary chip-model sweep injected six faults at each of 46
  exchanges for all three parts and both speeds. All 1,656 dispatches
  stopped at the injected fault without replay. Checked call counts,
  CS, timing, reset, release and previous timer clears.
- All 18 simulated raw writes passed open-controller refusal, one
  closed-controller clear followed by startup, or lost reply after
  clear without replay. The temporary test initially expected 51 startup
  exchanges for every part. The [startup formula](../architecture.md#compatibility-startup)
  and extra 0150h read give 55 on LAN9253/54 and 51 on LAN9252 with
  immediate readiness. Corrected the test expectation and reran the sweep.
- Matched 62 inputs in each existing package extraction. Both CMake
  consumer modes per package and the native PlatformIO client passed.
  The SDK wrapper still lacked esp-clangd. Process-local paths to the
  installed ESP-IDF 6.1.1 tools supported all seven incremental builds.
  Rechecked source copies, board headers, object counts, maps, binaries
  and ELF symbols against the table above. Only the bench image contained
  the private frame and its command.

Only this report, the index and the ledger changed at closure. First CS
remains a software estimate. Independent supervision and fixture admission
are required before physical use.
Hosted CI deferred. Clang and ASan unrun. No port access, target execution,
flashing, measurements, interoperability or conformance evidence.
