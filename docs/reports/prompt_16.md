# Prompt 16 — Observe SyncManagers and FMMUs and perform owned manager actions

Status: COMPLETE
Revision: aab6f1ae93d11f5cccdb39882fba9cf549ca1add
Output: mappings
Checks: PASS

## Evidence

### Phase b delivery

Phase b started on clean main at `0e97910f5c050a27ff817b1c24c9fab0864dc876`,
matching origin/main. Eligibility selected 16 with 15 complete. Checked the
[checked-writes prerequisite](prompt_13.md), current [grouped AL/DL
access](prompt_15.md) and [recovery](prompt_14.md) against the code,
model, tests and package inputs. Results cover the working changes
on that base for four-wire SPI `0x80`, an external configuration EEPROM
and synthetic revisions on LAN9252, LAN9253 and LAN9254.

- Extended the [model](../../tests/support/ChipModel.h) first with
  independent field widths, rights, reset status and pending activation
  bits. [Mappings.cpp](../../src/Mappings.cpp) implements the stepped
  and blocking [controller calls](../architecture.md#syncmanagers-and-fmmus).
  The source list and both package manifests include it.
- [CoreAccess](../../src/CoreAccess.cpp) shares grouped command launch,
  reservation and polling with [AlDl](../../src/AlDl.cpp). Each command
  uses at most N + 3 exchanges under the original deadline. A step
  takes at most three. A failed second idle read at +7 retains the
  previous read completion. No general write or mask grant.
- [FieldAccess](../../src/FieldAccess.cpp) supplies the [passive
  masks](../reference/register-catalog.md#passive-reads). A manager
  snapshot reads two words and two bytes through +5. Enable and Repeat
  Request remain unknown. Only the named +6 read acknowledges. The
  caller chooses a +7 action, including the acknowledged repeat level.
  The write preserves the other defined bit and sends zeros for bits 7 through 2.
- [Controller.h](../../include/LAN925x/Controller.h) binds a caller-checked
  single image to this controller, generation, manager, PDI direction,
  mode, span and mapping epoch. Revocation invalidates all copies on
  this binding. Startup also revokes them. The caller reports remaps,
  AL transitions, activation changes and resets. The driver cannot
  detect an unreported remap. A span grants no FIFO access.
  Rebuild consumers for the controller layout and new operation values.

### Source and rights review

Verified all 32 cached PDFs offline and checked these [Microchip
editions](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pin mux and PDI | 12-16, 242 | 13-14, 311 | 13-15, 332 |
| CSR figures and alignment note 4 | 12-10/11 pp. 209-210, 218 | 11-12/13 pp. 277-278, 288 | 11-12/13 pp. 298-299, 309 |
| Counts and AL Event bit 4 | 228, 252 | 298, 324 | 319, 346 |
| FMMUs | 268-271 | 339-342 | 361-364 |
| Managers, control notes and activation | 272-276 notes 35-37 | 343-347 notes 39-41 | 365-369 notes 39-41 |
| Physical RAM | 294 | 365 | 387 |

Tables 12-16/17 end at FMMU2 and SM3 on 52. On 53/54 the headings
still say [2:0] and [3:0]. Counts, descriptive text and tables 11-19
and 11-20 agree on eight of each, ending at bases `0670` and `0838`.
Startup checks the counts. Physical bounds use 4 KiB or 8 KiB per
the counts and RAM headers. The newer RAM field text still says
4 KiB. Preserve [D12](../decisions.md) for compatibility transfers.

All FMMU fields are PDI read-only. Logical length counts bytes.
The diagnostic range is independent of activation and ECAT direction.
The [test table](../../tests/test_mappings.cpp) and a separate bit
enumeration agree on these inclusive absolute bit numbers.

| Logical byte, length, start and stop bits | Logical bits | Physical byte and bit | Physical bits |
| --- | --- | --- | --- |
| FFFFFFFF, 1, 7 to 7 | 34359738367 | 1FFF or 2FFF, 7 | 65535 or 98303 |
| 100, 2, 7 to 0 | 2055-2056 | 805, 3 | 16427-16428 |
| 80000000, 3, 5 to 1 | 17179869189-17179869201 | 1000, 7 | 32775-32787 |
| 2, 1, 2 to 5, disabled | 18-21 | 0, 0 | 0-3 |

A reversed single-byte interval, empty entry, logical wrap or physical
spill yields no range. Byte addresses in the table are hexadecimal.
An in-range register address says nothing about network write rights.
Only the network configures FMMUs or manager start, length, control
and activation. Changing start, length or control requires the network
to disable that manager. PDI deactivation is a separate request.

### Independent review and correction

Two fresh parallel read-only reviews checked primary source rights and
independent vectors. Both identified a revocation during the generation
observation. Reproduced both failures on all three parts. The old check
returned true for an expired token and binding could attach a stale
span to the next epoch. Both operations now require the epoch to stay
unchanged across the callback. Regression tests pass without CS.

### Phase b checks

- Registered `mappings` in CTest, extended `field_access` and `csr_write`,
  and updated the [inventory](../reference/chip-inventory.json).
  Checked boundary indices, exact MOSI, CS, RX, counts, effects,
  both APIs at 20, 40 and 80 MHz, all defined +7 combinations,
  silent refusals, reentry, abandonment, stopped time, two controllers,
  generation changes and a remap changed back without reset.
- Two changes between fields leave both managers pending. Consuming one
  preserves bit 4 for the other. Another activation between completion
  and a lost DATA reply survives. At one poll the +6 launch is exchange
  2 and the +7 write launch is exchange 7. Seven injected faults at
  every exchange cover 1,260 cases. No automatic replay.
  Keep `activationRead` and `pdiWrite` with the [recovery
  flags](../architecture.md#recovery). Restore the bus first on
  `busNotReleased`, resolve `csrCommandOutstanding`, and verify a
  possible +7 commit after startup. DATA staging alone cannot write
  +7. Reconcile a lost activation with the stack. Native and cleanup
  errors remain distinct. No retained transfer, FIFO or buffer obligations.
- GCC 15.1 strict C++17 Debug with workflow warnings, trapping UBSan,
  libstdc++ assertions, no RTTI or exceptions passed isolated headers
  and all 18 suites with features OFF and ON. Inventory checks passed
  309 rows, 132 selectors and 11 rejected mutations.
- Verified 42 files in each corrected extraction, comparing the
  serialized component manifest as YAML. PlatformIO 6.2.0 and 6.1.19
  passed native clients with separate cached SCons. Used the writable
  managed core after the home core could not create its platform lock.
  The offline upgrade check was unavailable. Both CMake modes passed.
- Per extraction an optimized NDEBUG UBSan harness ran `mappings`,
  24,576 independently enumerated bit ranges, 480 ambiguous command
  prefixes across both APIs and five clocks, and 24 success or
  exhaustion cases at 65,535 polls. Maximum successful exchanges were
  65,538 for activation, 131,076 for PDI control, 262,152 for a manager
  and 524,304 for an FMMU. Work space measured 800 bytes on Windows x86-64.
- ESP-IDF 6.1.1 at `051e4c4e` with Xtensa GCC 15.2 built the ESP32-S3
  consumer, offline and declared compile-only configurations. Checked
  all twelve packaged source paths and objects and each application
  ELF and binary. Wrapper activation lacked esp-clangd. Used the pinned
  SDK environment helper, Python and process-local paths with caching off.

The offline link check passed 1,826 links. Whitespace passed and
eligibility still selects 16 with 15 complete.

### Phase c review and test corrections

Phase c began at `010da5a92fb39d22e72a2acdf7e6d038337eda7a`,
with main equal to origin/main.
The phase b native receipt covers the edits on `0e97910f`. Both inventory
checks, whitespace, the build, all 18 suites, eligibility and both
repository checks passed. The receipt records a modified source tree.

Two fresh parallel reviews covered source rights and independent vectors.
Rechecked the full phase b diff against the contracts and the cached PDFs
above. Verified all 32 files. On each part Features bit 0 at `0008`
is zero for bit-oriented FMMUs (pp. 230, 300 and 321 respectively).
The base tables and resource counts resolve the heading conflict as
described above. A separate enumeration by byte and bit matched the
four inclusive intervals. The vector review also confirmed all six
refusals to publish a range on each part.

The vector review found that paired flags always had equal levels in
the decoding checks. Extended [mappings](../../tests/test_mappings.cpp)
on all three parts. No driver, model or package input changed.

- `managerFlags` separates Enable from Repeat Request and sets individual
  control and status bits. In temporary builds, swapping the two activation
  flags, PDI and ECAT interrupts, read and write interrupts or the two
  open flags passed the original suite. The revised suite rejected each
  of the four swaps independently.
- `publication` changes the generation or reaches the deadline after
  the last timely exchange on each operation. In 24 cases no snapshot
  escaped and no command was replayed. A completed +6 acknowledgement
  survives loss of the result. An unconfirmed +7 write retains both
  `csrCommandOutstanding` and `writePossiblyCommitted`.

### Phase c checks

- Both strict C++17 Debug configurations with trapping UBSan and
  libstdc++ assertions passed all 18 suites. Inventory verification
  passed 309 rows, 132 selectors and 11 rejection cases.
- All 42 inputs in each phase b extraction still matched the checkout,
  comparing the component manifest as YAML. Reran both PlatformIO
  native clients and both CMake consumer modes successfully. Rebuilt
  the optimized NDEBUG UBSan harness against each extraction. Each
  passed the expanded suite, 24,576 ranges, 480 launch prefixes and
  24 poll bounds. Checked the twelve source paths and application ELF
  and binary in each existing ESP32-S3 build. No target rebuild for
  these host test changes.

### Phase d acceptance

The wrapper's native receipt on `010da5a9` covered the phase c changes
and passed both inventory checks. Clean acceptance passed on the exact
revision above, with main equal to origin/main. The wrapper verified
whitespace, strict C++17 Release configuration and build, all 18 tests,
eligibility, reports and both repository checks. The LAN9253 budget
example reported 592 B and 640 B used with four managers in each case.

Two fresh parallel reviews found no blocker. Rechecked the primary
source tables, AL Event ownership and LAN9253 pp. 343–347. Verified
all 32 cached PDFs. Independent calculations matched all ten FMMU
rows per part, including the six entries with no valid range.

- Both UBSan configurations passed all 18 suites. A temporary test
  exercised every nonempty subset of changed managers in ascending
  and descending read order at 80 and 20 MHz respectively. Each build
  passed 1,050 cases with 8,280 activation captures. Passive reads
  and +7 updates preserved every pending cause. Only the last changed
  manager's +6 read cleared bit 4. Other AL events survived.
- All 42 inputs matched in each extraction, comparing the component
  manifest as YAML. Both PlatformIO clients and both CMake modes passed.
  Rebuilt the optimized NDEBUG UBSan tests against each extraction.
  Each passed the mapping suite, 24,576 ranges, 480 launch prefixes,
  24 poll bounds and 1,536 additional status cases. All 256 byte
  values in both modes on each part confirmed mailbox-full decoding
  and absence of a last buffer for the unwritten state.

Closure changes only the ledger, index and this report. Eligibility
selected [prompt 17](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/17_image-window.md) with 16 complete.
Hosted GCC, Clang, sanitizer, package and target jobs remain deferred.
No local Clang or ASan run, hardware, timing, master interoperability
or conformance evidence. Peer measurements remain with
[prompt 69](../prompts/94_case-69-manager-capture.md).
