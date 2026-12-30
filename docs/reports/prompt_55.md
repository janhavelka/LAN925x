# Prompt 55 — Add an optional multi-lane SPI transport

Status: COMPLETE
Revision: ec9f83beca86b88e81324c04229ca6c04ed83124
Output: lane-transport
Checks: PASS

## Evidence

### Phase b, compatibility SPI

The first checkpoint started on verified main at
`26db6eb05741e8d24f93c3660417d7848d12d188`.
Eligibility selected [55](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/55_lane-transport.md) with 54
complete. Checked [buffer handoff](prompt_21.md) and [direct rates](prompt_54.md)
against the live system executor, FIFO planning, direct timing, controller
and reset code. Checks below cover the working changes for external
EEPROM and PDI `0x80` on all three models with synthetic revisions.
Direct mode follows in the second checkpoint below.

- Added default-off `LAN925X_ENABLE_MULTI_LANE`, the [port and phases](../../include/LAN925x/HostProbe.h),
  [mode commands](../../src/MultiLane.cpp), CMake registration and both
  exports. `SpiPort` is unchanged. The four-wire constructor, free probe
  and passive fixture reject a nonserial sizing profile.
- [System access](../../src/SystemAccess.cpp) retains fixed addresses,
  typed register rights, low data byte first, callback retirement,
  absolute deadlines and accounting for every phase. The largest
  compatibility read is 72 byte slots with 16 DWORDs. The executor
  conservatively reserves eight serial clocks per byte. Optional early
  status requires a serial address on 53/54.
- The [controller](../architecture.md#multi-lane-spi) selects a dual
  or quad instruction pair. A caller can use one explicit EQIO or
  RSTQIO after startup. A possible mode change with no timely result
  blocks all commands, including another RSTQIO. Follow the
  [recovery table](../architecture.md#recovery). The manuals describe
  different encodings for known modes. They give no common waveform
  for an unknown mode. Restore the bus and establish SPI reset defaults
  independently before advancing the generation. Chip and digital reset
  polls use the original SPI format. Reserve the extra dummy when
  returning from SQI to quad I/O.

### Source and wire review

Verified all 32 cached PDFs against the [reference index](../reference/README.md).
Compared the opcode and timing tables, notes and figures by part.
The [phase table](../spi.md#multi-lane-instructions) lists both directions
for every format. No outside code, fixtures or assets were imported.

| Check | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pins and PDI | 12-16, 242 | 13-14, 311 | 13-15, 332 |
| Register waits, tables 5-2/3 | 35-36 | 43-44 | 43-44 |
| Reset domains | 38-42 | 46-50 | 46-50 |
| Widths, opcodes and defaults, tables 10-1/2 or 9-1/2/3 | 102-104 | 141-147 | 162-168 |
| EQIO and RSTQIO, figures 10-1 to 10-3 or 9-3 to 9-5 | 104-106 | 148-149 | 169-170 |
| Read, write and turnaround | 107-118 | 152-166 | 173-187 |
| Pin timing, table 10-3 or 9-4 | 119 | 178 | 199 |

Rebuilt these transfers by hand and checked the [pin samples](../../tests/test_lane_transport.cpp).

- Figures 10-10 and 9-12. For BYTE_TEST send `11101011` on SIO0,
  then four quad groups `0 0 6 4`. LAN9253 and LAN9254 add `0 4`
  for four payload bytes. Drive eight zero groups for four dummy
  bytes. Release at the transition after rising edge 20 on LAN9252
  or 22 on the other two. The chip launches `2` on the following
  falling edge. Sample `2 1 4 3 6 5 8 7` for `0x87654321`.
  Totals are 28 and 30 clocks under one CS.
- Figures 10-16 and 9-18. For IRQ_CFG send `11100010` on SIO0,
  then `0 0 5 4` and `1 1 0 1 0 0 A 5` on SIO3 through SIO0.
  All 20 clocks are host-driven. No length, dummy or direction
  reversal. The model accepts `0xA5000111`.
- At 80 MHz the SQI header allows a 75 ns timing credit before the next
  register access. INT_STS to IRQ_CFG needs 180 ns. The existing
  [calculator](../../src/SystemTiming.h) rejects entry at 104 ns
  inactive and admits 105 ns. No credit for the length or dummy phase.
  This guarantee applies across operations and after failed replies.

### Review findings and checks

Two fresh parallel read-only reviews covered sources and rights and
independent pin and fault vectors. Both identified a reset race and
a hidden clock regression. Reproduced both on all three models.
An old SQI observation followed by a new generation during revocation
could select the wrong command width. A later valid time could hide
a backwards first sample. Discovery now uses the same observation
for both gates and checks time before continuing. Both regressions
passed after the fix.

The first focused build exposed a missing IRQ restart argument in
the test. The all-option build then caught excess storage in the
fixture. Retained the original size assertion. Copying callbacks and
precomputing SQI eligibility brought the fixture from 544 through
520 to 512 bytes on the 64-bit GCC host.

- [Model](../../tests/support/ChipModel.h) tests independently decode
  the opcode, widths, lengths and dummies. Injected missing dummy,
  wrong address width, reversed nibbles and unsupported SQI READ.
  Checked both command widths of RSTQIO and one attempt per mode
  change under pre-CS refusal, short transfer, lost reply, failed
  release, late retirement, reset and inconsistent counts. Checked
  native and cleanup errors, all open flags, a second controller,
  silent declaration failures and reset between commands.
- Replayed stepped and blocking [field reads](../../tests/test_field_access.cpp),
  early IRQ samples, FIFO reads and writes and the complete
  [buffer suite](../../tests/test_buffer_handoff.cpp) with five
  lane formats per part. Included 4096-byte scratch transfers through
  a 72-byte port at 80 MHz and 255 bytes from `1F01` through a
  12-byte port at 20 MHz. Linked all 13 owned
  [inventory rows](../reference/chip-inventory.json) to tests.
  Inventory self-tests passed 309 rows, 132 selectors and 21 rejections.
- Strict GCC 15.1 C++17 Release passed headers and nine focused suites
  with multi-lane alone. With multi-lane off and both direct options
  enabled, 11 focused suites passed. All 59 passed with all features
  and CLI maintenance in Release and Debug with trapping UBSan and
  libstdc++ assertions.
- Verified 87 files per PlatformIO and ESP-IDF extraction. Checked
  standalone headers, omitted client, default archives and both consumer
  settings. The default archives omit lane symbols. With multi-lane
  enabled, freshly linked and ran `lane_transport`, `field_access`,
  `host_irq`, `fifo_read`, `fifo_write` and `buffer_handoff` against
  each extracted library. Repacked and repeated standalone checks
  after the documentation update. Only README and CHANGELOG differed
  between the two extractions of each format.
- The 6.1.1 launcher lacked esp-clangd. Used the process-local environment
  helper, SDK Python and GNU 15.2.0 at the pinned SDK revision
  `051e4c4eb20346e043cdd47bc388fde75ff8af63`. Built the extracted
  ESP32-S3 offline consumer with the option on and off. Both map and
  binary checks passed. Verified `setSqi` in the enabled component
  archive and its absence with the option off.

### Phase b, direct SPI

The wrapper verified main equal to origin/main at `dd912da`.
Eligibility selected 55. The earlier wrapper receipt for the
compatibility changes reports 59 native suites and repository checks
passing. The following evidence covers the direct changes on top of
`dd912da`, committed as `75f7117`.

Verified the 32 cached documents again. Checked the original B editions
of DS00003421 and DS00003422, especially tables 9-1 to 9-4 and the
notes to figures 9-19 to 9-24 on pp. 142-178 and 163-199 respectively.
Reviewed the producer contracts of 21 and 54 against the controller,
direct planner, reset, register and buffer paths. No third-party code
or private source material was added.

- Extended the [independent decoder](../../tests/support/ChipModel.h)
  first. It selects each dummy triple from the opcode and current
  mode, decodes the complete length and checks the addressless SETCFG.
- [Direct planning](../../src/DirectPlan.cpp) tracks address and
  data widths separately. The [timing table](../spi.md#direct-lane-timing)
  gives the limits and 80 MHz counts. A seven-clock SQI first fetch
  fits at 11,475,409 Hz. One hertz more rejects EQIO before CS.
  [Short writes](../../src/DirectRam.cpp) can end at a DWORD boundary
  and issue a new command after the hold when a tail would violate
  490 ns. Long spans still require a single command.
- [Rate options](../../src/DirectRates.cpp) use the existing deadline,
  posted-write hold and SETCFG quarantine. The serial configuration
  command sets the selected pair and SQI together. The new optional
  `DirectPort::beginLanes` borrows the entire frame on the original
  lane context through release. Grouping the fixture's private flags
  kept the 512-byte host bound with all options on. The passive
  declaration gates and four-wire `SpiPort` are unchanged.
- Discovery retains its first mode observation through pending writes
  and configuration checks. A reset on the second observation cannot
  start a stale SQI command. Chip reset admission now reserves the
  extra SPI dummy for every recovery read when returning to quad I/O.

#### Direct wire reconstruction

For the [direct pin tests](../../tests/test_lane_transport.cpp), take
two bytes at `1001` on each part. In SQI the write is `02 D0 01 21 43`.
Bits 15 and 14 select DWORD buffering. Drive all ten nibbles, then
raise CS to post the two-byte tail. Allow 330 ns, covered by the two
observed ticks. For the incrementing read drive `0B 50 01 02` and six
zero nibbles. Release after sample 14 before the falling edge.
The first input sample follows the final length sample by seven
clocks or 700 ns at 10 MHz. Discard one pad byte and sample `21 43`
in that order. The model uses `DE` for the undefined pad. The read
takes 20 clocks. The same write/read in DualData, DualIo, QuadData
and QuadIo takes 32/52, 24/40, 28/46 and 16/28 clocks respectively.

#### Direct review and checks

Two fresh parallel read-only reviews checked sources and rights and
independently rebuilt the pin vectors. Both identified the 16-bit
aggregate wire limit. Widened the lane span accumulator, subtraction
and deadline reservation together. On each direct map an 8 KiB
configured quad write passed in one 102384-slot command and refused
a deadline equal to 10239 microseconds plus the posted hold before
CS. A 40-byte port read 65536 slots in 2048 commands. The source
review also identified an unused READ count in the offline result.
It now matches the reset slot in SETCFG, checked at 12 MHz.

- Replayed stepped and blocking field reads, enabled and disabled
  early IRQ samples and the full buffer handoff suite at 10 MHz on
  both direct maps in all five formats. Included pre-CS refusal,
  short and late returns, lost replies, reset and failed release.
  Replayed both mode changes with independent owners, checked
  recovery and verified no replay after possible effects.
- Checked all 39 SETCFG slots, lost configuration, reset between
  observations and fresh startup. Tested 128 bytes from `1003` at
  80 MHz with two length bytes, three pads and 32 boundary gaps in
  every format with continuous clocks, Pause and WAIT_ACK. Checked
  33 write slices and 34 read slices when paced. Also tested a missing
  lane callback, both stuck levels and a late prefix with reset counts.
- The first static build exposed an unrelated feature guard around
  the transport declaration. Moved it under the lane option. Strict
  C++17 Release passed headers and nine focused suites each with
  lanes alone and lanes plus static direct SPI. Eleven passed with
  both direct options and lanes off. All 59 passed with all features
  and CLI maintenance in Release and Debug with trapping UBSan and
  libstdc++ assertions. Inventory self-tests passed 309 rows, 132
  selectors and 21 rejections.
- Verified 87 files per PlatformIO and ESP-IDF extraction, standalone
  headers, omitted client, default archives and both consumer settings.
  With lanes and both direct options enabled, freshly linked and ran
  `lane_transport`, `field_access`, `buffer_handoff`, `host_irq`,
  `direct_rates` and `direct_segments` against each extraction.
- Added final regression tests for host and core field
  faults across all five maps, configured User RAM word gaps and
  RSTQIO followed by a member probe without replaying SETCFG.
  Reran `field_access` and `lane_transport` in all five native builds
  and against both extractions. All passed.
- The 6.1.1 launcher still lacked esp-clangd. Used the process-local
  helper and SDK Python at the same pinned revision as above. Built
  the extracted ESP32-S3 offline consumer with both direct options
  enabled and lanes on and off. Verified each map and binary,
  `planDirectConfig` in both component archives and `setSqi` only
  in the enabled one.

### Phase c checkpoint, poll counts and wake timing

The poll limits for MII, EEPROM, power and wake now use the largest
frame in the active SPI mode. A wake plan with configured quad gaps
can exceed 65,535 wire slots. The group reservation now retains the
full count. The lane tests check the last admissible poll count, silent
refusal above it and the one-tick wake deadline boundary.

On the working diff over `75f7117`, all 59 suites passed in default
and all-option Release and in all-option Debug with trapping UBSan
and libstdc++ assertions. The lane-only suite passed. Both direct
configurations passed six focused suites each. These checks cover
host simulation only. The wrapper's native receipt covers the working
diff over `75f7117` with 59 passing suites and repository checks.

### Phase c independent review and fixes

Reviewed the entire change from `26db6eb` through `5e01170`,
including the recovered poll and wake changes. Two fresh parallel
read-only reviews covered sources and rights, and independent pin vectors
and test coverage. Rechecked the findings against the implementation,
the original figures and notes in the verified cache and the contracts
of [21](prompt_21.md) and [54](prompt_54.md). No outside code or private
inputs were added.

- Rebuilt the LAN9253 dual I/O read and write from DS00003421B
  figures 9-11 and 9-17 (pp. 157 and 164). For BYTE_TEST send `BB`
  serially, then `00001210` and `0010` as pairs, followed by eight
  zero pairs.
  Release after rising edge 28 before the falling edge. The next
  16 pairs are `0201100312112013` for 44 clocks in one CS.
  For IRQ_CFG send `B2` serially, then `00001110` and
  `0101000100002211` on both lines. All 32 clocks are host-driven.
  Rechecked the quad and direct SQI examples above, the programmed
  gaps and held-CS waits on both direct maps.
- The source review found that six rising SQI header samples span
  five periods. At 46 MHz, 50% duty, minimum CS setup and hold and
  50 ns inactive, the previous write sample to the final address
  sample can take only 179.57 ns. Table 5-2 requires 180 ns from
  INT_STS to IRQ_CFG. The new regression reproduced the premature
  SQI entry before the fix. The [lane check](../../src/MultiLane.cpp)
  now also bounds the time across CS using
  [the input timing figures](../spi.md#multi-lane-instructions).
  At 46 MHz the conservative whole-nanosecond calculation rejects
  56 ns inactive before EQIO and accepts 57 ns. Tested modes 0 and
  3 on all five maps, including maximum declared inactive time.
  The 40 and 80 MHz thresholds are unchanged.
- The vector review found serial-only cases in
  [field_access](../../tests/test_field_access.cpp). Replayed binding
  loss, post-startup probes, refusals and generation changes in all
  five formats on each supported map. Replayed CSR abandonment and
  poll exhaustion on all three compatibility parts. Direct fields
  finish in one exchange. Verified the complete buffer suite, silent
  board and passive fixture gates, uncertain mode recovery, chip and
  digital reset to SPI and retained core-only framing.
- Rechecked the compatibility poll limits with 11- and 12-byte reads
  and the shorter SQI counts. At 80 MHz the direct wake reservation
  includes 1,896 reads of 32 slots and 424 writes of 34 slots. The
  75,088 slots plus 422 posted holds require 8,353 microseconds.
  Equality fails before CS. One more tick admits the first PMT read.

### Phase c checks

On the working changes over `5e01170` the following checks passed.

- All 59 registered suites with all options and CLI maintenance in
  strict C++17 Release and again in Debug with trapping UBSan and
  libstdc++ assertions. The inventory self-test passed 309 rows,
  132 selectors and 21 rejection cases. The offline source check
  verified all 32 cached PDFs.
- Fifteen selected Release suites per build with lanes alone, lanes
  and static direct SPI, and four-wire SPI with both direct options.
  These include the disabled-feature cases where applicable.
- Both 87-file PlatformIO and ESP-IDF extractions, standalone headers,
  omitted client, default archive audit and both consumer builds.
  Default archives omit the lane symbols. With lanes, both direct
  options, wake, power and EEPROM writes enabled, freshly linked
  and ran `lane_transport`, `field_access`, `host_irq`, `buffer_handoff`,
  `direct_rates` and `direct_segments` against each extraction.
- Extracted ESP32-S3 offline consumer with both direct options and
  lanes on and off. Verified each map and binary, `planDirectConfig`
  in both archives and `setSqi` only with lanes enabled. The 6.1.1
  launcher could not find esp-clangd. Used the process-local SDK
  environment helper, SDK Python and GNU 15.2.0 at the verified
  revision `051e4c4eb20346e043cdd47bc388fde75ff8af63`.

### Phase d acceptance

The wrapper verified main equal to origin/main at the revision above.
The native receipt on the phase c changes over `5e01170` passed.
The clean acceptance receipt for `ec9f83b` passed whitespace, strict
C++17 Release configure and build with default options, 59 suites,
the offline budget example, eligibility and reports, repository
integrity and 17 repository tests. The LAN9253 example used 592 B
for 96 B of input and 640 B for 112 B, both with four SyncManagers.

Two fresh parallel read-only reviews checked the final timing change
against the original manuals and independently checked pin samples
and field coverage. Verified all 32 cached PDFs and rechecked the
opcode widths, register waits and timing figures cited above.

- DS00001909A figures 10-7 and 10-13 (pp. 109 and 115). For a dual
  data BYTE_TEST read send `3B 00 64 00` serially. Release SIO0
  after rising edge 32 before the falling edge that launches the
  first pair. Read `0201 1003 1211 2013` on SIO1 and SIO0 for
  48 clocks total. For IRQ_CFG send `32 00 54` serially, then
  drive `0101 0001 0000 2211` on both lines. The write takes
  40 clocks without turnaround.
- LAN9252 figure 10-17 leaves the half-cycle across CS ambiguous.
  Clarified the [lane port contract](../architecture.md#multi-lane-spi)
  and [timing notes](../spi.md#multi-lane-instructions). Allow at least
  5 ns of setup and hold at the first and last SCK transitions in both
  modes. This preserves the 15 ns allowance used in phase c. At
  46 MHz five periods plus that allowance give 123 whole ns.
  The remaining 57 ns must come from CS inactive time.
- Rechecked 24 focused all-option Release suites including the chip
  model, passive fixture, reset, register and buffer paths, direct
  timing and rates, poll limits and wake. All passed. The lane,
  field and buffer suites also passed with trapping UBSan and
  libstdc++ assertions. The inventory self-test passed.
- Matched all 87 inputs in each phase c extraction, comparing the
  reserialized ESP-IDF manifest as YAML. Reran the six enabled test
  programs listed above against each package. All passed. Rechecked
  the ESP32-S3 consumer sources, build settings, component symbols,
  maps and binaries with lanes on and off. No target rebuild was
  needed. Closure changes only documentation and progress records.

Eligibility selects [56](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/56_lane-port.md) with 55 complete.

### Evidence limits

No live case or console command until bidirectional routing, bus
turnaround and independent recovery are verified. The example port
belongs to [56](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/56_lane-port.md) and electrical evidence
to [80](../prompts/94_case-80-lanes-capture.md). No hardware, interoperability,
conformance, Clang or AddressSanitizer result. Hosted CI deferred.
The wrapper owns default native and repository checks, commit and sync.
