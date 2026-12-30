# Prompt 50 — Plan direct SPI commands and their internal waits

Status: COMPLETE
Revision: 793cbaba5e6817d506594e8b0460473f10b72861
Output: direct-timing
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`cc93ebaedd9b2a7fc0e9b6da1ebdc653d49b71f9`.
Eligibility selected [50](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/50_direct-timing.md) with 49 complete.
Checked [6](prompt_6.md) against SystemAccess.cpp, SystemTiming.h and
system_frames, [8](prompt_8.md) against StartupRecipe.cpp and startup_recipe,
and [39](prompt_39.md) against standalone reconciliation, the chip inventory
and package inputs. Results below cover the working changes on this base.

Extended [ChipModel](../../tests/support/ChipModel.h) first to record
internal byte counts for direct reads and writes. Added
[`planDirect`](../../include/LAN925x/DirectPlan.h) and its
[implementation](../../src/DirectPlan.cpp), umbrella include, CMake
option, source list, both exports and registered tests. Updated README,
changelog, API, support and probe matrices, [timing guide](../spi.md#direct-timing)
and the owned [PDI 0x82 row](../reference/chip-inventory.json).
The inventory check caught extra page citations in the fixed baseline.
Kept the original selection pages there and the timing audit here.

`LAN925X_ENABLE_DIRECT_SPI` defaults off. Plan one continuous command
on four-wire LAN9253/54 SPI 0x82 with external configuration EEPROM,
declared revision and reset dummy counts. Only FASTREAD and writes at
10–12 MHz with 1–127 valid bytes return frames. READ can report timing
constraints. Pauses, WAIT_ACK, changed dummies and longer payloads
remain for [54](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/54_direct-rates.md). LAN9252 is rejected.
Keep each command in the core or RAM window. System DWORDs stay on the
existing path. No access grant, callbacks, deadlines, device effects,
recovery flags or changes to compatibility startup. A live console command
or fixture case needs the validated direct binding and ownership checks
in 51–53 before [78](../prompts/94_case-78-direct-capture.md).

### Source and timing review

Verified all 32 cached PDFs. Compared normalized text of DS00003421B
pp. 142–178 with DS00003422B pp. 163–199. The paired sections agree.
Two parallel read-only reviews independently checked sources and rights
and derived test vectors. Rechecked the [originals](../reference/README.md)
and confirmed the model gaps for multiword FASTREAD and DWORD buffering.

| LAN9253 | LAN9254 | Basis |
| --- | --- | --- |
| 13, 24, 368 | 13, 24, 390 | Tables 3-1, 3-7 and 13-2. Pin 10 shares WAIT_ACK, PME and strap functions. No handshake or assumption about a loaded pin level. AN3621 DS00003621A tables 3 and 7 establish offsets and PDI support only. |
| 142–147, 151–153, 160–161 | 163–168, 172–174, 181–182 | Tables 9-1 to 9-3 including notes 2–5. Use single-lane SPI. FASTREAD has one initial dummy and excludes padding from length. READ and WRITE have none. No inter-data or trailing dummies. |
| 166–172 | 187–193 | Sections 9.3.1–2. Fixed and descending FASTREAD require aligned full DWORDs. Incrementing FASTREAD can start with pads. WRITE control 11 accumulates to lane 3 or CS rise. |
| 172–178 | 193–199 | Section 9.3.2.3 permits a slow clock with fixed dummy counts. Figures 9-19–21 and §9.4 locate request and error edges. Table 9-4 notes 11–12 limit READ to 30 MHz and separate output delay from internal waits. |

Hand calculation uses floor(clocks × 1,000,000,000 / required ns)
in Hz. The last two columns show available ns at the actual test clocks,
rounded down. No credit for CS hold or a delayed sample.

| Interval | Clocks | Required ns | Last Hz | 10 MHz | 12 MHz |
| --- | ---: | ---: | ---: | ---: | ---: |
| READ first | 1 | 370 | 2,702,702 | 100 | 83 |
| READ following | 8 | 370 | 21,621,621 | 800 | 666 |
| FASTREAD first | 9 | 610 | 14,754,098 | 900 | 750 |
| FASTREAD following | 32 | 610 | 52,459,016 | 3,200 | 2,666 |
| Byte write following | 8 | 250 | 32,000,000 | 800 | 666 |
| DWORD write following full | 32 | 490 | 65,306,122 | 3,200 | 2,666 |
| Following final byte | 8 | 490 | 16,326,530 | 800 | 666 |
| Following final two bytes | 16 | 490 | 32,653,061 | 1,600 | 1,333 |
| Following final three bytes | 24 | 490 | 48,979,591 | 2,400 | 2,000 |

The first read has one clock to the next rising edge plus eight
for FASTREAD's dummy. A pad starts the next fetch. Each subsequent
DWORD has 32 clocks even when the last response is short. At 20 MHz
the first intervals are 50 and 450 ns. Both miss despite a valid ID.
A write starts without a prior interval. For a following partial DWORD
count eight clocks per final byte up to CS rise. After release reserve
250, 330, 410 or 490 ns for one through four bytes in the last internal
write before any new instruction. Byte buffering always ends with one.

### Phase b focused checks

- [direct_timing](../../tests/test_direct_plan.cpp) exercised both sides
  of every limit in Hz and ns, declaration and range refusals, capacity,
  exact headers, padding, progression and readback. For each direct part
  ran 1,524 model sessions across four lanes, 127 lengths and three
  commands. `0B 50 03 7F 00` plus three pads and 127 valid bytes takes
  135 bytes. A 128-byte request is refused. Verified the guide example
  by compiling and running it. Independently checked the table arithmetic.
- [chip_model](../../tests/test_chip_model.cpp) exercised prefetch on the
  first pad and early CS. A failed-release regression initially caught
  premature partial writes on both parts. Hold that tail until actual
  release and commit it once. The two regressions now pass.
- Strict GCC 15.1 C++17 Release and public headers passed with defaults,
  direct alone and all options with trapping UBSan and libstdc++ assertions.
  Eight suites passed in each build, including the two above, system_frames,
  startup_recipe, compatibility_startup, spi_host_probe, probe_compatibility
  and fifo_burst_sizes. GNU nm found the planner only in enabled archives.
  Inventory self-test passed 309 rows, 132 selectors and 21 rejection cases.
- Verified 82 files in each actual PlatformIO and ESP-IDF extraction.
  Both CMake target and source consumers passed with direct enabled,
  including dependency isolation and planner tests linked to each archive.
  Managed PlatformIO 6.2.0 with native 1.2.1 and a process-local copy of
  SCons 4.11.1 ran the 112-byte example. Hosted PlatformIO 6.1.19 was unrun.
- The ESP-IDF launcher failed activation on missing esp-clangd. Used
  the installed 6.1.1 helper, SDK Python and process-local paths at
  workflow revision 051e4c4e. Built the extracted ESP32-S3 consumer
  with direct enabled. Verified ELF, map, binary and planner symbol in
  the component archive. The consumer does not call the planner.

### Phase c independent review

The wrapper verified main equal to origin/main at
`a4fd2493e870d72c8b0045b8ab226ac15e8f9d59`.
Its native receipt on the phase b edits over `cc93ebae` passed both
inventory checks, whitespace, configure and build, all 54 tests,
eligibility, reports and both repository checks. Reviewed the full
20-file diff through `a4fd2493`. Two fresh parallel reviews covered
sources and access rights, and independent vectors and fault handling.
Neither found a planner defect. Compatibility startup stays closed on
`0x82` even with the option enabled.

Reverified 32 cached PDFs, compared the paired sections above and
inspected figures 9-19 to 9-21 on both parts. Recalculated each table
limit and checked one hertz above it. For FASTREAD, §9.3.2.1 and
figure 9-20 notes 2 and 5–7 put the initial wait after the length and
start the next fetch on the first pad or data byte. At 12 MHz, nine
clocks give 750 ns. Figure 9-21 notes 4 and 8–9 show when the chip
posts a write. Reaching lane 3 posts it immediately. A partial tail
that stops earlier posts on CS rise. Even a one-byte tail gives 666
whole ns before release against 490 ns required, then needs 250 ns idle.

- Corrected the [timing guide](../spi.md#direct-timing) to separate
  the 12 MHz profile ceiling from the 14,754,098 Hz internal limit,
  include clock pauses and count idle by the last internal write.
- Added a [chip_model regression](../../tests/test_chip_model.cpp) for
  reset with CS stuck low after `02 D0 04 AA BB`. Releasing CS leaves
  the new RAM image untouched. Omitting the reset of the pending write
  in a disposable model copy failed the new check on both direct maps.

### Phase c checks

- The same eight focused suites and public header targets passed in
  strict GCC 15.1 C++17 Release with defaults, direct alone and all
  options, the last with trapping UBSan and libstdc++ assertions.
  GNU nm confirmed both public planner symbols only in enabled builds.
  Inventory self-test passed all 21 rejection cases.
- A separate byte walk checked 31,459,840 plans against the all-options
  archive at 12 MHz. Covered both parts, every start from `0000` through
  `3000`, lengths 1–128 and all ten legal command and progression pairs.
  Window, length, READ timing and frame availability results agreed.
- All 82 inputs matched each phase b extraction, comparing the repacked
  component manifest as YAML. Both CMake consumer modes, newly linked
  planner vectors against both archives and the PlatformIO native
  example passed. Verified the existing ESP-IDF 6.1.1 ESP32-S3 compile
  entry, direct feature definition, component planner symbol, ELF, map
  and binary. No packaged input changed, so firmware was not rebuilt.

### Phase d final acceptance

The wrapper passed both inventory checks, whitespace, native configure
and build, 54 tests, eligibility, reports and both repository checks on
the phase c edits over `a4fd2493`. It verified main equal to origin/main
at the revision above. Clean acceptance on that revision passed strict
GCC C++17 Release configure and build, all 54 CTest suites, the LAN9253
budget example (592 B and 640 B used), whitespace, eligibility, reports,
repository integrity and all 17 repository tests.

Two fresh parallel reviews found no blocker. Reverified 32 cached PDFs,
the paired SPI sections and figures above, pin selection and AN3621
tables 3 and 7. All nine calculated limits held at the last whole Hz
and failed one Hz higher. Rechecked the 135-byte padded frame, posted
write idle and the reset regression on both direct maps. At 20 MHz
the system ID succeeds while both initial core read waits fail.

The eight focused suites and public headers passed again with defaults,
direct alone and all options, the last with trapping UBSan and libstdc++
assertions. Confirmed both planner symbols absent by default and present
in both enabled builds. The independent byte walk matched all 31,459,840
plans. Inventory self-test passed 309 rows, 132 selectors and 21 rejection
cases.

Both extractions matched all 82 accepted package inputs. Both CMake
consumer modes, planner tests linked anew against each archive and the
PlatformIO native example passed. Verified the existing ESP-IDF 6.1.1
ESP32-S3 build inputs, feature definition, component planner symbol,
ELF, map and binary without rebuilding firmware.

Closure changes only this report, the index and the ledger. Hosted CI
deferred. No Clang, ASan, Arduino, hardware, interoperability or
conformance result. Internal waits remain preliminary. Verify pin
margins, actual framing, CS release and posted write completion on an
authorized fixture in [78](../prompts/94_case-78-direct-capture.md).
