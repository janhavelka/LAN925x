# Prompt 52 — Write direct registers and transfer process images

Status: COMPLETE
Revision: e04eea4304a627ac993619b8e62a15ab2883a224
Output: direct-writes
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`8f6f74ed9e25530a21946c368bb8a7811bd9a9fc`.
Eligibility selected [52](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/52_direct-writes.md) with 51 complete.
Checked [21](prompt_21.md) against ImageWindow, PramEngine and the two-sided
handoff tests. Checked [51](prompt_51.md) against the startup recipe, field
rights, direct plans and system framing. Phase b checks cover the following
working changes on that base.

- The default-off `LAN925X_ENABLE_DIRECT_SPI` profile retains four-wire
  SPI `0x82`, external configuration EEPROM, declared revisions, continuous
  10 to 12 MHz clocks and reset dummy counts on LAN9253/54. LAN9252 stays
  on compatibility SPI. All revisions used in host tests are synthetic.
- [CoreAccess](../../src/CoreAccess.cpp) and FieldAccess admit User RAM
  at natural widths, including masked updates. A read or replacement
  takes one exchange. A merge yields between two exchanges. The new
  [direct write path](../../src/DirectWrite.cpp) shares framing with
  direct reads. One byte uses control 01 and longer writes use 11.
  Aligned system DWORDs keep the separate SystemAccess path.
- [DirectRam](../../src/DirectRam.cpp) plans every command and reserves
  remaining bytes and waits before opening. ImageWindow and PramEngine
  keep the existing scratch, mailbox and buffered APIs. One exchange
  per step, at most one per valid byte. The first core byte opens the
  manager. Prefetch can access it before the first usable data clock.
  No FIFO launch, credits or abort. Direct users check the passive
  SmStatus field before granting access. Grouped readManager and other
  named controls remain for [53](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/53_direct-parity.md).
- Added both guarded sources to CMake and both package manifests,
  registered [direct_writes](../../tests/test_direct_write.cpp) and
  extended [ChipModel](../../tests/support/ChipModel.h) with internal
  address and timing traces. Updated the guides, change log and
  [inventory](../reference/chip-inventory.json), including both rows
  owned by 52. The compatibility console could address the wrong
  registers on this map. Keep cases and commands closed until a direct
  profile in 53 and approved buffer ownership.

### Source and rights review

Verified all 32 cached PDFs against the [index](../reference/README.md).
DS00001909A pp. 242 and 294 give LAN9252 SPI `80` and 4 KiB.
The paired larger-part editions support the following choices.

| DS00003421B | DS00003422B | Evidence |
| --- | --- | --- |
| 13, 24, 142-146, 368 | 13, 24, 163-167, 390 | Pin 10 mux, SPI reset counts in table 9-3 and PDI selection. No reliance on WAIT_ACK or its pin level. |
| 160-161, 166-167 | 181-182, 187-188 | Figure 9-13 and section 9.3.1. Incomplete system writes risk corruption. FASTREAD prefetch can affect the core before a complete reply. |
| 171-175 | 192-196 | Sections 9.3.2.2-3 and figure 9-21 notes 4, 8 and 9. Lane 3 or CS rise can commit data. A final write can outlast CS. |
| 281, 364-365 | 302, 386-387 | Sections 11.13.2, 11.16.100 and 11.16.102. Both sides can write User RAM. The direct map and resource count support 8 KiB despite the 4 KiB field text. No change to FIFO limits. |
| 343-345 | 365-367 | SyncManager notes 39-41 and status bits 0-1. A span leaves configuration intact. First access may clear a notification. Follow the [handoff order](../reference/process-data.md#open-and-close-a-buffer-exactly-once). |

The preliminary write time is 250 ns plus 80 ns per additional byte
in the last unit. At 12 MHz even eight clocks exceed 490 ns. After
retirement the controller waits for two observed microsecond ticks
because the first can arrive immediately. The wait takes at most 64
extra observations under the same deadline. On failure restore CS
first. A possible write forces a fresh wait before discovery.
Two fresh parallel read-only reviews checked sources, rights and
independent vectors. Both identified a gap in the timing test. A new
clock advances once after completion and then stalls. The test rejected
a temporary one-tick implementation on both parts.

### Phase b checks

- Strict GCC 15.1 C++17 Release, workflow warnings, exceptions and RTTI
  disabled. Isolated headers and 19 focused suites passed with defaults,
  direct only and all options. These covered register and field access,
  state, both CSR directions, reset, stack, mappings, windows, PRAM,
  both FIFO directions, handoff, compatibility startup, system frames,
  all three direct suites and the chip model. All 56 suites passed with
  all features, trapping UBSan and libstdc++ assertions. The default
  archive omitted the write, wait and direct RAM symbols. Inventory
  passed 309 rows, 132 selectors and 21 rejection cases.
- An independent byte walk compared exact MOSI, valid MISO, receive
  lengths, CS counts, internal addresses and unit widths. Five bytes
  from `1001` split 3+2 with one read pad, 11 read or eight write wire
  bytes. A 64-byte frame at `1003` holds 56 read or 61 write bytes.
  A 112-byte image at `1FFF` reads 56+56 with six pads in 128 wire
  bytes and writes 61+51 without pads in 118. At 12 MHz a 64-byte
  mailbox there refuses an exclusive 54 us read or 51 us write budget.
  A nine-byte port takes 2,048 reads or 1,366 writes for the whole
  8 KiB. Checked single bytes, all final lanes, 64 valid bytes ending
  at `2FFF`, rejection across `3000` and unchanged lower FIFO limits.
- Extended [system_frames](../../tests/test_system_access.cpp) to both
  static clock endpoints. Checked the hold before ID_REV, two controllers,
  denied and revoked access, reset, short, lost, refused and late transfers,
  unknown clocks and failed CS release. Corrected initial test expectations
  for a check after termination and separated a full-frame reset from
  a short return. Seven cuts of the second write with unknown clocks
  left six confirmed and nine possible bytes. Only the complete tail
  published. No replay. Retain `writePossiblyCommitted`,
  `bufferPossiblyOpened`, `handshakePossiblyConsumed` and
  `busNotReleased` as applicable. All other open flags stay clear.
  Follow [recovery](../architecture.md#recovery) and reconcile with the peer.
- Both verified 85-file extractions passed both CMake client modes,
  Ninja dependency isolation and optimized direct-write tests against
  the extracted archives. Allocating the trace header at its final size
  resolved an optimized GCC bounds warning. Managed PlatformIO 6.2.0
  with native 1.2.1 and build-local SCons 4.11.1 passed the 112-byte
  example. The ESP-IDF wrapper could not activate esp-clangd. Used the
  installed 6.1.1 side-by-side helper, SDK Python and process-local paths
  at `051e4c4e`. Built the extracted ESP32-S3 example with its sibling
  consumer header. Verified the feature definition, component symbols,
  ELF, map and binary. Compilation only.

### Phase c independent review

Phase c began with main equal to origin/main at
`f9841d085937057f63702c8bbbf3159b93f0014d`.
Its native receipt for the phase b edits over `8f6f74ed` passed both
inventory checks, whitespace, strict Release configure and build,
56 suites, eligibility, reports, repository integrity and 17 repository
tests. Reviewed the full 32-file change against 21, 51 and the prompt.
Two fresh parallel reviews checked source and access rights and derived
independent address and failure vectors. Reverified 32 cached PDFs.
The paired SPI sections on pp. 142–178 and 163–199 agreed after removing
part numbers, page identifiers and whitespace. Rechecked figures 9-13
and 9-21, table 9-3, User RAM rights, manager status and both RAM limits.

- Both reviews found that [startup](../../src/CompatibilityStartup.cpp)
  lost observations when the recovery wait failed before discovery.
  `DirectStartup` now retains the attempt flags. Rollback reports
  invalid time. A reset at the deadline reports both the generation
  change and expiry with zero exchanges. The next guarded startup
  allows the first CS rise after reset before BYTE_TEST responds.
- Under section 9.2.7 (pp. 166 and 187), WRITE also shifts out AL
  events. [CoreAccess](../../src/CoreAccess.cpp) and
  [FieldAccess](../../src/FieldAccess.cpp) now retain the verified
  address sample for each successful User RAM exchange. Only FASTREAD
  has a dummy sample. Checked enable off and on, different events
  between merge steps and suppression after a failed hold.
- [direct_writes](../../tests/test_direct_write.cpp) reproduced five
  failures per direct part against the phase b archive. After CS repair
  the model now advances one tick and stalls. Both parts rejected a
  temporary change that omitted the recovery wait for process writes.
  The original guard keeps discovery silent until a fresh wait succeeds.

### Phase c checks

- The same 19 focused suites and isolated headers passed in strict
  GCC 15.1 C++17 Release with defaults, direct alone and all options.
  All 56 passed with all features, trapping UBSan and libstdc++
  assertions. Verified direct write, wait and RAM symbols only in
  enabled archives. Inventory passed 309 rows, 132 selectors and 21
  rejection cases.
- Independent byte counts confirmed the phase b vectors. The byte at
  `2FFF` needs nine read bytes including three pads or four write
  bytes. A nine-byte port clocks 18,432 bytes to read 8 KiB and
  12,290 to write it. The default `0x80` range stays at 4 KiB.
- A separate model sweep interrupted either command of a 112-byte
  buffered image at every byte boundary, using all four alignments
  across `1FFF`, both directions and both direct parts. All 1,988
  zero-count errors with unknown clocks stayed within the reported
  progress bounds. Only eight complete writes published the new image.
  Prefetch closed 44 reads before full RX. Eight newer publications
  between read commands never mixed the selected image. No replay.
- Both newly packed 85-file extractions matched the inputs and passed
  both CMake client modes, Ninja dependency isolation and freshly linked
  direct write tests. Managed PlatformIO 6.2.0 with native 1.2.1 and
  build-local SCons 4.11.1 passed the 112-byte example. The ESP-IDF
  launcher still lacked esp-clangd. The installed 6.1.1 helper and
  SDK Python with process-local paths built the extracted ESP32-S3
  example at SDK revision `051e4c4e`. Verified the direct definition
  on 49 sources and main, component symbols, ELF, map and binary.

### Phase d final acceptance

The wrapper passed the phase c working changes over `f9841d08`, then
verified main equal to origin/main at the revision above. Clean acceptance
on that revision passed whitespace, strict C++17 Release configure and
build, all 56 suites, the offline budget example, eligibility, reports,
repository integrity and 17 repository tests. The LAN9253 example used
592 B and 640 B with four SyncManagers in each case.

Two fresh parallel reviews covered source and access rights and independent
address and fault traces across the 33-file change from `8f6f74ed`.
Neither found a blocker. Reverified all 32 cached PDFs and compared
the 37 paired SPI pages again. Checked the post-write wait through CS
repair, reset and expiry before discovery, per-step interrupt samples
and separation of the direct map from the compatibility FIFO.

- The independent byte walk confirmed one read pad for five bytes at
  `1001`. At `1FFF` the 112-byte image needed six pads and 128 wire
  bytes for two reads, or 118 wire bytes without padding for two writes.
  At `2FFF` only one valid byte remained. Crossing `3000` was refused
  before CS in both directions.
- Isolated headers and 19 focused suites passed again with defaults,
  direct alone and all options. All 56 passed with all features, trapping
  UBSan and libstdc++ assertions. The default archive omitted the direct
  write, wait and RAM symbols. Inventory passed 309 rows, 132 selectors
  and 21 rejection cases.
- All 85 inputs matched each phase c extraction. Both CMake modes and
  dependency isolation passed on each. Freshly linked direct tests and
  the 1,988 interruptions passed against each archive. Each run reproduced
  eight publications despite lost replies and 44 early read closures
  without replay. The PlatformIO native example passed. Verified the
  existing ESP-IDF 6.1.1 build against the unchanged extracted inputs,
  including the direct definition on 49 sources and main, component
  symbols, ESP32-S3 ELF, map and binary. Firmware was not rebuilt.

Closure changes only the ledger, report and index. Eligibility selects
[53](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/53_direct-parity.md) with 52 complete. Hosted CI deferred.
No Clang, ASan, Arduino, hardware, interoperability or conformance result.
Timing and actual handoff require [bench 78](../prompts/94_case-78-direct-capture.md).
