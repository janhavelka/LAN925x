# Prompt 31 — Operate the host timer and observe the free-running counter

Status: COMPLETE
Revision: 22a9480a2ee7b82f0c7ab0c352681ad5251599a1
Output: host-timers
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified clean main equal to origin/main at
`169ae459fe5bbf0003d6467c3cd546db43fa003c`.
Eligibility selected [31](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/31_host-timers.md) with 30
complete. Checked the [host IRQ producer](prompt_22.md), startup,
register rights, session handling, timing, recovery, tests and package
inputs. Focused checks below cover working changes on this base for
LAN9252, LAN9253 and LAN9254 with synthetic revisions, four-wire
Microchip SPI 0x80 and external configuration EEPROM.

- Extended [IrqModel](../../tests/support/IrqModel.h) first. Explicit
  25 MHz clock stimulus advances FREE_RUN and divides by 2,500 for
  GPT. Chip and digital reset clear both counters to their respective
  defaults. A core-only reset preserves them. All three reset paths
  require a new generation and startup.
- Added [HostTimers.cpp](../../src/HostTimers.cpp) and the
  [controller API](../architecture.md#host-timers). Shared host
  admission, word checks and publication with the IRQ operations.
  The SYNC guard uses the renamed checked read. Added operation IDs
  at the end of the enum, registered CTest and updated the source
  list, both package manifests, change log, support and recovery notes.
  The [inventory](../reference/chip-inventory.json) names the new
  suite for all three timer rows.
- `readFreeRun` accepts all 32 bits. All-high MISO is indistinguishable
  from the last count before wrap. Ordered observations fewer than
  2³² increments apart on the same live binding and generation give a
  modulo delta and a wrap flag. Conversion widens before multiplying
  by 40 ns. No comparison across different bindings or generations.
- `readTimer` reads configuration, count and sticky status in order.
  A wrap can occur between reads. `loadTimer` preserves run state,
  `enableTimer` preserves the staged load and refuses to restart an
  active timer, and `stopTimer` explicitly writes FFFFh with enable
  clear even if already stopped. The IRQ operation remains the sole
  acknowledgement path. No scheduler or time source for deadlines.

### Source and rights review

Verified 32 cached PDFs offline. Cross-checked the
[Microchip editions](../reference/README.md) by printed page.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Timer operation and DWORD layouts | 297–300 | 372–374 | 394–396 |
| GPT interrupt, INT_STS and INT_EN | 55, 59, 61 | 62, 66, 67 | 62, 66, 67 |
| Write to read delays and reset table 6-1 | 36, 38 | 44, 46 | 44, 46 |
| Pin mux, SPI read, fast read, write and timing | 12–16, 107, 108, 113, 119 | 13–14, 152, 153, 161, 178 | 13–15, 173, 174, 182, 199 |

GPT_CFG at 008C permits bit 29 and bits 15–0. GPT_CNT at 0090 has
16 read-only count bits. FREE_RUN at 009C has 32 read-only bits and
can take up to 160 ns to clear after reset. Every transfer is four
data bytes. The existing 50 ns CS interval and 24 header clocks give
350 ns at 80 MHz, covering both GPT_CFG readback (55 ns) and GPT_CNT
(170 ns). No pin configuration change is needed for polling.

Sections 8.2.3 and 7.2.3 put the sticky bit 19 event on the decrement
from zero to FFFFh. Loads 0, 1 and FFFFh take 1, 2 and 65,536 ticks
to first expiry. Subsequent intervals take 65,536 ticks without a new
load. Disabling presets the preload. Reserved bits have unspecified
defaults. Treating an entire GPT or IRQ word of ones as suspect is
a conservative bus check. No 16-bit preload is excluded.

### Focused checks and reviews

Two fresh parallel read-only reviews checked rights and independent
vectors. Both confirmed widths and underflow behavior. Verified the
test review finding that the three-read snapshot lacked a reset or
deadline immediately before INT_STS. Added both injections at every
intermediate admission and publication, checked cumulative byte counts
and crossed FREE_RUN rollover between exchange and publication.

- [host_timers](../../tests/test_host_timers.cpp) checks exact MOSI,
  RX and CS counts at 20, 30, 30.000001, 40 and 80 MHz. Three reads
  take 21, 24 or 27 wire bytes. Checked silent refusals, aggregate
  admission, reentry, independent chips, a stopped timer with a late
  callback, reset scope and generation rejection. FFFFFFFFh to 2
  measured three simulated ticks or 120 ns. The longest single-turn
  delta converted to 171,798,691,800 ns.
- Checked the first and second expiries, running reload, masked status
  and both sides of acknowledgement. A wrap just before W1C merged
  with the previous event. The timer-only write `02 00 58 00 00 08 00`
  preserved CC020001h. A wrap after clearing restored CC0A0001h.
- Injected pre-CS refusal, short transfer, lost reply, late return,
  reset, failed release and combined errors at every frame. Checked
  suspect all-high reads, native and cleanup errors and access state.
  Possible failed writes retain `writePossiblyCommitted`. Release
  failure independently sets `busNotReleased`. No unretired transfer,
  outstanding CSR, active FIFO, open buffer, EEPROM or MII obligation
  arose. After a lost live load reply, startup and readback showed a
  decremented count without replay. Follow [recovery](../architecture.md#recovery).
- Strict C++17 Debug GCC 15.1 with trapping UBSan, libstdc++ assertions,
  no exceptions or RTTI passed isolated headers and all 33 suites with
  all options off and on after the test update. Inventory passed 309
  rows and 132 selectors.
- Verified 59 files in each PlatformIO and ESP-IDF extraction. Native
  clients passed with managed Core 6.2.0 and isolated 6.1.19 using
  cached SCons 4.40801.0. Both CMake integration modes passed.
  Six optimized NDEBUG UBSan runs across all three extractions with
  options off and on each passed the final suite and a temporary sweep
  of 196,608 live loads. Each sweep checked every load on each chip
  at programming, zero, underflow and selective clear.
- ESP-IDF 6.1.1 matched workflow pin `051e4c4e`. Activation through
  the SDK wrapper failed on missing esp-clangd. Used the side-by-side
  environment helper, process-local paths, SDK Python and Xtensa GCC
  15.2. Verified 28 component objects including HostTimers, ELF and
  binary for each ESP32-S3 consumer, offline and declared compile-only
  build against the extracted component.

### Phase c review and corrections

Reviewed the full phase b diff through
`9fd1b6a7a38e38111d6f1b9c535113b0abce0310`. The wrapper
verified main equal to origin/main. Its native receipt for the phase b
working changes on `169ae45` passed inventory, whitespace, Release
configure and build, 33 suites, eligibility, reports and both repository
checks. The receipt predates the following corrections.

Two fresh parallel read-only reviews covered source rights and independent
test vectors. Verified all 32 cached PDFs offline and checked the three
timer chapters and interrupt tables cited above against the public calls,
session handling, wire frames and model. All three use DWORD transfers,
16-bit GPT fields and a 32-bit FREE_RUN. The first expiry takes load + 1
decrements. Each subsequent wrap takes 65,536. Only INT_STS bit 19 is
written for a timer clear. Reset table 6-1 and RESET_CTL on pp. 42/50/50
confirm chip and digital reset affect both counters. A core reset leaves
both running counters intact but still invalidates elapsed comparisons.
The review found no driver logic change necessary.

- Corrected the [sample contract](../../include/LAN925x/Controller.h)
  and [timing guidance](../architecture.md#host-timers). The first tick
  can occur immediately after capture. Checking all 40 integer nanosecond
  phases at 25 MHz showed that 171,798,691,801 ns can span 2³² increments.
  At 171,798,691,800 ns every phase gave 2³² − 1. Allow for actual clock
  limits and capture uncertainty. The [suite](../../tests/test_host_timers.cpp)
  now shows that a full turn aliases the same count without an interrupt.
- Moved the live load to one clock before a divider edge. In a temporary
  model copy that reset the divider on every load, the original suite
  passed and the revised test failed on all three parts. The preserved
  phase remains a model assumption.
- Checked a running reload with a pending expiry and a lost reply after
  W1C. The accepted clear changed `40080000` to `40000000`, reported
  `writePossiblyCommitted` and closed access as uncertain. The next
  expiry survived startup and readback at `40080000` without replay.

### Phase c checks

- Strict C++17 Debug GCC 15.1 with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 33 suites with
  all options off and on.
- Verified 59 files in each fresh extraction. PlatformIO Core 6.2.0 and
  6.1.19 native clients and both CMake consumer modes passed. Six optimized
  NDEBUG UBSan runs across the three extractions and both option settings
  each passed the revised suite and temporary sweeps of 196,608 live loads,
  7,500 divider positions and three maximum wrapped FREE_RUN deltas.
- Verified ESP-IDF 6.1.1 at workflow pin `051e4c4e`. Activation again
  failed to locate esp-clangd. Used the installed side-by-side helper,
  process-local paths, SDK Python and Xtensa GCC 15.2. The ESP32-S3
  consumer, offline and declared compile-only builds each produced 28
  component objects including HostTimers, an ELF and a binary against
  the extracted component.

### Phase d acceptance

The wrapper passed the phase c working changes and accepted the clean
revision above. Main and origin/main matched with zero ahead or behind.
Whitespace, strict C++17 Release configure and build, all 33 suites,
eligibility, reports, repository integrity and 13 repository tests passed.
The offline LAN9253 example used 592 and 640 bytes with four SyncManagers.

Two fresh parallel read-only reviews found no blockers. Verified the 32
cached PDFs and rechecked the timer chapters, reset scopes and IRQ tables
cited above. On all three parts the first underflow takes 1, 2 or 65,536
decrements for loads 0, 1 or FFFFh. The next takes 65,536 without a reload.
The tests cover both sides of the bit 19 clear, preserve unrelated causes
and reject elapsed comparisons across reset generations.

- Both strict Debug UBSan builds passed all 33 suites again.
- Matched 59 files in each phase c extraction to the accepted inputs.
  Reran both PlatformIO clients and both CMake consumer modes successfully.
  Each of six optimized UBSan runs passed the timer suite, 196,608 live
  loads, 7,500 divider positions and three maximum wrapped deltas.
- Rechecked the SDK pin, target, extracted component path, 28 component
  objects including HostTimers, ELF and binary for each unchanged
  ESP32-S3 build from phase c.

Closure changes only the ledger, index and this report. Eligibility selects
[prompt 32](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/32_pin-functions.md) with 31 complete.
Hosted CI remains deferred.
No Clang, ASan, physical, interoperability or conformance evidence.
[Bench 72](../prompts/94_case-72-services-capture.md) must check the modeled
full first tick, preserved divider phase on live load, stopped count,
external intervals and interrupt timing including simultaneous clear.
