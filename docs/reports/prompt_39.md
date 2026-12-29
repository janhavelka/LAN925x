# Prompt 39 — Verify the complete standalone driver

Status: COMPLETE
Revision: 3224c641de9a54acd74e3599d0467ef3c6d16cd3
Output: standalone-evidence
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`c087ab019b40da9190a3b3dda8ff29264eee8c12`.
Eligibility selected [39](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/39_standalone-checks.md) with 38
complete. Checked the [portable client](prompt_35.md) and
[fixture runner](prompt_38.md) against their sources, model tests and
CMake registration. Results cover the working changes on this base.

[Contributor commands](../../CONTRIBUTING.md#standalone-acceptance) run
the [standalone check](../../scripts/check_standalone.py). It builds
the host suites, checks completed CTest results against the
[chip inventory](../reference/chip-inventory.json) and writes one
`coverage.csv` line per part and row. The [inventory check](../../scripts/check_inventory.py)
also rejects baseline operations, observations and refusals backed only
by metadata, offline startup, model or fixture tests. No driver, public
header, packaging, bus operation or fixture command changed.

### Inventory reconciliation

All 309 rows and 132 selectors checked. Counts include the phase c
correction for LAN9252. Count each existing variant once.
Include non-SPI options in the open column so mode filtering hides no
backlog. A named suite links the reviewed vectors to a passing run.
It cannot measure hardware or establish coverage of every bit pattern.

| Part | Operation | Observation | Refusal | Excluded | Peer | Board | Open | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| LAN9252 | 63 | 76 | 7 | 10 | 1 | 6 | 96 | 259 |
| LAN9253 | 66 | 78 | 7 | 8 | 1 | 5 | 137 | 302 |
| LAN9254 | 66 | 78 | 7 | 8 | 1 | 5 | 141 | 306 |

Filter the CSV by `open` and owner for exact addresses. Owners with
open rows are 42–44 (configuration, EEPROM maintenance, clock writes),
45–49 (extended PHY, maintenance, signal quality, power and wake),
50, 52 and 54 (direct SPI), 55 (multiple lanes), 57–59 (parallel),
61 (Beckhoff SPI) and 62–63 (emulation). Existing observations of
shared registers do not close these rows.

- Exclusions cover reserved banks, unimplemented port 3 and two reserved
  LAN9252 fields (ERR override and PDI error code). The peer owns FMMU
  mapping and must demonstrate handover in 69. Board evidence remains for straps and
  routing in 66/85, power and external reset in 73, LAN9252 fiber in
  72/85 and the dedicated JTAG setup in 85. Upper FIFO addressing
  remains unverified pending alias and boundary checks in 68.
- Linked ID_REV and BYTE_TEST to `spi_host_probe` and the six core
  identity and resource rows to `compatibility_startup`. For Port
  Descriptor and Features, `startup_recipe` rejects extra reads.
  Added `diagnostic_view` for the actual observations.
- Added [public write refusals](../../tests/test_stack_access.cpp)
  on each part for the four protection bytes, the first network reset
  key and the full digital output width (2/2/4 bytes). All returned
  InvalidRequest without progress, effects or CS. Passive reads stay
  with `field_access`. The seventh refusal, PHY address reassignment,
  has explicit silent rejection vectors in `mii_management`.
- In a disposable source copy the inventory passed before deletion.
  Removed the declaration and implementation of `readFreeRun` and the
  free-run registration and dispatch. The reduced timer object compiled.
  GNU nm found `readTimer` and no `readFreeRun`. With the original
  row untouched the checker failed on system 0x009C, missing fixture
  case free-run. All 17 inventory mutations were rejected separately.

Verified the 32 cached PDFs. Reviewed these printed pages in the
[pinned editions](../reference/README.md) for the rights and links.

| Subject | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Port Descriptor and Features | 229–230 | 299–300 | 320–321 |
| Protection and ECAT reset, PDI RO | 231–234 | 302–303 | 323–324 |
| Output data, PDI RO | 292 | 363 | 385 |
| FREE_RUN | 300 | 374 | 396 |
| ID_REV and BYTE_TEST | 302–303 | 376 | 398 |

### Public ownership review

Reviewed the ten public headers, implementation loops, storage and
[ownership contract](../architecture.md#what-belongs-in-this-repository).
No move or removal required.

| Suspect | Decision and reason |
| --- | --- |
| Profile, board and Product ID | Keep the caller's per-controller declaration, observed reset generation, readiness and recovery flags. Product ID identifies silicon. No product identity, settings database or automatic restore. |
| Blocking probe, startup, field, User RAM, AL, mapping and span wrappers | Keep synchronous checks while Pending under the original limits. Polls advance one operation. Recovery and a new attempt require caller action. |
| EventPass, timers, IRQ, watchdogs, clocks and diagnostics | Keep explicit observations, acknowledgements and bounded recheck. The caller schedules each pass and decides health, expiry and synchronization. |
| MappingToken, ImageWindow, BufferTransfer and SpanAccess | Keep generation, cursor, range, direction and effect checks. Mailbox interpretation, transition decisions and publication remain with the stack and application. |
| EEPROM, PHY, resets and pin controls | Keep explicit chip actions and hardware guards. Wiring, image content, disruption decisions and bus restoration belong to the owner. |
| Budget, FIFO planning, catalog and startup transcript | Keep pure calculations and declared-device checks. They select no product or timing policy. |
| Placement construction and callback ports | Keep fixed caller-owned workspaces with size and alignment checks. Construction binds a port without selecting a bus or starting work. |
| Console, model, cases and runner | Keep outside the package. Replay and fault scheduling belong to the checkout. |

### Focused results

- GCC 15.1 strict C++17 without RTTI or exceptions passed 43/43 in
  Release with all library options and CLI maintenance enabled. Debug
  trapping UBSan with libstdc++ assertions passed 43/43 with both off
  and 43/43 with both on. First off run overlapped other builds and
  timed out in fixture_runner, eeprom_read, mii_management,
  phy_observations and mappings. First on run timed out in
  phy_observations at 15.09 s. Logs contained no assertion or sanitizer
  diagnostic. Full reruns passed with unchanged limits in 44.71 and
  33.94 s respectively. The latter PHY suite took 7.04 s.
- The [portable tests](../../tests/test_portable.cpp) rotate all three
  pairs through lost reply, pre-CS refusal and failed release. An
  independent bus continued without replay. Both owners stopped on
  shared CS failure. Independent runs peaked at three exchanges and
  48 simulated µs per dispatch. [Console replay](../../tests/test_console.py)
  and [runner tests](../../tests/test_hil.py) used synthetic 1234h/5678h
  revisions, four-wire 0x80 mode 3, 40 MHz and external EEPROM.
- Verified fresh 62-file PlatformIO and ESP-IDF 6.1.1 extractions
  outside the checkout. Each compiled all ten headers alone and passed
  the CMake target and direct snapshot consumers. Ninja dependencies
  showed no checkout paths. Managed PlatformIO 6.2.0 native also ran
  the extracted 112-byte example. No missing header, source, migration
  note or unexplained linked subsystem found. The original positional
  caller and status values passed `probe_compatibility`.
- The [external client](../../tests/standalone_client.cpp) built and
  ran without the library, then linked each archive and rejected a
  missing port on all parts. On x86-64 the controller used 128 bytes
  and the largest default stepped workspace 1,680 bytes. The 256 and
  4,096 byte regression limits exclude payloads, result copies and
  call stack. No target RAM estimate.
- GNU nm found only `abort` external to the strict Release archives,
  no writable objects or allocator imports. GCC emitted variant helpers.
  The disabled executable had no LAN925x symbols. Both enabled clients
  linked startup without CLI, fixture or model symbols. The checkout CLI
  contained all three as expected. This evidence covers the specified
  exception-free builds. An older exception-enabled consumer archive
  also referenced the C++ exception runtime.
- Two parallel read-only reviews covered sources and rights and
  independent negative vectors. Verified the Features linkage finding
  above and reproduced the symbol gap by inspection. The archive check
  now rejects unexpected executable definitions as well as writable
  objects and unexpected imports. Reran it on all three archives.
  [Inventory regressions](../../tests/test_repository.py) passed,
  including missing results, skipped tests, heap, bus and example symbols.

### Phase c independent review

The wrapper verified main equal to origin/main at
`456cb2c8d0403eac641b6955c472e32ec691d100`. The edit receipt on
`c087ab0` covered the phase b changes. Both inventory checks, whitespace,
strict Release configure and build, 43 native suites, eligibility,
reports, repository integrity and 16 repository tests passed.

Reviewed the ten-file diff, producer contracts, package inputs and the
public API against the ownership table above. Two fresh parallel read-only
reviews covered sources and rights and independent test vectors. Rechecked
the 32 cached PDFs and the register pages above. The ownership decisions
stand. No public API, driver, command, package or migration change.

- Both reviews found that a passive read could still support a refusal
  after losing its write test. Reproduced seven reported refusals per
  part after removing the `stack_access` link at 0020h. The inventory
  now requires both `field_access` and `stack_access` on all six core
  refusals and `mii_management` on PHY address rewrite.
- The symbol audit accepted simulated weak and GNU unique objects.
  Both now require review because GNU nm alone cannot establish their
  mutability. A read-only symbol cannot satisfy the executable
  `Controller::readFreeRun` check. Both package modes now require
  dependencies on the extracted sources, public headers and consumer
  entry point. Tested substitutions from another installation and an
  extra checkout header.
- The CSV counted LAN9252 030Eh as an observation. All bits are reserved
  despite PDI read access in DS00001909A §12.14.39 p. 256. The
  [snapshot](../../src/Diagnostics.cpp) skips the byte. DS00003421B
  §11.16.40 pp. 327–328 and DS00003422B §11.16.40 pp. 349–350 define
  error fields for 0x80. The check now excludes wholly reserved fields
  per part while keeping later optional rows open. Added regressions
  for 030Eh, the part-specific LED override and an optional reserved row.

### Phase c checks

- Strict GCC 15.1 C++17 Release with all four options and console
  maintenance passed 43/43. Both existing trapping UBSan builds were
  current and passed 43/43 each, sequentially with unchanged limits.
  All three CSVs matched byte for byte across 867 variants, 374 open.
  Six focused repository tests passed, including 21 inventory mutations.
- Repeated the operation and case deletion in a fresh disposable copy.
  The original inventory passed. The reduced timer object compiled
  with `readTimer` and without `readFreeRun`. The unchanged 009Ch row
  rejected the missing `free-run` case. The real host runner simulated
  that case in one exchange per part. After startup, console replay of
  `pdi-error` skipped LAN9252 with zero calls and took 118 calls each on
  LAN9253 and LAN9254. All three two-controller failure cases passed.
- Fresh 62-file extractions from both packers passed the ten header
  checks, both consumer modes and the external clients. Confirmed
  the storage sizes above. All three Release archives imported only
  `abort`. Checked linked symbols again for the omitted client, both
  enabled clients and the checkout CLI. Matched all 62 managed native
  package inputs and reran its 112-byte example without rebuilding it.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. The edit receipt on `456cb2c` passed both inventory checks,
43 native suites and the repository checks. Clean acceptance on
`3224c64` passed whitespace, strict C++17 Release configure and build
with all options and maintenance off, 43/43 suites, the budget example,
eligibility, reports, repository integrity and 17 repository tests.
The two LAN9253 layouts used 592 and 640 bytes with four SyncManagers.

Reviewed all ten changed paths from `c087ab0` against the contributor
commands, workflow, package conventions and ownership rules. Verified
the 32 cached PDFs and rechecked the register pages cited above. Two
fresh parallel read-only reviews covered source rights and independent
test vectors. Neither found a blocker. Removing any one of the 13
required refusal links failed inventory validation.

- Reran all-feature Release and both trapping UBSan configurations
  sequentially. Each passed 43/43, including the three controller pairs
  in each failure scenario, six console tests and 18 runner tests.
  Reconciliation of all four runs produced identical CSVs for 867
  variants. The 374 optional entries remain open with the owners above.
- In a fresh disposable copy, removed `readTimer` and the `timer`
  registration and dispatch. The timer object compiled and retained
  `readFreeRun`. The unchanged inventory passed before deletion and
  failed afterwards at system 008Ch for the missing case. The intact
  host runner simulated `timer` in three exchanges on each part.
- Verified 62 files in each fresh PlatformIO and ESP-IDF 6.1.1 package.
  Both compiled ten headers individually and passed both consumer modes.
  All 205 dependencies per build came from the extraction or compiler,
  including all 48 package source and header inputs. The omitted and
  enabled clients passed with the symbol and storage results above.
  Both host and both package archives imported only `abort`. Matched
  all 62 managed native inputs and reran the existing 112-byte example.
  No missing file, migration note or unexplained linked subsystem.

Only the ledger, index and this report changed at closure. Hosted CI
deferred. Clang, ASan and target rebuilds were outside this host run.
No port access, hardware, interoperability or conformance evidence.
