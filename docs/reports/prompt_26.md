# Prompt 26 — Observe, acknowledge and configure SYNC0 and SYNC1

Status: PARTIAL
Revision: d49ab307d7a9565eccb617619ab1ce654a7b9da0
Output: sync-pulses
Checks: PASS

## Evidence

### Phase b delivery

The dispatch receipt matched main and origin/main at the revision above.
Eligibility selected [26](../prompts/26_sync-pulses.md) with 25 complete.
Checked the [host IRQ](prompt_22.md) and [clock](prompt_25.md) producers,
CSR session, field assignments, model, tests and package inputs.
The following focused checks cover working changes on that base for
LAN9252, LAN9253 and LAN9254 with synthetic revisions, four-wire
Microchip SPI 0x80 and an external configuration EEPROM.

- Extended the [chip model](../../tests/support/ChipModel.h) first.
  It accepts independent time and pulse stimuli, models single shot,
  timed duration and relative SYNC1 timing, and releases only the
  selected level and mapped event. No physical jitter or clock lock
  is simulated.
- Added [Controller::SyncPulses](../../src/SyncPulses.cpp) and
  [public types](../../include/LAN925x/Controller.h), operation IDs,
  session access, CTest registration and the CMake and package exports.
  The [API guide](../architecture.md#sync-pulses) covers bounds, ownership,
  event routing and recovery. Updated support, verification, the clock
  reference, README and change log.
- The [inventory](../reference/chip-inventory.json) records tests for
  all nine owned rows, plus observation evidence for 0151, 0982 and
  0990. The status rows describe consuming operations. The routing
  row cites package and SPI routing tables. EEPROM configuration remains
  with prompt 42. The disputed start write stays with prompt 44.

### Primary sources and review

Verified all 32 cached PDFs offline and checked these
[Microchip editions](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pads, routing and PDI | 12–16, 197, 242 | 13–14, 262, 311 | 13–15, 283, 332 |
| PME mux, digital reset and READY | No PME pad | 50, 52, 58–59 | 50, 52, 58–59 |
| CSR read and write figures, alignment note 4 | 209–210 figs. 12-10/11, 218 | 277–278 figs. 11-12/13, 288 | 298–299 figs. 11-12/13, 309 |
| EEPROM routing, AL request | 247, 252 | 317, 324 | 338, 346 |
| Cyclic control through both cycle times | 282–286 | 353–357 | 375–379 |

The package tables and DS00003644B p. 2 resolve the checklist reversal
on p. 30. SYNC0/1 use 34/18 on 52 and 53, 43/22 on 54. On SPI the
displaced LATCH has no documented alternate on 52, is held low on 53,
and moves to 65/66 on 54. Board continuity remains unverified.

Pulse length notes 39/43/43 describe the EEPROM setting. At zero,
an explicit PDI byte read at 098E or 098F releases that channel even
with ECAT control. Treat a channel with neither pad nor AL route as
absent. An AL-only route can coexist with a LATCH input. A local
wakeup supplies no proof of an edge. For timed pulses the AL request
table mentions a status read but the status tables restrict use to
acknowledge mode. Refuse the read and verify timed event behavior on
[bench 71](../prompts/71_clock-capture.md).

Activation and both cycle writes require 0980 bit 0 set. The caller
keeps assignment stable through completion. Activation bit 7 can
generate an immediate signal. The 0990 write note requires bit 0
of 0980 clear and names auto-activation for extension where Activation
has a separate bit 4. No start time writes. Next times use independent
high-low-high system time reads. Changed high words invalidate the
sample. Equal words cannot exclude replacement and return.

Two fresh parallel read-only reviews covered source rights and
independent test vectors. Both identified reserved PME selectors 5–7.
The vector review also found the model lost the selector on digital
reset. Reproduced both failures with new tests on 53/54. A reserved
selection now stops at PMT_CTRL, before CSR traffic. The
[IRQ model](../../tests/support/IrqModel.h) retains the NASR map, type
and polarity through digital reset. From 01C6 the
[reset regression](../../tests/test_host_irq.cpp) sees 01C4 after
digital reset, zero after chip reset and 01C6 after core reset.
Added the opposite first-pending vector and rollover on both sides
of the low read.

### Focused checks

- [sync_pulses](../../tests/test_sync.cpp) exercised all parts at 20,
  30, 30.000001, 40 and 80 MHz with exact MOSI, CS, RX, counts and
  model effects. Checked all 256 routing bytes and all 256 Activation
  writes per part. Three separate temporary builds swapped the package
  pins for one part each. Each failed the ordered routing check.
  Checked single shot, maximum cycle, a 32 ns relative offset crossing
  the low word, simultaneous requests, masked AL without IRQ, a second
  controller, reentry, wire admission and stalled time.
- Injected refusal, short transfer, lost reply, late return, reset,
  failed release and combined errors at every frame. Failed staging
  can leave `writePossiblyCommitted` without a target effect. A lost
  launch can also leave `csrCommandOutstanding`. A failed release adds
  `busNotReleased`. Native and cleanup errors stay separate. No unretired
  transfer, FIFO or buffer obligation. Losing DATA after status completion
  leaves `statusRead` completed and no usable level. Revalidated after
  bus and engine recovery without replaying a release or debug pulse.
  [Model rights](../../tests/test_chip_model.cpp) and
  [generic write refusals](../../tests/test_csr_write.cpp) cover 0990.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 28 suites with
  features OFF and ON. Inventory checks passed 309 rows, 132 selectors
  and all 11 rejection cases.
- Checked all 52 files in each fresh extraction. PlatformIO 6.2.0 and
  isolated 6.1.19 native clients and both CMake client modes passed.
  Six optimized NDEBUG UBSan runs across both settings on all three
  extractions each passed the registered SYNC suite, 792 generation
  changes and 48 cases at 65,535 polls.
- ESP-IDF activation could not locate esp-clangd. Used the installed
  side-by-side 6.1.1 helper with process-local tool paths and offline
  component discovery. Verified the workflow pin and 21 extracted
  component objects, ELF and binary per ESP32-S3 consumer, offline
  bring-up and declared compile-only build.

### Remaining work

Await the wrapper checkpoint and receipt. Phase c must independently
review the full diff and primary sources before phase d acceptance.
Hosted CI is deferred. No local Clang or ASan run, hardware access,
interoperability or conformance evidence. Physical signal timing,
routing and behavior after a lost event remain open for bench 71.
