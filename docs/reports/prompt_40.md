# Prompt 40 — Run the console and cases on ESP32-S3

Status: PARTIAL
Revision: 5ccd0d49b31e2c1c783fd6f1b35a6a2168ffbf38
Output: idf-exerciser
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [40](../prompts/40_idf-exerciser.md) with 39 complete.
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
  physical CS in [70](../prompts/70_interrupt-capture.md).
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

Phase b focused checks passed. Wrapper native and repository receipt,
fresh phase c review and clean phase d acceptance remain pending.
Hosted CI deferred. Clang and ASan unrun. No port access, target execution,
flashing, measurements, interoperability or conformance evidence.
