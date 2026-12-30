# Prompt 20 — Write process RAM with explicit commitment uncertainty

Status: COMPLETE
Revision: 179ed9641ef73f3f1e28b19defd13d0d41941cb9
Output: fifo-write
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`a0c1b05f84a5730f24498aa7f16946d064a7d273`.
Eligibility selected 20 with 19 complete. Checked the [engine](prompt_18.md),
[window](prompt_17.md), [read path](prompt_19.md) and
[recovery rules](../architecture.md#recovery) against the current sources
and tests. The following results cover focused checks of the working diff.

- [Controller::FifoWrite](../../include/LAN925x/Controller.h) takes an
  immutable source for a mapped image, one span or declared scratch RAM.
  The two named directions share the stepping and storage implementation.
  Keep the source stable through the final check. Only a successful
  mapped span supplies the successor. Read validity predicates stay false.
- [PramEngine](../../src/PramEngine.cpp) checks live free slots before
  each push, using `planFifoBurst` or the same calculation in
  `planWindowBurst` for explicitly enabled upper access. It reserves
  grants, headers, padded payload and completion under the original
  deadline. Start takes at most three exchanges and each check at most
  two. B bursts and N polls per wait cost at most `3 + B + (B + 1) * N`
  exchanges. B cannot exceed the padded word count.
- [SystemAccess](../../src/SystemAccess.cpp) sends complete DWORDs under
  one CS at fixed address `0x0020`. It zeroes unused lanes and checks
  generation and mapping epoch through publication. Wire totals include
  framing. Four times `hostWords` counts confirmed FIFO bytes. `hostBytes`
  excludes padding. Subtract queued words before calculating confirmed
  core progress. A lost burst adds up to its full valid length to the
  possible ESC effects, even with zero reported TX and RX.
- The [model](../../tests/support/ChipModel.h) now accepts a fixed-address
  burst one DWORD at a time through the ordinary READY and access checks.
  [Raw tests](../../tests/test_chip_model.cpp) cover 48 cutoffs. The
  [read](../../tests/test_fifo_read.cpp) and [write](../../tests/test_fifo_write.cpp)
  suites share a [startup fixture](../../tests/support/FifoRig.h).
  Registered `fifo_write` in CMake and the [inventory](../reference/chip-inventory.json).
  Updated the README, change log, support, verification, SPI and
  architecture guides. Package file lists stay unchanged.

### Sources and parallel reviews

Verified all 32 cached PDFs offline. Reviewed the [Microchip editions](../reference/README.md)
for four-wire compatibility SPI `0x80` with a loaded external configuration
EEPROM. Model revisions are synthetic.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pins, PDI and loaded EEPROM | 12–16, 242, 294 | 13–14, 311, 365 | 13–15, 332, 387 |
| READY prerequisite for writes | 49 | 59 | 59 |
| Read after write, CS and clock limits | 35–36, 119 | 43–44, 178 | 43–44, 199 |
| WRITE figures 10-11 and 9-13, address and dummy clocks | 113 | 146, 159–161 | 167, 180–182 |
| Write procedure, edge lanes, final DWORD note and FIFO port | 212–213, 216 | 280–281, 286 | 301–302, 307 |
| Address, length, free slots, BUSY and manager interrupt | 221–222, 274 | 291–292, 345 | 312–313, 367 |

WRITE uses zero dummy bytes at the declared defaults. The 50 ns CS
gap and 24 header clocks give 350 ns at 80 MHz for a 50 ns FIFO to
command read requirement. Compatibility writes commit complete DWORDs.
An incomplete final word leaves earlier pushes intact. The first core
byte can clear a notification and the last can release the buffer.
Only BUSY clear with ABORT clear and all slots free confirms engine
completion. The caller must still reconcile [manager effects](../reference/process-data.md#open-and-close-a-buffer-exactly-once)
and peer receipt. No outside code, fixtures or tables were imported.

Two fresh parallel read-only reviews checked sources and rights and
independently enumerated the lane and fault vectors. Neither found a
blocker. Clarified the [WRITE header](../spi.md#indirect-access-on-0x80)
and added a lost five-slot burst and paired one-byte mailbox tail cases.

### Focused checks

- The independent address walk checks MOSI, RX length, CS, zero lanes,
  source and RAM guards on all parts at 20, 30, 30.000001, 40 and 80 MHz.
  Four alignments and lengths 1–8, 63–65, 112, 255–257 and 400 give
  960 cases at a 64-byte cap. Independent enumeration gives 2,280
  bursts, 8,400 exchanges and 147,240 wire bytes. Also checked 9 and 67 byte caps, the
  full lower window and explicitly enabled 8 KiB on LAN9253/54.
- At 20 MHz the aligned 112-byte write used 63 and 55 data-frame bytes,
  eight exchanges and 160 wire bytes. A five-slot second grant followed
  by a full queue, eight free slots and delayed completion gave 63, 23
  and 35 bytes, twelve exchanges and 184 wire bytes. The tighter budget
  stopped before the second push. Losing that push left 60 confirmed
  host bytes and 16 confirmed core bytes. The model reached the upper
  bound of 80 without touching the final byte.
- All 2,208 last-burst cutoffs returned the same zero-count native
  error with unknown clocks. The model accepted the final word in 72
  cases. Compared actual RAM, confirmed and possible
  progress, inhibited reuse and preservation across explicit abort.
  A separate one-byte mailbox tail remained unchanged after six wire
  bytes and changed after seven. Both reports retained
  possible closure, zero confirmed bytes and no successor.
- Covered bad requests, pre-CS refusal, short, lost, late, reset,
  failed release, remap, abandonment, stuck BUSY and two controllers.
  A final remap after idle withheld the successor. Abort cleared only
  the engine obligation after bus recovery. Startup revoked old tokens.
  The synchronous port retires every transfer and issues no CSR command
  during FIFO access.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no exceptions or RTTI passed isolated headers and all 22 suites with
  features off and on. Verified the upper option on zero and 47 of 47
  compilation units respectively. Inventory checks passed 309 rows and
  132 selectors and rejected 11 mutations. Seven temporary driver changes
  to bounds, completion, successor timing, lanes, offset or padding each
  failed the write suite.
- Matched 46 files per extraction, comparing the component manifest
  as YAML. After correcting the local core path, managed PlatformIO
  6.2.0 and standalone 6.1.19 passed with separate cached SCons. Both CMake client
  modes passed. Optimized NDEBUG UBSan runs on all three extractions
  with the upper option off and on passed the write suite, guide example
  and 3,780 paired deadline cases covering 63,543 bursts per run.
- ESP-IDF 6.1.1 activation could not locate esp-clangd. Checked the
  detached SDK revision against the workflow pin and used the side-by-side
  environment helper, process-local paths, SDK Python and Xtensa GCC 15.2
  without compiler caching. Verified all 15 component source paths and
  objects, ELFs and binaries for the ESP32-S3 consumer, offline and
  declared compile-only builds.

### Phase b correction after the Release build failure

The wrapper passed both inventory checks, whitespace and configuration.
GCC 15.1 at `-O3` then rejected the indexed store in the test pattern
generator with `-Werror=stringop-overflow`. The allocation used unchecked
`n + 2` arithmetic. The helper now appends a guard, the payload and a
second guard. The write suite compiled and ran against the extracted
component with the wrapper's strict Release flags unchanged.

Two fresh parallel read-only reviews rechecked the source and access
rules and independently verified the vectors. Neither found a blocker.
Updated the SPI guide to distinguish single register writes from bursts.
The reduced-grant test now restarts from the last successful window.
Following the vector review, added 15 cases that lower READY at the
first data CS after a valid grant. The model refuses all pushes and
leaves RAM untouched. The test port reports a transfer error. The
driver preserves possible visibility of all 59 valid bytes and inhibits
reuse. This simulated error makes no claim about hardware signalling.
Bypassing the model's READY check in a temporary copy failed this test.

Both strict UBSan builds passed all 22 suites again. All seven driver
mutations were detected. Rechecked the package inputs and ESP32-S3
artifacts, reran both PlatformIO and CMake clients and rebuilt all six
optimized package tests. Each run passed the revised write suite, guide
example and deadline sweep above. No packaged files changed in the correction.

### Phase c independent review

Phase c began with main equal to origin/main at
`b029687672f10b52b38a1780d47a125b2b48137f`.
Its phase b working-tree receipt passed both inventory checks, whitespace,
strict Release configuration and build, all 22 suites, eligibility, reports
and both repository checks. Reviewed the full change from the phase b
base against prompt 20 and the window, engine, read and recovery contracts.
Two fresh parallel read-only reviews covered sources and access rights
and independently derived lane and fault vectors. Neither found a blocker.
The review checkpoint updated only the report and index and left
prompt 20 open for clean acceptance.

Verified all 32 cached PDFs offline and checked the pages above, including
the WRITE figures, dummy defaults, lane tables and final DWORD notes.
The command fields on pp. 222, 292 and 313 count a slot as free again
when the core takes the word. A drain can therefore advance `coreBytes`
while BUSY remains set. Only confirmed idle followed by a successful
time, generation and mapping check can return the next window.
Independent enumeration reproduced the 960 guarded cases, 2,280 bursts,
8,400 exchanges and 147,240 wire bytes. Of 2,208 last-burst cutoffs,
72 delivered the final word.

### Phase c focused checks

- Both existing strict GCC UBSan builds passed all 22 suites again.
  Verified the upper-window definition on zero and 47 of 47 compilation
  units respectively. Inventory checks passed 309 rows and 132 selectors
  and rejected all 11 mutations.
- Matched 46 files per existing extraction, comparing the component
  manifest as YAML. Reran both PlatformIO native clients and both CMake
  consumer tests. All passed. Rechecked the SDK pin, 15 component source
  paths and objects, ELF and binary for each of the three ESP32-S3 builds.
- Built a temporary optimized NDEBUG UBSan test against each extraction
  with the upper option off and on. It wrote a 400-byte mailbox at
  every alignment and five rates on all three models. After the first
  15 words it filled the last slot, then waited at zero credits before
  freeing successively larger groups. Cut each data frame at every
  byte boundary with a lost reply and separately refused it before CS.
  Compared exact MOSI, wire totals, guarded RAM after draining, host
  and core bounds, boundary effects, inhibited reuse and explicit abort.
  The controls held BUSY after draining and succeeded on the final poll.

| Per extraction | Controls | Lost replies | Pre-CS refusals | Faults after 255 confirmed bytes |
| --- | ---: | ---: | ---: | ---: |
| Lower window | 60 | 27,540 | 840 | 8,280 |
| Upper option on, including crossings of `0x1FFF` on 53/54 | 100 | 45,900 | 1,400 | 13,800 |

- A separate temporary UBSan test passed 1,200 interruptions of the
  lower-window write. Injected deadline expiry, clock rollback, generation
  change or remap before the last push, at its return or publication,
  and at the final idle return or publication. All cases preserved
  the applicable progress and open conditions, withheld the successor
  and refused a new write before CS.

### Phase d acceptance

The wrapper passed the phase c documentation checkpoint. Clean acceptance
passed on the revision above with main equal to origin/main.
Acceptance covered whitespace, strict C++17 Release configuration and
build, all 22 suites, the offline budget example, eligibility, reports,
repository integrity and all 13 repository tests. The LAN9253 example
used 592 B and 640 B with four SyncManagers in each case.

Two fresh parallel read-only reviews checked the full prompt diff for
source and access rights and independently derived lane and failure
vectors. Neither found a blocker. Verified all 32 cached PDFs offline.
Rechecked the wire capacity example, manager boundaries, full DWORD
requirement, live credits and BUSY completion. The inventory self-test
passed 309 rows and 132 selectors and rejected all 11 mutations.

- Both strict UBSan builds passed all 22 suites again. The upper option
  was enabled in zero of 47 units by default and all 47 with all features on. Matched
  all 46 files per extraction and reran both PlatformIO native clients
  and both CMake consumer modes. Verified the pinned SDK and all 15
  component objects, ELF and binary in each existing ESP32-S3 build.
  All six package runs passed the write suite, guide example, deadline
  and changing-credit sweeps again. All 1,200 interruptions passed.
- A temporary UBSan test wrote the first 111 bytes of the worked SM3
  image and then its last byte at `0x119F`. It also wrote six-byte
  mailbox prefixes and isolated tails in each lane at `0x1FFC–0x1FFF`
  and, when enabled on 53/54, `0x2FFC–0x2FFF`. Mailbox lengths were
  255, 256, 257 and 400. Across all three parts and five rates, the
  default build passed 255 lost-reply pairs and 255 success controls.
  The enabled build passed 415 pairs and 415 controls.
  Six wire bytes left the tail unchanged and seven committed it.
  Both lost replies reported zero confirmed bytes for the tail, one
  possible byte and possible closure. Abort preserved RAM and the
  buffer and write obligations. Only successful idle confirmation
  returned a closed window. Guards and gaps stayed intact.

Closure changes only the ledger, index and this report. Eligibility
selects [prompt 21](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/21_buffer-handoff.md) with 20 complete.
Hosted CI is deferred. No Clang, ASan, hardware, timing measurement,
interoperability or conformance run. LAN9253/54 procedure notes limit
the FIFO to `0x1FFF` while the address registers allow `0x2FFF`.
Upper aliasing and physical manager effects remain for
[prompt 68](../prompts/94_case-68-ram-capture.md) and [prompt 69](../prompts/94_case-69-manager-capture.md).
