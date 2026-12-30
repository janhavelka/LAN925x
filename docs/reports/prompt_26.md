# Prompt 26 — Observe, acknowledge and configure SYNC0 and SYNC1

Status: COMPLETE
Revision: f66a667165ce984dcb854a7bd2708bb5cd0dda2d
Output: sync-pulses
Checks: PASS

## Evidence

### Phase b delivery

The phase b dispatch receipt matched main and origin/main at
`d49ab307d7a9565eccb617619ab1ce654a7b9da0`.
Eligibility selected [26](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/26_sync-pulses.md) with 25 complete.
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
[bench 71](../prompts/94_case-71-clock-capture.md).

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

### Phase c review and corrections

The wrapper passed both inventory checks, whitespace, native configure
and build, 28 CTest suites, eligibility, reports and both repository
checks on the phase b changes. The phase c dispatch receipt matched main
and origin/main at `9f126fe3d27185770fae348333c39681456cd2a5`.
Reviewed the full change from
`d49ab30` through that revision, including the two producer contracts,
CSR group, exports and recovery flags. Two fresh parallel read-only
reviews covered source rights and independent test vectors. Verified
the 32 cached PDFs offline and rechecked the three cyclic unit tables,
CSR figures, alignment notes, package pins, PME retention and AL routes.

- READY can remain high with the EtherCAT core clocks disabled.
  See 52 pp. 44, 48–49 and 53/54 pp. 53, 57, 59. With PMT_CTRL
  `0x00200001`, the phase b library failed all six new cases on 53/54.
  [SyncPulses](../../src/SyncPulses.cpp) now checks ECAT_DIS when
  reading PMT_CTRL for snapshots and both acknowledgements. One
  exchange returns `NotReady` and closes access with both events intact.
  The [caller](../architecture.md#sync-pulses) keeps core clocks enabled
  on all three parts. The other paths retain their existing wire bounds.
- [SyncSnapshot](../../include/LAN925x/Controller.h) and the model
  now widen the pulse count before multiplication. A simulated 16-bit
  unsigned intermediate reduced 6,554 ticks to 4 ns and 32,768 ticks
  to zero. The latter could make the model assert acknowledgement
  status. Checked all 65,536 inputs per part against a 64-bit calculation.
  No 16-bit target build was run.
- [sync_pulses](../../tests/test_sync.cpp) checks those boundaries,
  the maximum duration and both PME assignments with `0151 = 0x88`.
  The selected LATCH pad is unavailable, the other stays shared and
  each AL-only event can still be released independently under network
  ownership. Corrected the [AL table](../reference/events-and-clocks.md#who-acknowledges-each-al-event)
  to limit status reads to zero pulse length. The timed-event conflict
  remains open. No start time writes were added.

### Phase c checks

On the changes above, using the same synthetic four-wire SPI and
external EEPROM profiles as phase b, the following checks passed.

- Strict GCC 15.1 C++17 Debug, trapping UBSan, libstdc++ assertions,
  no exceptions or RTTI, isolated headers and all 28 suites with
  `LAN925X_ENABLE_ALL` OFF and ON. Inventory self-test passed 309 rows,
  132 selectors and 11 rejections. Three temporary builds each swapped
  the SYNC pins on one part. All failed the ordered routing assertion.
- Verified 52 files in each fresh extraction. PlatformIO 6.2.0 and
  isolated 6.1.19 native clients and both CMake client modes passed.
  The isolated tool reported an unavailable upgrade check.
- Six optimized NDEBUG UBSan runs across the three extractions and
  both settings each passed the registered SYNC suite, 17,408 routing
  cases, 72 assignment checks, 180 rollover cases, 792 generation
  changes and 48 maximum-poll cases. Each run also passed 90 lost
  DATA replies with a new pulse before recovery. Startup and passive
  observation preserved both pending channels without a second release.
  The initial temporary harness allowed one CSR poll with up to three
  busy replies. Corrected the startup limit to four and reran all six.
- ESP-IDF 6.1.1 activation could not find esp-clangd. Used the installed
  side-by-side helper with process-local tool paths and component
  discovery disabled. Verified the pinned SDK revision, all 21 extracted
  objects, ELF and binary per ESP32-S3 consumer, offline bring-up and
  declared compile-only build.

### Phase d acceptance

The wrapper passed both inventory checks and the native checkpoint on
the phase c changes. It verified main equal to origin/main at the clean
revision above. Acceptance on that commit passed whitespace, strict
C++17 Release configure and build, all 28 CTest suites, eligibility,
reports, repository integrity and all 13 repository tests. The offline
LAN9253 example used four SyncManagers and 592 B or 640 B for 96 B or
112 B of input respectively.

Two fresh parallel read-only reviews covered source rights and
independent vectors from `d49ab30` through the corrections. Neither
found an acceptance blocker. Verified all 32 cached PDFs offline and
rechecked the cyclic register tables and notes, package pins, PME,
clock disable, AL mapping and acknowledgement restrictions above.
The inventory self-test passed 309 rows, 132 selectors and 11 rejections.

- Both Debug UBSan settings passed all 28 suites again. The duration
  sweep passed all 196,608 part and length combinations. The registered
  test detected each of the three separately swapped SYNC pin pairs.
- The vector review identified a limit of the numeric drive assertions.
  A temporary check compared the named `SyncDrive` values against 52
  p. 247, 53 p. 317 and 54 p. 338 for both channels and every routing
  byte. All 1,536 matched. Swapping `OpenDrainLow` and `PushPullHigh`
  in a temporary header passed the numeric assertions and failed 768
  named comparisons. The accepted header has the correct order.
- All 52 files in each phase c extraction matched the accepted inputs.
  Reran both PlatformIO clients and both CMake client modes. Reverified
  the pinned SDK and 21 component objects, ELF and binary per existing
  ESP32-S3 build.
- Six optimized NDEBUG UBSan runs on those extractions repeated the
  phase c sweeps. Each also passed 240 wire deadline boundaries and
  1,920 combinations of READY, ECAT_DIS, PME enable and selection.
  Across all three parts and five SPI rates, flipping every idle CMD
  bit between successive CSRs rejected 5,100 field changes, reported
  255 busy engines and ignored 2,805 reserved-bit changes. No rejected
  sequence reached a status read or control write.

Closure changes only the ledger, index and report. Eligibility selects
[27](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/27_edge-capture.md) next. Start time writes remain with
prompt 44. Physical routing, signal timing, timed AL clearing and lost
events remain open for [bench 71](../prompts/94_case-71-clock-capture.md).
Hosted CI is deferred. No local Clang or ASan run, hardware access,
interoperability or conformance evidence.
