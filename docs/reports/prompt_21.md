# Prompt 21 — Transfer mailbox and process buffers and prove the handoff

Status: COMPLETE
Revision: 0d0aecdbaf9118f942bd204c90683e7c102e6c21
Output: buffer-handoff
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main and origin/main at
`5ce46787d33f7f0323dfcbfb324083acfb2d1b15`. Eligibility selected
[21](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/21_buffer-handoff.md) with 20 complete. Compared
[FIFO reads](prompt_19.md) and [writes](prompt_20.md) with the live
window, engine, status and recovery paths. The focused checks below
cover the working changes on this base.

- [Controller::BufferTransfer](../../include/LAN925x/Controller.h)
  keeps the successful window successor for one manager.
  `startMailbox` takes one absolute span and `startProcessImage`
  takes the entire single image. The stack supplies permission each
  time, checks passive `readManager` status and owns full or empty
  handling, payload interpretation, freshness and repeat decisions.
- [PramEngine](../../src/PramEngine.cpp) retains both FIFO paths and
  their absolute deadline. Each start takes at most three exchanges,
  each check at most two. The bound per span with W padded words and
  N polls per wait is `3 + W + (W + 1) * N`. The new
  `handshakePossiblyConsumed` includes prior opening across spans.
  A silent refusal cannot advance the cursor. A failed operation
  that entered the transport stops the workspace. The original
  result carries all recovery flags.
- Added [handoff instructions](../architecture.md#buffer-handoff) and
  [recovery rows](../architecture.md#recovery) for a possibly opened
  buffer and a possibly committed FIFO write. Updated the README,
  changelog, device support and verification guides. Registered
  [buffer_handoff](../../tests/test_buffer_handoff.cpp) in CMake and
  the [inventory](../reference/chip-inventory.json) alongside existing
  producer coverage. No new package paths.

### Source and rights review

Verified 32 cached PDFs offline. Checked the [Microchip editions](../reference/README.md)
for four-wire compatibility SPI `0x80` with a loaded external EEPROM.
The host tests use synthetic revisions.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Pin mux, PDI and RAM prerequisite | 12–16, 242, 294 | 13–14, 311, 365 | 13–15, 332, 387 |
| SPI READ, FASTREAD and WRITE figures 10-4/5/11 and 9-6/7/13 | 107–108, 113 | 152–153, 161 | 173–174, 182 |
| FIFO sequence and final DWORD notes | 210–213 | 279–281 | 300–302 |
| Manager range, control, status, activation and PDI control | 272–276 | 343–347 | 365–369 |

Start, length and control notes 35–37 and 39–41 reserve configuration
changes for the disabled manager. A one-byte span in a larger mailbox
leaves the configured length intact. Status +5 bits 0 and 1 can clear
at first access. Only the separate Activate read at +6 consumes an
activation change. Repeat Ack belongs to PDI Control at +7.
[Beckhoff ESC Technology v2.5 §§8–8.2 and 8.6–8.7](https://download.beckhoff.com/download/document/io/ethercat-development-products/ethercat_esc_datasheet_sec1_technology_v2.5.pdf#page=70)
supports first and last byte ordering, alternating ownership, three
copies, explicit repeats and manager reset. The [worked layout](../reference/process-data.md)
and [offset regression](../reference/issue-review.md) supplied the test
cases. No outside code, tables or fixtures were imported.

Two fresh parallel read-only reviews covered sources and rights and
independent vectors. Confirmed the source review finding that PDI
deactivation retained stale simulated state. A new test failed on all
three parts before the fix. The [model](../../tests/support/ChipModel.h)
now resets the affected slots, status and manager IRQ while preserving
RAM, Repeat Ack and historical counters. Reactivation needs a fresh
write. The vector review confirmed the wire counts. Added exact progress
checks and guarded optional mapping results.

### Focused checks

- At 40 MHz with a 64-byte port, an independent aligned address walk
  checks MOSI, valid MISO lanes, RX length, CS count, deadlines,
  wire byte totals and peer contents. Each short mailbox span used six
  exchanges. Both directions exercised six header bytes, 13 payload
  bytes, a separate last byte, one first byte and the next message
  from the base. Checked gaps, denied access, repeat during transfer,
  revocation, reentry, a foreign controller and no double close or
  implicit acknowledgement. The 36 tail interruptions covered pre-CS
  refusal, short, lost and late replies, reset and failed CS release.
- SM3 at `0x1130–0x119F` used 60 and 52 payload bytes in 63- and
  55-byte SPI frames, eight exchanges
  and 164 wire bytes on LAN9252 or 168 on LAN9253/54. Stopping at 0,
  1 or 111 core bytes left the previous image visible. Losing the
  reply after byte 112 exposed the next one. Confirmed host, confirmed
  core and possible core bytes were (64, 0, 64) for both early stops,
  (112, 108, 112) and (60, 60, 112). Explicit abort cleared only the
  engine obligation. No automatic replay.
- Both producer directions outran an open reader without mixing
  images. A stalled producer repeated the last publication. SM2
  prefetch of 16 bytes could close at launch. A 400-byte reader held
  its copy across eight newer publications. All four scratch alignments
  caught a 144-byte prefix repeated at offset 256. Five temporary
  mutations failed separately for wrapped TX or RX offsets, suppressed
  handshake evidence, ignored permission and a stale window.
- Strict GCC 15.1 C++17 Debug with trapping UBSan and libstdc++ assertions
  enabled, exceptions and RTTI disabled, passed isolated headers and all 23 suites
  in both configurations. The upper window was enabled on zero and
  48 of 48 compilation units respectively. The enabled run crossed
  `0x1FFF` on 53/54 with scratch and buffered reads. Inventory checks
  passed 309 rows and 132 selectors and rejected all 11 mutations.
- Verified 46 files per package, comparing the component manifest as YAML.
  PlatformIO 6.2.0 and 6.1.19 native clients and both CMake client modes
  passed. The new suite and guide example passed optimized NDEBUG UBSan
  runs on all three extractions with the upper option off and on.
- ESP-IDF wrapper activation could not locate esp-clangd. Used the
  side-by-side helper with process-local SDK paths, SDK Python, Xtensa
  GCC 15.2 and caching off. Verified the pinned 6.1.1 revision, all
  15 component sources and objects, ELFs and binaries for ESP32-S3
  consumer, offline and declared compile-only configurations.

### Phase c independent review

Phase c began with main and origin/main at
`c3853cff333c1565b4999f7feabff9901c50998a`. The wrapper receipt
for the phase b working changes passed both inventory checks, whitespace,
strict Release configuration and build, all 23 suites, eligibility,
reports and both repository checks. Reviewed the full diff from the
phase b base against the prompt and the window, FIFO and recovery
contracts. Two fresh parallel reviews checked source and access rights
and independently derived wire and failure vectors. Reverified all 32
cached PDFs and checked the cited pages and notes, including the status
defaults, first access and last DWORD. No production changes were needed.

- The [model](../../tests/support/ChipModel.h) now preserves the reset
  value of status bits 5–4 in mailbox mode. These bits are reserved in
  this mode on all three parts (pp. 274, 345 and 367). With those bits
  set, the previous refusal and reset assertions failed on every part.
  The [tests](../../tests/test_buffer_handoff.cpp) now compare only
  open, full and interrupt bits. They still check that deactivation
  clears the selected manager and leaves the other interrupt pending.
- Added paired SM2 read launch failures on each model. Refusal before
  CS left the write interrupt pending with no core access. Losing the
  reply after launch let prefetch clear the interrupt and release the
  16-byte image once. The result reported possible opening, closure
  and handshake consumption with an untouched destination. Explicit
  abort preserved the next publication's interrupt. Both failed sessions
  refused replay. A new startup, mapping and session read the pending image.

### Phase c focused checks

- Both strict Debug UBSan builds passed all 23 suites. The upper option
  was set on zero and 48 of 48 compilation units respectively. Inventory
  checks passed 309 rows and 132 selectors and rejected all 11 mutations.
  The suite detected all five driver mutations above and a sixth that
  suppressed first-byte notification evidence on a length mismatch.
- Matched all 46 files in each existing extraction, comparing the component
  manifest as YAML. Reran both PlatformIO native clients and both CMake
  consumer tests. Rechecked the SDK pin, all 15 component objects, ELF
  and binary for each of the three ESP32-S3 builds. Package inputs were
  unchanged.
- Rebuilt and ran the revised suite, guide example and a temporary SM3
  sweep against each extraction with the upper option off and on under
  optimized NDEBUG UBSan. Each of six runs passed 339 interruptions
  covering 0 through 112 core bytes on each part. The peer saw the old
  image through byte count 111 and the new image after a lost reply at
  112. Every observed byte count stayed within the reported bounds.
  Abort left the peer image and publication count unchanged.

### Phase d acceptance

The wrapper passed the phase c working changes, then verified the clean
revision above. Main and origin/main matched with zero ahead or behind.
Acceptance passed whitespace, strict C++17 Release configuration and
build, all 23 suites, the budget example, eligibility, reports, repository
integrity and all 13 repository tests. The LAN9253 example used 592 B
and 640 B with four SyncManagers in each case.

Two fresh parallel reviews checked source and access rights and derived
independent wire and failure vectors. Neither found a blocker. Verified
all 32 cached PDFs offline and rechecked the SPI figures, FIFO notes,
manager defaults, interrupt clearing and repeat controls on all three
parts. All 144 bytes in the injected prefix differed from the expected
suffix at offset 256. The tests detected both offset mutations and the
four other driver mutations from phase c.

- Both strict Debug UBSan builds passed all 23 suites. The upper option
  was enabled in zero of 48 units by default and all 48 with all features
  on. Inventory checks passed 309 rows and 132 selectors and rejected
  all 11 mutations.
- Matched 46 files per extraction and reran both PlatformIO clients and
  both CMake consumer tests. Rechecked the SDK pin, 15 component objects,
  ELF and binary for each existing ESP32-S3 build. All six optimized
  package runs passed the suite, guide example and 339 SM3 interruptions.
- Each run also passed 768 temporary SM2 launch cases across three
  parts, four alignments, eight lengths and all byte cuts of the seven-byte
  launch frame. Each cut returned the same zero-count transport error
  with unknown clocks. Only the complete frame cleared the simulated
  write interrupt. Possible closure matched the 16-word prefetch limit
  of 64, 63, 62 or 61 valid bytes. The destination stayed untouched.
  Abort left any open reader and the next publication's interrupt intact.
  The failed session refused a second launch without traffic.

Closure changes only the ledger, report and index. Eligibility selects
[prompt 22](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/22_host-irq.md) with 21 complete.
Hosted CI deferred. No Clang, ASan, physical
timing, hardware, interoperability or conformance run. The model
assumes valid network frames and simulates byte boundaries independently
of SPI reports. Upper aliasing and physical handoff, including release
at launch, remain for [68](../prompts/94_case-68-ram-capture.md) and
[69](../prompts/94_case-69-manager-capture.md).
