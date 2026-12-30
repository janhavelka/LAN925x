# Prompt 54 — Raise the direct SPI rate with SETCFG, WAIT_ACK and longer frames

Status: COMPLETE
Revision: ddb6e7b1e10302cb44b6e6e034910e318100bd66
Output: direct-rates
Checks: PASS

## Evidence

### Phase b, long spans and offline SETCFG

The first checkpoint started from `08fcaa2ebf1f5ffb96a8b3a2e0b23cd3a2b1979f`.
Eligibility selected [54](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/54_direct-rates.md) with 53 complete.
Checked [direct parity](prompt_53.md) against the current startup recipe,
system and core framing, direct span planning, model and tests. Results
below cover working changes on that base.

- Added the default-off `LAN925X_ENABLE_DIRECT_RATES` option on top of
  `LAN925X_ENABLE_DIRECT_SPI`, [DirectRates.cpp](../../src/DirectRates.cpp),
  source list and both exports. The existing `SpiPort` and static profile
  retain their defaults. The private synchronous system layer borrows
  the controller or free probe's stable profile to keep sessions inside
  their existing workspaces. Temporary profile arguments are rejected.
- [Profile options](../architecture.md#direct-rate-options) select a
  higher continuous clock and one command per direct RAM span separately.
  Reset counts cover startup through 14,754,098 Hz. At the next hertz
  the first FASTREAD violates 610 ns. The controller checks the board
  ceiling, external EEPROM and both revisions. No direct LAN9252 or
  compatibility fallback. Model revisions are synthetic.
- [DirectPlan](../../include/LAN925x/DirectPlan.h) encodes all 14-bit
  positive lengths. DirectRam and DirectWrite reject insufficient port
  or caller storage, overlap and invalid windows before CS. A contiguous
  transfer stays inside the 8 KiB map. Fixed and descending FASTREAD
  still require aligned whole DWORDs. SystemAccess and the independent
  [chip model](../../tests/support/ChipModel.h) locate status after
  the complete length. No heap or larger internal transfer buffers.
- `planDirectConfig` chooses or checks the three single-lane triples
  and returns a 40-byte SETCFG frame without issuing traffic. It checks
  first and following reads and both write modes including a one-byte
  tail. READ remains unavailable above 30 MHz. This first checkpoint
  left live configuration and segmented waits open.

### Source and wire review

Verified the [cached editions](../reference/README.md) and compared the
paired pages below. DS00001909A p. 242 lists only 80h for LAN9252 SPI.
Two parallel read-only reviews covered source rights and independent
length, deadline and fault vectors for this checkpoint. Rechecked the
length order, sampling index and workspace lifetime against the code.

| DS00003421B | DS00003422B | Interpretation |
| --- | --- | --- |
| 142–148 | 163–169 | Tables 9-1 to 9-3 give 39 data bytes at offsets 0–38. Use those indices despite the last label in figure 9-1. SETCFG takes no address, length or dummy. |
| 151–153, 160 | 172–174, 181 | Figures 9-6 and 9-7 and application notes. Use the boundary count alone. READ and byte WRITE forbid a zero second count with a nonzero third. |
| 166–172 | 187–193 | Sections 9.2.7 and 9.3. Keep system DWORDs separate. Exclude padding and dummy bytes from length. Preserve masked effects and prefetch. |
| 172–178 | 193–199 | Section 9.3.2.3, figures 9-19 to 9-24 and table 9-4. Internal waits are preliminary. No credit for the pin hold time, output delay or WAIT_ACK between commands. |
| 13, 24, 315 | 13, 24, 336 | Pin 10 shares PME and strap functions. Check 0150 bits 1–0 for polarity and buffer type. Bit 2 enables interrupt samples independently. |

For 128 bytes at `1003`, use the explicit low-seven-bit field in §9.2
despite the ambiguous byte-order wording. `0B 50 03 80 01` plus one
dummy, three pads and data takes 137 bytes. Index 5 carries status.
At 12 MHz reserve 92 µs. `02 D0 03` and the same payload take 131 bytes
and 90 µs including the two-tick hold. Equality with the deadline fails.
The [timing guide](../spi.md#direct-timing) derives the 80 MHz SETCFG
vector. FASTREAD uses 6/0/3 and WRITE uses 0/2/4. The table defaults
remain in the other slots at this clock.

### Focused checks

[direct_rates](../../tests/test_direct_rates.cpp) checks both maps, the
127/128 transition, 255 and 8192 byte transfers, every length through
`FF 7F`, a fixed 16,380-byte plan and illegal window crossings. Tested
the current clock limit and offline counts around 14.75, 20, 40 and
80 MHz. Checked the full 80 MHz command against a literal vector.

Mailbox tests inject refusal, cuts at bytes four and five, lost RX,
late return, reset and failed release. Only the complete length starts
the first fetch. A failed release can leave three bytes pending until
CS rises. Check `busNotReleased`, `bufferPossiblyOpened`,
`writePossiblyCommitted`, possible handshakes and the absence of all
other open flags. Follow [recovery](../architecture.md#recovery) with
no automatic replay. On a shared bus a reset during the length reports
both a short transfer and a generation change. The second controller
keeps its own clock and chunking.

The first strict build diagnosed an array bounds warning in the test
vector insertion. Switched to literal headers. Corrected the shared-bus
test to expect `LengthMismatch` with `generationChanged` when the reset
also stops clocks. The driver preserves both observations.

Passed on this working diff with GCC, strict C++17 and active checks
in Release. These results cover this checkpoint only.

- Six suites (`direct_timing`, `direct_reads`, `direct_writes`,
  `direct_rates`, `system_frames`, `chip_model`) and header compilation
  with direct alone, rates alone and both. Rates alone leaves direct
  disabled. All 57 suites passed with all features and CLI maintenance
  in Release and Debug with trapping UBSan and libstdc++ assertions.
- Verified 86 files in each PlatformIO and ESP-IDF extraction. The
  omitted client, isolated headers, archive audits and both CMake
  consumer settings passed. Confirmed the new symbols absent from
  both default archives. Rebuilt each extraction with both direct
  options and passed `direct_rates` linked to each archive on the host.
- Inventory self-tests passed for 309 rows, 132 selectors and 21
  rejection cases. Whitespace and eligibility passed. Prompt 54
  remains next. The wrapper owns the default native and repository
  checks, commit and synchronization.

### Phase b, SETCFG startup and recovery

The SETCFG checkpoint started from `78f21bbe118f31a61b1ce8b6f69c1287c0cf8755`.
Its preceding checkpoint receipt passed 57 native suites, inventory,
whitespace, eligibility and repository checks. The results here cover
changes on top of that revision. Rechecked the cached editions and the
paired SPI pages above. Two fresh parallel reviews checked source
interpretation and independent wire and failure vectors. Verified
the reported counts, reset domains and timing against the changes.

- Extended [ChipModel](../../tests/support/ChipModel.h) first. It
  keeps separate count slots, applies a complete command and restores
  defaults on chip and digital reset. A short command makes no claim
  about which slots real silicon might have changed. The driver treats
  any possible clocks as uncertain. The model retains SPI counts on
  core-only reset based on table 6-1. See the phase c qualification below.
- `SpiProfile::setConfig` defaults to false. On LAN9253/54 direct SPI
  [startup](../../src/CompatibilityStartup.cpp) reserves the entire
  sequence. Only a matched host ID permits the addressless SETCFG in
  [DirectRates](../../src/DirectRates.cpp). Confirm BYTE_TEST and
  PDI Control through the new framing (53 pp. 376, 311 and 54 pp. 398,
  332). Continue the existing external EEPROM checks. Neither read
  establishes individual count values or board timing.
- Controller tracks the attempted generation and confirmation.
  A lost reply, abandoned confirmation or mismatch blocks further CS
  in that generation, including after invalidation. Retain
  `writePossiblyCommitted`, resolve `busNotReleased` first and follow
  [recovery](../architecture.md#recovery). The member probe reuses
  confirmed counts. A new generation requires known SPI defaults.
  [Reset](../../src/Reset.cpp) budgets the recovery reads by reset domain.
  The passive fixture case refuses profiles that would write SETCFG.
- SystemAccess, DirectPlan, CoreAccess, DirectWrite and DirectRam
  account for gaps in transfers and reservations. Short commands can
  use caller storage if wire bytes exceed 135. Without long frames
  the driver chooses a fitting chunk before opening the span.
  At 80 MHz a 64-byte port fits 18 aligned write bytes
  (`3 + 18 + 13×2 + 4×4`) or 32 aligned read bytes
  (`4 + 6 + 32 + 7×3`). Each command uses 63 wire bytes.

The [wire reconstruction](../spi.md#direct-timing) at 80 MHz gives
three initial nine-byte reads, 40 bytes of SETCFG, 14 for BYTE_TEST
and 157 for 13 core reads including the 11-byte PDI Control check.
With no extra polls this is 18 exchanges and 238 bytes per direction.
At 23.8 µs wire time a 24 µs exclusive budget fails and 25 µs passes
on the stalled model clock. The 59-byte digital reset minimum assumes
an accepted first recovery read. The initial test failed because the
model ignores that CS. Separate cases now check the immediate response
and the extra poll.

### SETCFG checks

- [Rate tests](../../tests/test_direct_rates.cpp) passed on both direct
  maps around 14.75, 20, 40 and 80 MHz, including rejection above
  80 MHz. Checked 12 MHz without the high-clock option, 25 MHz READ
  gaps, timer writes, masked writes, chunked RAM, single-command
  127/128-byte spans at all lanes and 8192 bytes at 80 MHz. Also checked
  fixed and descending byte-write plans, including an 81,914-byte wire
  size for the fixed 16,383-byte request.
- At SETCFG and each confirmation injected pre-CS refusal, short
  transfer, lost RX, late return, failed release, unknown clocks,
  reset at retirement and reset before publication. Also corrupted
  both samples and abandoned each pending check. Asserted attempts,
  native and cleanup errors, open flags, no replay, generation
  recovery and isolation on a shared bus. LAN9252 stays on compatibility
  SPI. No configured traffic is enabled by the build flags alone.
- Passed strict GCC C++17 Release header builds and the six suites
  above plus `reset_recovery` and `fixture_cases` with direct alone,
  rates alone and both. All 57 passed with all options and maintenance
  in Release and Debug with trapping UBSan and libstdc++ assertions.
  The parity suites still use their static runtime profiles.
- Verified 86 files in each ESP-IDF and PlatformIO package. Standalone
  checks and both consumer settings passed for each extraction. Checked
  default archives for absent rate symbols and ran `direct_rates` linked
  against each extracted library built with both options. Inventory
  self-tests passed for 309 rows, 132 selectors and 21 rejection cases.

### Phase b, timed pauses, WAIT_ACK and ESP32-S3

The held-CS checkpoint started from `712096a9c9995d10db9be4d9e2d3f112c01d1cec`.
Its receipt for the SETCFG checkpoint passed 57 default native suites,
inventory, whitespace, eligibility and repository checks. Results below
cover the new working changes. Rechecked eligibility, [53](prompt_53.md),
current direct framing, startup, reset, PME and the example port.
Verified the source cache and compared the paired instruction and
timing pages again. Two fresh parallel reviews checked source constraints
and reconstructed independent wire and fault vectors. Checked the
findings against figures 9-20, 9-21 and 9-24, table 9-4 and the diff.

- Both B editions pp. 13, 24, 52 and 58, plus 53 pp. 141, 145, 315
  and 54 pp. 162, 166, 336, establish pin 10 sharing, PME selection,
  LAN9252 board conflicts and the polarity restriction. PMT_CTRL
  bits 9:7 can take the pad even with PME disabled. Reject `010` and
  reserved mappings. Use active-low WAIT for open drain (`01`) and
  active-high WAIT for push-pull (`10`). The initial ACK-high notes
  conflict with the figure captions. Tables 3-7 and §9.2.3 support
  declining `00` and ambiguous `11` for pin use pending bench evidence.
- Extended the [model](../../tests/support/ChipModel.h) before the
  library. It records CS ownership, slices, times and raw pin samples,
  and decodes the clocked prefix once. Pulses and clock steps are
  synthetic. No timing trace or electrical margin is inferred.
- [DirectPort](../../include/LAN925x/HostProbe.h) adds optional
  callbacks through the profile. The original SpiPort stays unchanged.
  Startup checks the pin declaration, samples PMT_CTRL after ID_REV
  and uses timed stops through the loaded `0150` check. Only then can
  [DirectRates](../../src/DirectRates.cpp) use WAIT_ACK. No sample
  outside CS. An unseen WAIT pulse costs the full two-tick guard.
  A stuck WAIT stops at the configured 1–64 sample cap or the deadline.
  DirectPlan, SystemAccess, CoreAccess and DirectRam budget the stops
  and preserve the separate hold after a posted write.
- [Hand calculation](../spi.md#direct-timing) for six bytes at `1003`
  and 80 MHz gives reset-count read slices 5/4/4/1 and write slices
  4/4/1. With SETCFG they become 10/7/7/1 and 8/14/1. Three leading
  read pads belong to the first data group. The header includes the
  last length byte and initial dummies. Dummies between words precede
  the stop. One CS covers all slices including the final partial word.
- [ESP32-S3 port](../../examples/esp_idf_bringup/main/Port.h) keeps
  manual CS and the exclusive acquisition across polling transactions.
  The ordinary limit stays 64 bytes. Long spans allow commands through
  32,768 bytes with caller storage. S3 configures the optional input
  without internal pulls. The [SDK audit](../reference/esp-idf.md#polling-port-waits)
  still requires independent supervision. Checked the local v6.1.1
  source at `051e4c4eb20346e043cdd47bc388fde75ff8af63`, S3 buffer
  capacity and polling lock and retirement behavior.

### Held-CS checks

- [direct_segments](../../tests/test_direct_segments.cpp) checks both
  parts, both pin modes and pauses. Tested 12, 14.75, 20, 40 and 80 MHz
  with neighboring legal rates, SETCFG and long spans together, exact
  MOSI, RX counts, CS, holds and deadlines. Covered mismatched `0150`,
  invalid declarations, PME conflicts, a lost mux read on a shared bus,
  both stuck levels, missed pulses and stalled time. Injected pre-CS
  refusal, short and lost replies, late prefix and final slice, reset,
  contradictory progress, GPIO error and failed release. Checked all
  open flags, no replay and possible mailbox prefetch before usable RX.
  Resolve bus ownership first and apply [recovery](../architecture.md#recovery).
- [idf_port](../../tests/test_idf_port.cpp) checks input conflicts,
  manual CS across 137 bytes, private staging and retirement before
  sampling or release. Includes late start, failed shift, generation and
  time faults, and simultaneous CS and unlock errors. Static fixture and
  exerciser tests reject segmented startup.
- Extracted 86 files per package. Both standalone consumer settings
  passed. Default archives omit rate symbols. Rebuilt both extracted
  libraries with both direct options and passed `direct_rates`,
  `direct_segments` and `idf_port` linked to each.
- Strict GCC C++17 Release headers and 11 focused suites passed
  with direct alone, rates alone and both. This adds `direct_segments`,
  `idf_port` and `idf_exerciser` to the eight SETCFG suites. All 58
  passed with all features and maintenance in Release and in Debug
  with trapping UBSan and libstdc++ assertions. The inventory self-test
  passed for 309 rows, 132 selectors and 21 rejection cases.
- The 6.1.1 launcher lacked esp-clangd. Used the existing process-local
  environment helper and pinned SDK Python. Built the extracted ESP-IDF
  example with GNU 15.2.0 for ESP32-S3. All nine
  [map and binary checks](../../scripts/build_idf_examples.py) passed,
  including the synthetic LAN9254 40 MHz WAIT_ACK selection, the
  LAN9253 static direct selection without rates and the LAN9252 builds.
  These are build checks only. The wrapper owns the default native
  build, repository checks and publication of this checkpoint.

### Runtime parity

The wrapper verified main equal to origin/main at the parity base
`5535d2240f2f87c17e8e3f41d13f58494d92bfc4`.
The preceding receipt passed the 58 default suites, inventory, whitespace,
eligibility and repository checks. This phase b checkpoint changes host
tests, the model, documentation and inventory links. The library, example
port and package inputs are unchanged from the held-CS checkpoint.

Rechecked [53](prompt_53.md), the verified cache and all 14 paired pages
in the prompt's source audit. Two fresh parallel reviews covered source
constraints and independent cyclic vectors. Verified the results against
the system layout, reset domains, WAIT_ACK and RAM chunking code. Corrected
the [model](../../tests/support/ChipModel.h) to record aggregate counts
across slices, inject command-start contention once on the first clocks
and reload the declared pin bits on reset.

With both direct options compiled, [eight profiles](../../tests/support/SpiVectors.h)
exercise the existing public cases in 26 suites on each of LAN9253 and
LAN9254. At 12 MHz select SETCFG, long frames, timed stops or WAIT_ACK
individually. At 14.75 MHz select the higher clock alone, then combine
it with SETCFG and long frames under continuous clocks, timed stops and
WAIT_ACK. Nine clocks allow 610.17 ns. The existing FASTREAD and WRITE
vectors apply at both rates. Configured system READ takes eight bytes
instead of seven. The original static cases, compatibility controls on
all three chips and LAN9252 direct refusals remain in place.

- Replayed field and AL/DL access, mappings, image planning, buffer
  handoff, stack spans, pending events, IRQs, timers, pins, watchdogs,
  `030E` diagnostics, DC snapshots, clock controls, SYNC and latches.
  Checked wire transcripts, calls and effects including lost timestamp
  replies. The [IRQ suite](../../tests/test_host_irq.cpp) checks the
  status byte in the first configured dummy independently of WAIT_ACK.
- Replayed EEPROM reads, writes and reload, MII, PHY observations and
  maintenance, MMD, signal quality, wake, power and resets. The synthetic
  reload image preserves the SPI route. After reload or a core-only
  reset with SETCFG, simulate a reset that restores default counts
  before [new generation startup](../architecture.md#direct-rate-options).
  Retain configured framing for the core-only recovery polls. Chip and
  digital reset polls use defaults.
- [Stack replay](../../tests/test_stack_access.cpp) checks the 16-byte
  input and 112-byte output calls below, excluding startup and mapping.
  The peer sees the published payload. Cutting the write after byte 62
  commits through `116D` on CS rise in the model. The short port confirms
  61 bytes and the long command confirms zero. Both report 112 possible,
  retain the open buffer and withhold the continuation.

| Direct cyclic profile | Read bytes | Write bytes | CS count |
| --- | ---: | ---: | ---: |
| 12 or 14.75 MHz, 64-byte port | 21 | 64 + 54 | 3 |
| Same clocks, long frames | 21 | 115 | 2 |
| 80 MHz, SETCFG and long frames | 35 | 391 | 2 |

At 80 MHz the read uses 10 prefix bytes, 16 data and three gaps of
three. The write uses `3 + 112 + 84×2 + 27×4`. Tested all three ways
of pacing the pair. With stops the read slices are 10/7/7/7/4 and
the write slices are 17, 26 times 14, then 10. Checked the pin calls
and rejection before CS at deadline equality. Continuous clocks need
4 and 42 µs respectively including the posted hold. Reserving two
ticks per stop raises these bounds to 12 and 96 µs before overhead.

### Parity checks

The first replay exposed four fixture assumptions. Preserved a free
WAIT_ACK pad instead of selecting PME mapping `010`, corrected the
configured HW_CFG read, provided room for a 4096-byte upper mailbox
and updated the [event race](../../tests/test_al_events.cpp) for one
134-byte command. A segmented read stops on a lost header reply.
Lose the final byte to test an already consumed image. Checked no
duplicate acknowledgement and fresh polling after recovery. The
two-command case still tests withdrawal while pending. A strict GCC
array-bounds diagnostic on resizing the new FASTREAD vector was resolved
by allocating its final size directly.

All affected reruns passed. Strict C++17 Release passed 32 focused suites
each with direct alone, rates alone and both. All 58 passed with all
options and CLI maintenance in Release and Debug with trapping UBSan
and libstdc++ assertions. The 26 suites reuse selected transcripts and
fault cases under the additional profiles. The full static fault sweeps
still run. Inventory self-tests passed for 309 rows, 132 selectors and
21 rejection cases.

### Phase c review and fixes

The wrapper verified main equal to origin/main at the review base
`f0da70b9b6a64c7695e80674dc7ad3ff7bd87743`.
The preceding edit receipt on `5535d22` passed inventory, whitespace,
the native build and 58 suites, eligibility and repository checks.
The following review covers prompt 54 since `08fcaa2` and the corrections
on top of the dispatch revision. Two fresh parallel read-only reviews
checked source interpretation and access rights, and independent frame
and failure vectors. Rechecked both findings against the implementation
and reproduced them in the registered tests before applying the fixes.

- [Segmented exchange](../../src/DirectRates.cpp) rechecked only the
  current frame after CS selection and pin polling. It now subtracts
  retired bytes from the full reservation, including later register
  commands and RAM frames. [Delayed writes](../../tests/test_direct_segments.cpp)
  cover both chips. At 80 MHz, 12 bytes from `1003` through a nine-byte
  port need two commands, three internal stops and two posted holds.
  The deadline must exceed 12 µs. With 13 µs available, spending one
  tick on selection stops before any data clocks. Spending three on
  the first WAIT/ACK transition stops after `02 D0 03 A6`. The first
  byte can already be committed. Both paths release CS once and report
  the possible write without issuing the next command.
- The [S3 port](../../examples/esp_idf_bringup/main/Port.h) could accept
  a malformed 137-byte completion of the first 64-byte shift as a full
  command. It now validates each count before accumulation. The
  [fake backend](../../tests/test_idf_port.cpp) also reports 73 RX
  bytes on the second 64-byte shift with simultaneous native and unlock
  errors. The result retains both errors, 128 TX and 64 RX bytes.
  Checked polling start, end and release in the pinned SDK at
  `051e4c4eb20346e043cdd47bc388fde75ff8af63`. The actual backend
  reports the requested size after successful retirement. The malformed
  counts are fault injections.

Reverified the PDF cache, paired source pages above and LAN9252's
compatibility-only selection. Reconstructed the following frames from
figures 9-1, 9-7, 9-20/21 and 9-24 and tables 9-1 through 9-4.

| Selection | Independent check |
| --- | --- |
| Higher clock alone | At 14.75 MHz `0B 41 40 01 00 00` allows 610.17 ns from length to the PDI Control sample. 14,754,099 Hz fails. |
| Long FASTREAD | `0B 50 03 80 01`, one dummy, three pads and 128 payload bytes total 137. `FF 7F` encodes 16,383 but cannot authorize a contiguous span past RAM. |
| SETCFG at 80 MHz | `01` then 39 bytes with `06 00 03` at data index 3 and `00 02 04` at 18. Retain all other defaults. The first read has 49 clocks and the one-byte write tail has 40. |
| WAIT_ACK or timed pauses | Six bytes from `1003` at reset counts use read slices 5/4/4/1 or write slices 4/4/1. Sample only under CS after the PME and loaded pin checks. |

Reviewed configuration quarantine, abandonment, the external EEPROM
reload path, all eight parity profiles and the configured 80 MHz cycle.
Both B editions p. 49 describe temporary host disable during core reset.
Table 6-1 supports expecting retained counts when access resumes.
This remains a bench assumption. The [recovery contract](../architecture.md#direct-rate-options)
requires known defaults before the next generation. The passive fixture
still rejects SETCFG and segmented transfers.

### Phase c checks

- Both new regressions failed before correction and passed afterwards.
  GCC Release passed all 58 suites in each of four feature settings
  with direct alone, rates alone, both and all options. All 58 passed
  in Debug with trapping UBSan, libstdc++ assertions and all options.
  Both all-option runs included CLI maintenance. After clarifying the
  reset comment, rebuilt and reran `direct_rates`, `direct_segments`,
  `idf_port` and `reset_recovery` in the all-option Release build.
- Verified 86 files per PlatformIO and ESP-IDF extraction. Passed
  standalone headers, archive audits, the omitted client and both
  consumer settings. Checked for absent direct symbols by default.
  Built each extracted library with both direct options in strict
  C++17 Release and linked and ran `direct_rates`, `direct_segments`,
  `idf_port` and `stack_access` against each.
- The pinned launcher still lacked esp-clangd. Used the process-local
  6.1.1 environment helper and SDK Python with GNU 15.2.0. Rebuilt the
  ESP32-S3 example against the fresh component with the LAN9254
  segmented and LAN9253 static direct declarations. Both map and
  binary checks passed. The other seven SDK configurations retain
  phase b evidence only.
- Inventory self-tests passed for 309 rows, 132 selectors and 21
  rejection cases. Whitespace and eligibility passed. Prompt 54
  remains selected. The wrapper owns the default native and repository
  checks, commit and synchronization for this edit.

### Phase d acceptance

The wrapper verified main equal to origin/main at the revision above.
The phase c edits on `f0da70b` passed the wrapper's inventory, whitespace,
native build, 58 suites, eligibility and repository checks. The clean
acceptance receipt for `ddb6e7b` passed strict C++17 Release configure
and build with default options, 58 suites, the offline budget example,
whitespace, eligibility, reports, repository integrity and 17 repository
tests. The LAN9253 example used 592 B for 96 B of input and 640 B for
112 B of input, each with four SyncManagers.

Two fresh parallel read-only reviews covered source and access rights
and independent vectors for the 75 changed files since `08fcaa2`.
Neither found a closure blocker. Reverified the cached editions and
compared all 14 paired pages in the source audit plus 53 pp. 151,
153, 160 and 166 with 54 pp. 172, 174, 181 and 187. Checked the hand
calculations above against the final code. At 80 MHz the configured
six-byte read and write from `1003` use slices 10/7/7/1 and 8/14/1.
The two-command deadline check includes both nine-byte frames after
selection and pin polling. An impossible FIFO count cannot establish
completion of the remaining frame.

- Rebuilt the all-option Release configuration with CLI maintenance.
  All 35 selected suites passed, including the 26 parity suites,
  direct framing, model, fixture, exerciser and S3 port checks.
  Inventory self-tests passed for 309 rows, 132 selectors and 21
  rejection cases.
- Matched all 86 inputs in each phase c extraction, comparing the
  reserialized ESP-IDF manifest as YAML. Both default archives omit
  the direct planner and segmented exchange symbols. Fresh strict
  C++17 Release links of `direct_rates`, `direct_segments`, `idf_port`
  and `stack_access` passed against each archive with both options on.
- Rechecked the pinned SDK revision, example and board inputs, compiler
  definitions, maps and binaries of the phase c ESP32-S3 builds.
  The LAN9253 direct build excludes rates and the LAN9254 segmented
  build includes them. No firmware rebuild was needed in this phase.

Closure changes only the ledger, report and index. Eligibility selects
[55](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/55_lane-transport.md) with 54 complete.

### Evidence limits

The synthetic segmented board retains the read-only probe. No live
rate case or console command until pin timing, routing and framing
recovery are verified on a fixture. WAIT polarity and retention of
configured counts after a core-only reset remain bench assumptions.
Hosted CI is deferred. No Clang or AddressSanitizer result, hardware,
interoperability or conformance evidence. Physical qualification of
these options belongs to [79](../prompts/94_case-79-rates-capture.md).
