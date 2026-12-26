# Prompt 23 — Service one bounded pass of pending AL events

Status: PARTIAL
Revision: 8e156cad882f45dfad144439261084f0689f503a
Output: event-service
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [23](../prompts/23_al-events.md) with 22 complete.
Checked the [AL Control](prompt_15.md), [mapping](prompt_16.md),
[buffer](prompt_21.md) and [host IRQ](prompt_22.md) producers against the
controller, access rules, tests and packaging. These focused results cover
the working changes on that base for four-wire Microchip SPI `0x80`,
external configuration EEPROM and synthetic revisions of all three parts.

- [EventRegisters and EventPass](../../src/Events.cpp) share the existing
  CSR session, field rights, deadline and polling logic. The [public
  API](../architecture.md#al-event-service) keeps raw AL words, implemented
  causes and routed pending bits separate from ECAT observations. The
  mask write requires readback. A lost or mismatched verification keeps
  the write obligation. The three source and package lists include the file.
- One caller-driven pass allows a poll, individual explicit actions and
  one recheck. Each call uses at most three exchanges. With N polls per
  wait and M managers the CSR bound is `(5 + M) * (N + 3)`. One approved
  buffered read adds at most `3 + W + (W + 1) * N` for W padded words.
  Separate stack actions have their own bounds under the same deadline.
  [Controller startup](../../src/Controller.cpp) invalidates paused passes.
  No SPI runs in an ISR. There is no task, handler or stack dispatch table.
- Extended [ChipModel](../../tests/support/ChipModel.h) first for ECAT
  observations and AL mask routing including pin deassertion. Updated
  all four [inventory](../reference/chip-inventory.json) rows with
  `al_events` and the [generic write refusals](../../tests/test_csr_write.cpp).

### Source and effect review

Verified all 32 cached PDFs offline and checked these [Microchip
editions](../reference/README.md), including the register notes.

| Evidence | LAN9252 DS00001909A | LAN9253 DS00003421B | LAN9254 DS00003422B |
| --- | --- | --- | --- |
| CSR command | 218 | 288 | 309 |
| AL Control note 8 | 239 | 308 | 329 |
| Event masks and requests | 250–253 | 321–324 | 343–346 |
| Manager status and Activate | 274–275 | 345–346 | 367–368 |

Only 0204 permits a PDI write among these four event registers. Its
32-bit reset mask `00FFFF0F` leaves activation, EEPROM emulation and
watchdog off the line. Enable or poll them. The 16-bit ECAT mask at
0200 is read-only to the PDI. Neither request read acknowledges events.

- Bit 0 uses [AlDl](../../src/AlDl.cpp) for one 0120 word. Reading
  either byte can release the request.
- Bit 4 uses [Mappings](../../src/Mappings.cpp) to consume +6 once per
  implemented manager under continuous ownership. The chip supplies
  one shared bit. Compare defined bits `C3` against caller-supplied
  previous levels. A toggle back can hide a change. Retain manager
  bitmaps for differences, completed reads, captured replies and
  possible reads, including partial sweeps.
- For bit 8 + n, a permitted buffered PDI read goes through
  [BufferTransfer](../../src/PramEngine.cpp). The first byte can
  consume a write notification before host data arrives. Other transfers
  and [other causes](../reference/events-and-clocks.md#who-acknowledges-each-al-event)
  remain with their owners. No acknowledgement through host INT_STS.

Two fresh parallel read-only reviews checked source rights and independent
vectors. Both confirmed the rights and consumption paths. The vector
review distinguished a masked event from a dropped routed edge and
requested a second controller. Added both cases. Documented net changes
and the destination lifetime through retirement as the source review advised.

### Phase b checks

- [al_events](../../tests/test_al_events.cpp) compares exact wire bytes,
  CS and RX counts at 20, 30, 30.000001, 40 and 80 MHz. With one poll,
  writing `81324567` stages `02 03 00 67 45 32 81`, launches
  `02 03 04 04 02 04 80` and takes eight exchanges including readback.
  Checked reset routing, reserved bits, readback mismatch, abandonment,
  frozen time, reentry, restart and a timer poll after a dropped edge.
- At `0401` consumed AL Control once and raised bit 6 during the SM2
  launch with IRQ held high. Withdrew the image immediately after
  launch. A clean drain rejected the image and the eight-exchange
  recheck found `0040`. A lost launch reply or failed CS release stopped
  access. Restored bus ownership where needed, aborted the owned FIFO,
  revalidated and polled without another SM2 read. Verified a new
  activation during clear and a lost AL Control reply.
- Seven faults at each frame covered 504 register pair and 560 grouped
  activation cases. Refusal, short, lost, late, reset, failed release
  and combined errors preserved progress and separate native and cleanup
  results. Checked `csrCommandOutstanding`, `writePossiblyCommitted`,
  `busNotReleased`, `fifoEngineActive` and `bufferPossiblyOpened`
  against [recovery](../architecture.md#recovery). The synchronous port
  leaves `transferNotRetired` clear. Retained possible handshakes and
  withheld failed samples.
- GCC 15.1 strict C++17 Debug, trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed all 25 suites and isolated headers with
  all options off and on. Inventory passed 309 rows, 132 selectors and
  11 rejection cases.
- Verified 49 files per extraction. Managed PlatformIO 6.2.0 and
  isolated 6.1.19 native clients passed with cached tools. Both CMake
  consumer modes passed. Six optimized NDEBUG UBSan runs on the two
  PlatformIO and one ESP-IDF extractions passed the event suite and
  a temporary sweep of all 528 manager subsets each, options off and on.
- The ESP-IDF wrapper lacked esp-clangd during activation. Used the
  side-by-side 6.1.1 environment helper, process-local paths, SDK Python
  and Xtensa GCC with the workflow pin. Set the SDK version for Component
  Manager after the first invocation failed. Verified 18 component
  objects, ELF and binary in each ESP32-S3 consumer, offline bring-up
  and declared compile-only build.

Phase c still requires independent review of the entire checkpoint and
the wrapper receipt. Leave phase d acceptance open. Hosted CI deferred.
No Clang, ASan, physical, interoperability or conformance evidence.
[Prompt 69](../prompts/69_manager-capture.md) covers physical buffer
handoff and [70](../prompts/70_interrupt-capture.md) covers IRQ timing.
