# Prompt 44 — Expose the remaining PDI-owned clock settings

Status: COMPLETE
Revision: eceb49552b21e2bb6371c592ed3959593952ac2a
Output: clock-controls
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the phase b base
`710a5fdc01664f91613d8bc0e0108d2f5341df56`.
Eligibility selected [44](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/44_clock-controls.md) with 43 complete.
Checked [SYNC](prompt_26.md), [LATCH](prompt_27.md) and
[standalone verification](prompt_39.md) against their implementations,
model, CTest registration, field assignments and package checks. The
focused results below cover the working changes on this base, using
synthetic revisions, four-wire Microchip SPI 80h and an external EEPROM.

Extended the [chip model](../../tests/support/ChipModel.h) first. Added
[ClockControls](../../src/ClockControls.cpp) and [SyncStart](../../src/SyncStart.cpp)
with separate default-off options `LAN925X_ENABLE_CLOCK_CONTROLS` and
`LAN925X_ENABLE_SYNC_START`. The [public workspaces](../../include/LAN925x/Controller.h)
use the existing grouped CSR path and [shared effect tracking](../../src/ClockAccess.h).
Updated operation IDs, session access, CMake, both export manifests,
[API and recovery](../architecture.md#clock-controls), support, verification,
README, change log, [clock notes](../reference/events-and-clocks.md#read-the-right-clock)
and all seven [inventory](../reference/chip-inventory.json) rows.
The existing clock case observes time. No write case or console command
can establish an isolated clock domain, stable peer assignment, verified
LATCH0 stimulus and inhibited dependent outputs. Leave values, reference
selection, scheduling and synchronization policy with the caller.

### Source and rights review

Verified all 32 cached PDFs against the [manifest](../reference/README.md).
Compared the original PDI columns and notes in 52 pp. 276–291,
53 pp. 347–362 and 54 pp. 369–384. Addresses below are hexadecimal.

| Field or evidence | LAN9252 DS00001909A | LAN9253 DS00003421B | LAN9254 DS00003422B |
| --- | --- | --- | --- |
| 0910 low DWORD comparison | 278 RO, note 38 | 349 W, note 42 | 371 W, note 42 |
| 0920 offset, 0928 delay | 279 RO | 350 R/W | 372 R/W |
| 0930 speed start | 280 RO | 351 R/W | 373 R/W |
| 0934 and 0935 filter depths | 281 RO | 352 R/W | 374 R/W |
| 0980 control, 0981 activation, 0990 start | 282, 283, 285 R/W start | 353, 354, 356 R/W start | 375, 376, 378 R/W start |
| SPI pads, sharing, routing and rising capture | 13–16, 197, 247, 289 | 13–14, 58, 262, 317, 360 | 13–15, 58, 283, 338, 382 |
| CSR flows and alignment note 4 | 209–210 figs. 12-10/11, 218 table 12-14 | 277–278 figs. 11-12/13, 288 table 11-17 | 298–299 figs. 11-12/13, 309 table 11-17 |

Notes 38 and 42 discuss ECAT writes. The separate 53/54 PDI comparison
uses LATCH0 positive edge time. No time setting or edge read occurs.
Use two aligned DWORDs for offset, one for delay, a word in 0080–3FFF
for speed start and one byte in 0–15 for each filter. Speed start
clears 092C and 0932. Time filter clears 092C. Speed filter resets
its internal state. None has a documented assignment bit. Require the
network declaration on every call and refuse all six on LAN9252.

The separate start right requires 0980 bit 0 clear on every part.
Activation bit 4 and the start note naming auto-activation bit 3
conflict. Require both clear along with active bit 0 because the two
DWORDs use separate commands. Check control and activation before each
half of the write and inactive readback and again after both reads.
Keep the peer quiescent throughout. The read field denotes next SYNC0.
This interpretation remains bench-unverified until
[prompt 71](../prompts/94_case-71-clock-capture.md).

Two fresh parallel read-only reviews checked original rights and derived
independent vectors. The rights review found no blocker. Confirmed and
fixed the vector review's finding that the pending offset result advanced
the address before the second command. A regression checks 0920 on the
completed low poll and 0924 at the next launch. With one poll the 14
SYNC commands take 56 exchanges. Writes launch at 11 and 23, readback
ends at 36 and 48 and final guards finish at 56. At 40 MHz the 432/472
wire bytes on 52 versus 53/54 require more than 87/95 microseconds.

### Focused checks on the working changes

- [Public tests](../../tests/test_clock_controls.cpp) compare an independent
  rights table with both declarations on every part. Checked exact MOSI,
  CS, RX, counts, deadlines, guard changes, inactive readback, mismatches,
  reserved bits, value boundaries, reentry, abandonment and two controllers.
  Checked 20, 40 and 80 MHz. Startup, observations and refused stack
  writes leave the targets untouched. Disabled builds check API absence.
  The [model suite](../../tests/test_chip_model.cpp) checks raw refusals.
  Moved its synthetic extension hook off 0920 after the new offset model
  intercepted that test. The corrected suite passed.
- Seven faults at every exchange give 1,568 cases across admitted fields
  and parts. Covered pre-CS refusal, short, lost and late replies, reset,
  failed release and combined native and cleanup errors. On a lost 0930
  or 0934 launch, `discardObservations()` invalidates caller-held evidence
  even before simulated completion. The driver has no reusable sample.
  Fresh reads after recovery verify the appropriate resets without replay.
  Keep both half effects. Restore CS on `busNotReleased`, resolve
  `csrCommandOutstanding`, repeat startup and reconcile any
  `writePossiblyCommitted` with the peer. DATA staging alone cannot
  change the target. Isolate and reset externally if unresolved.
  No retained transfer, FIFO, buffer, EEPROM or MII flags.
- Strict GCC 15.1 C++17 Release with each option alone and Debug with
  trapping UBSan and libstdc++ assertions with all features off and on
  passed isolated headers and 9/9 suites each. Ran clock_controls,
  register_catalog, csr_write, reset_recovery, stack_access, dc_snapshots,
  sync_pulses, latch_capture and chip_model. Inventory self-test passed
  309 rows, 132 selectors and 21 rejection cases.
- Final PlatformIO and ESP-IDF extractions each verified 70 files,
  isolated headers, standalone clients, CMake target and source consumers.
  PlatformIO native 1.2.1 ran the measurement consumer. Both extracted
  libraries passed the clock suite with both options enabled at O3 with
  trapping UBSan. GNU nm confirmed neither operation in default archives,
  only the selected operation in each single-option build and both in the
  enabled exports. Four Release archive audits found only abort imported
  and no writable objects.
- Verified ESP-IDF 6.1.1 at workflow pin `051e4c4e`. Launcher activation
  failed to find esp-clangd. The installed side-by-side helper, SDK Python,
  process-local paths and Xtensa GCC 15.2 built the extracted ESP32-S3
  consumer. Verified both definitions, both operations in the component
  archive, ELF, consumer map and binary. Compile evidence only.

### Phase c independent review

The wrapper verified main equal to origin/main at the phase c base
`4eab8bdf86f4eaa634cd951142aa4e77296def2d`.
The edit receipt on `710a5fd` covered the phase b changes. Both
inventory checks, whitespace, native configure and build, 48/48 tests,
eligibility, reports, repository integrity and 17 repository tests passed.
Reviewed the 23-file diff against the prompt, the three producers, the
shared CSR and recovery paths, stack access, package lists and inventory.
Two fresh parallel read-only reviews checked rights and independent
test vectors. Reverified all 32 cached PDFs and compared the 48 clock
pages, including the PDI columns and notes, with the table above.

Confirmed the source review finding on 52 pp. 278–279, 53 pp. 349–350
and 54 pp. 371–372. Each 0920 description repeats the 0918 receive
capture and port 0 wording. Documented the explicit additive offset
definition, PDI rights and possible effect of the first DWORD in the
[clock reference](../reference/events-and-clocks.md#read-the-right-clock)
and linked it from the [API guide](../architecture.md#clock-controls).
The model checks storage. Actual clock response and partial update
timing remain for [bench 71](../prompts/94_case-71-clock-capture.md), along
with start ownership, extension and inactive readback. No driver,
test or package change was needed.

The vector review confirmed the command counts, wire bounds and 1,568
fault cases. Traced both half effects through launch, completion and
failure. The driver never repeats a comparison after a lost reply.
The default stack write path admits neither the adjustments nor start.

### Phase c checks

- Reran the nine focused suites above in both single-option Release
  builds and both trapping UBSan builds. All four passed 9/9. Inventory
  self-test passed 309 rows, 132 selectors and 21 rejection cases.
- Matched each 70-file phase b extraction to the checkout, comparing
  the reserialized ESP-IDF manifest as YAML. Rechecked consumer
  dependencies, both CMake modes, omitted and linked standalone clients
  and the managed native 112-byte example. Verified the expected symbols
  in default, individual and combined archives. Confirmed both options
  and entry points in the existing ESP32-S3 build. No target rebuild.
- Reran the enabled clock suite against each extracted library at O3
  with trapping UBSan. Additional temporary vectors per package covered
  20, 30, 30.000001, 40 and 80 MHz on all admitted parts and fields.
  Passed 75 deadline boundary pairs followed by silent refusals without
  a new declaration, 485 expirations between calls and 1,600 launch
  faults with unknown progress. For zero through seven clocked bytes,
  with and without failed CS release, the driver retained possible
  effects. Only seven bytes launched the modeled command. Recovery
  never replayed it.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. The phase c documentation receipt on `4eab8bd` passed inventory,
whitespace, eligibility and repository checks. Clean acceptance on
`eceb495` passed whitespace, strict C++17 Release configure and build,
48/48 default suites, the budget example, eligibility, reports,
repository integrity and 17 repository tests. The two LAN9253 layouts
used 592 and 640 bytes with four SyncManagers each.

Two fresh parallel read-only reviews covered original rights and
independently derived vectors. Neither found a blocker. Reverified the
32 cached PDFs and compared the 48 clock pages with the seven inventory
rows and the 23-file diff from `710a5fd`. Confirmed LAN9252 refusals,
the LAN9253/54 LATCH0 comparison, difference resets, possible effects
after a lost reply and inactive SYNC start guards on all three parts.

- Strict GCC Release with all options and console maintenance passed
  48/48. The standalone check reconciled 867 inventory variants and
  found only `abort` imported and no writable objects in the archive.
  Both single-option Release builds and both trapping UBSan builds
  passed the nine focused suites each. Inventory self-test passed
  309 rows, 132 selectors and 21 rejection cases.
- Matched each 70-file extraction to the accepted checkout, including
  the reserialized component manifest. Rechecked isolated dependencies,
  CMake target and source consumers, standalone clients, the managed
  native example and enabled and disabled archive symbols. Each export
  passed the optimized clock suite and the phase c supplemental vectors
  under trapping UBSan. Verified both definitions and symbols in the
  existing ESP32-S3 build. No target rebuild.

Only the ledger, index and this report changed at closure. Offset timing,
SYNC start ownership, extension and inactive readback remain unverified
until [prompt 71](../prompts/94_case-71-clock-capture.md). Hosted CI deferred.
No local Clang or ASan run, hardware access, programming, physical timing,
interoperability or conformance evidence.
