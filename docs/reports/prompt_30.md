# Prompt 30 — Observe PHY identity, link and error evidence

Status: COMPLETE
Revision: 27e05edb773655e54899acfb84dd624e09ec61d5
Output: phy-observations
Checks: PASS

## Evidence

### Phase b delivery

Phase b started on clean main at `51c7f6ea43e4b4a5d7f4a08bfefdff0bd6714a20`,
matching origin/main. Eligibility selected [30](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/30_phy-status.md)
with 29 complete. Checked the [MII producer](prompt_29.md), startup
mode and descriptor checks, register ownership, grouped CSR transfers,
tests and package inputs. The following focused checks cover the
working changes on that base for LAN9252, LAN9253 and LAN9254 with
synthetic revisions, external configuration EEPROM and four-wire
Microchip SPI 0x80.

- Extended [ChipModel](../../tests/support/ChipModel.h) first with
  saturating counters, wrapping symbols, core link sampling, bank
  clears and alternate interrupt conditions. The [raw model tests](../../tests/test_chip_model.cpp)
  demonstrate that even a nonzero write to one status byte can clear
  both latches on both ports.
- [Controller::PhyPorts](../../src/PhyPorts.cpp) reads the descriptor,
  processing count once and three counter fields per present port.
  It brackets optional scan bytes with 0510 bit 2 checks. This path
  writes host CSR CMD and can reload the PDI watchdog. No ESC field
  writes, PHY accesses or MI claim occur. A failed operation withholds
  the snapshot. See [the public API](../architecture.md#phy-observations).
- [Controller::Mii](../../src/Mii.cpp) names the consuming reads and
  mask update and admits integrated register 27 for XPOL. Pair successful
  reads from the same PHY and generation in `PhyIdentity` or
  `PhyLinkEvidence`. `phyMode` separates negotiation completion from
  configured speed and duplex. At 100 Mb/s neither polarity nor resolved
  MDI crossover is available. Register 26 wraps at the 16-bit boundary
  despite prose naming 65,536 as a maximum. Reads leave it intact.
- Updated the [inventory](../reference/chip-inventory.json), including
  read evidence on shared counter and polarity rows. Preserved owners
  33 and 46. Updated the catalog, support and verification notes,
  recovery table, README, change log, source list, CMake and both
  package manifests.

### Primary evidence and limits

Verified all 32 cached PDFs offline and checked these [Microchip
editions](../reference/README.md). Page numbers include continuation
pages and notes.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Pin mux, link detection and chip mode | 12–16, 203–205, 296 table 14-1 | 13–14, 270–272, 368 table 13-1 | 13–15, 291–293, 390 table 13-1 |
| CSR alignment note 4 and port descriptor | 218, 229 | 288, 299 | 309, 320 |
| RX, forwarded, processing and lost link | 254–255, 257 | 325–326, 328 | 347–348, 350 |
| MI status, ownership and port bank | 264–268 notes 26–28, 33–34 | 335–339 notes 30–32, 37–38 | 357–361 notes 30–32, 37–38 |
| Primary and alternate interrupt tables, PHY reset | 129–130 tables 11-2/3, 135 | 188–189 tables 10-2/3, 194 | 209–210 tables 10-2/3, 215 |
| Basic status, IDs and partner pages | 147–149, 152–154, 156 | 209–211, 214–216, 218 | 230–232, 235–237, 239 |
| ALTINT, symbol errors, XPOL, sources, mask and mode | 161, 166–167, 170–174 | 223, 227–228, 230–234 | 244, 248–249, 251–255 |

All three manuals conflict with an unconditional per-port clear.
Writing any member can clear bits 3 and 5 across the bank. Bit 5
describes a configuration update despite its counter heading. Under
verified idle PDI ownership, `startClearPortErrors` reads every present
port and writes one zero byte only when the target alone has latches.
It refuses peer evidence or an empty clear and releases the claim.
`startClearPortBank` explicitly acknowledges a nonempty bank through
0518. Both retain `beforeClear`. Neither changes 0512–0515 or launches
a PHY command. A peer event arriving after the guard can be lost.
The tests reproduce that race. Quiesce sources before clearing.

A PHY read still changes MI claim and staging. In primary mode, 1
can release link-down and remote-fault interrupts, 6 can release
negotiation events and 29 clears flags. ESC polling can consume
latched evidence before the host. A clean sample cannot rule out a
drop. The interrupt tables and masks define bit 9 even where a
reserved range overlaps. The functional alternate-mode write to 29
conflicts with its RO table. [PhyAlternate.cpp](../../src/PhyAlternate.cpp)
is guarded by `LAN925X_ENABLE_PHY_ALTINT`, off by default. It preserves
EDPWRDOWN when selecting ALTINT. A recheck reads 17, requires ALTINT,
then selects and verifies 29 for a single write without first reading 29.
The caller removes sources first. No general write access was added.

### Phase b independent reviews and corrections

Two fresh parallel read-only reviews covered source rights and
independent vectors. Rechecked the findings against the diff and PDFs.

- The rights review identified all-ones data authorizing a mode change
  or recheck and the lack of a way to acknowledge multiple latched
  ports. Added the explicit bank operation. At minimum poll limits
  the DATA sample is exchange 108. An initial injection at 104 hit
  the preceding control sample. Repeating at 108 against the earlier
  extraction produced nine unintended writes across mode, recheck
  and interrupt mask on the three parts. The corrected build produced
  zero, returned `FloatingBus` and restored staging and ownership.
  A valid symbol count of FFFF remains observable.
- The vector review found a changed live descriptor could hide port 2
  on a two-port binding. Reproduced that loss, then added the descriptor
  check before claiming. Also reproduced stale register 17 and 27
  values after reset. The [MII regression](../../tests/test_mii.cpp)
  now verifies copper defaults, unchanged peers and external independence
  across both three-port routes and five reset scopes.

### Focused checks on the corrected changes

- [phy_observations](../../tests/test_phy.cpp) and the [shared test
  fixture](../../tests/support/MiiRig.h) check exact MOSI, CS, RX,
  watchdog reload, independent controllers, every valid mode, missing
  ports, first and current link evidence, contention and delayed effects.
  With P ports, C CSR polls and M MI polls, multiply each field bound
  by `3 + C`. The snapshot takes at most `4 + 4*P` fields and either
  clear `17 + P`. Reads take `39 + M`, mask and mode updates
  `50 + 2*M` and recheck `51 + 2*M`. For P = 3, C = 1 and M = 2,
  clear launches at exchange 59 of 80 and recheck WRITE at 155 of 220.
  Seven fault types at each exchange on the snapshot and both clears
  cover 4,704 cases. Enabling ALTINT adds 9,156 mode and recheck cases.
- Checked all open flags against [recovery](../architecture.md#recovery).
  A lost clear launch can leave `writePossiblyCommitted`,
  `csrCommandOutstanding` and `miiClaimUnresolved` together.
  A PHY command can also leave `miiCommandOutstanding`. Resolve
  `busNotReleased` first, then CSR, MI and any uncertain chip effects.
  Never replay a consuming read, clear or write. Reset externally if
  unresolved and revalidate startup. No retained transfer, buffer,
  FIFO or EEPROM obligations arise.
- Fixed a strict size conversion and package list ordering. Initial
  PowerShell arguments passed literal variable names to CMake. Quoted
  them, checked the caches and build definitions, then passed all 32
  CTest suites and isolated headers in strict GCC 15.1 C++17 Debug
  with trapping UBSan, libstdc++ assertions, no RTTI or exceptions,
  features OFF and ON. Another 180 exact deadline cases covered
  snapshots and clears at 20, 30, 30.000001, 40 and 80 MHz.
  Inventory self-test passed 309 rows, 132 selectors and 11 rejections.
- Verified 57 files in each PlatformIO 6.2.0 and 6.1.19 extraction and
  the ESP-IDF component. Both native clients and both extracted CMake
  consumer modes passed. Six optimized NDEBUG UBSan runs of the PHY
  suite passed across these packages with ALTINT disabled and enabled.
- ESP-IDF 6.1.1 at `051e4c4e` matched the workflow pin. The wrapper
  could not activate esp-clangd. Used the side-by-side environment
  helper, SDK Python, process-local version and tool paths and Xtensa
  GCC 15.2. Verified ESP32-S3 consumer, offline bring-up and compile-only
  declared builds, including board selection, 26 component objects,
  ELF and binary per build.

### Phase c independent review and corrections

Phase c started on clean main at `34477a5f441a601d653cfb22b4e1a6b33dc06816`,
matching origin/main. Reviewed the full change since the phase b base. The
wrapper's native receipt covers the phase b working changes on that
base. It passed both inventory checks, whitespace, strict Release
configure and build, all 32 suites, eligibility, reports, repository
integrity and 13 repository tests. It predates the following corrections.

Two fresh parallel read-only reviews covered source rights and
independent vectors. Verified the 32 cached PDFs offline and checked
the findings against the three editions above, the MII producer and
the differential tests. Rechecked the port routes, CSR alignment,
counter bytes, polling, claim and release. A passive snapshot writes
only host CSR commands and can reload the watchdog. A consuming read
can lose evidence even if the MII claim and staging are later restored.
The single-port guard and bank-wide race described above still apply.

- The vector review found that an independent pending mask could
  contradict register 1. In alternate mode with 1 = 7809h, a 0030h
  recheck of 0230h leaves 0210h. Remote fault can clear while link
  down remains asserted. The [model](../../tests/support/ChipModel.h)
  now derives all nine conditions from the live link, wake input and
  PHY fields (tables 11-3 and 10-3). Tests separate live recovery
  from consumption of a latched drop. An initial nine-source test
  reused an uncertain controller after a deliberate mode mismatch.
  It now asserts that state and revalidates startup before reuse.
- The acquisition notes on pp. 130/189/210 allow INT7 alongside
  ENERGYON at power-up. Model construction now exercises that case
  separately from later resets. Documented note 3's mask action
  during service. The model does not time the delayed reassertion.
- The rights review found writable integrated identifiers assigned to
  this prompt (pp. 148–149/210–211/231–232). Under [D19](../decisions.md)
  added [startWriteIdentity](../../src/PhyIdentity.cpp) behind
  `LAN925X_ENABLE_PHY_ID_WRITE`, off by default. The shared claim
  sequence verifies the selected PHY and register, stages one whole
  word and launches WRITE once. No PHY read or merge occurs. General
  writes to 2 and 3 remain refused. No external ID or PHY address
  write is allowed. Updated the public headers, source and export
  lists, inventory, API and change log. The model uses revision zero
  for reset defaults and checks both routes and five reset scopes.

### Phase c checks on the corrected tree

- [PHY tests](../../tests/test_phy.cpp) check both words, PHY A and B,
  exact frames, readback, preserved peers and staging, assignment
  denial, selector mismatch and silent refusals. Allow
  `(42 + M) * (3 + C)` exchanges. WRITE launches at 111 of 176 with
  minimum limits. Seven faults per exchange across three parts add
  3,696 cases. A lost launch can leave CSR, MI command, claim and
  possible write obligations together. Follow the [MII recovery row](../architecture.md#recovery)
  after bus recovery. Verify both words, since a pair is not atomic.
  Never repeat a write to check delivery.
- All 32 strict GCC C++17 Debug CTest suites and isolated headers
  passed with trapping UBSan, libstdc++ assertions, no RTTI or
  exceptions, all features OFF and ON. Verified the build definitions.
  Repeated the 180 deadline cases and nine all-ones refusals. Another
  440 exact identity deadlines and 660 immediate, last-poll and
  over-limit completions passed at the same five rates across every
  valid mode. Inventory self-test passed 309 rows, 132 selectors and
  11 rejections.
- Verified 58 files in each fresh PlatformIO 6.2.0, 6.1.19 and
  ESP-IDF extraction. Both native clients and both CMake consumer
  modes passed. Eight optimized NDEBUG UBSan runs passed the PHY
  suite with both options off and on for each extraction and each
  option alone for the component.
- ESP-IDF 6.1.1 at `051e4c4e` matched the workflow pin. Activation
  again missed esp-clangd. Used the side-by-side helper, SDK Python
  and process-local paths. Verified ESP32-S3 consumer, offline and
  compile-only declared builds, board selection, 27 component
  objects, ELF and binary per build.

### Phase d acceptance review and test correction

The wrapper passed the phase c edit checks including both inventory
checks. It verified main equal to origin/main at
`4b43c301f189eb4c3f3e09bdb8ec1bb25fb117c9`.
Clean acceptance there passed whitespace, strict C++17 Release
configure and build, all 32 suites, the offline LAN9253 budget example
(592 B and 640 B used), eligibility, reports, repository integrity and
13 repository tests. That receipt predates the following test correction.

Two fresh parallel read-only reviews covered source rights and
independent vectors. The rights review confirmed the integrated ID
write scope, MI claim and bank guard, and the nine ALTINT conditions.
Rechecked the diff, strap routes, register effects, all 32 cached PDFs
and inventory self-test. The vector review found that the flap test
expected two negotiation signals to survive link loss. Verified the
release conditions in DS00001909A table 11-2 p. 129, DS00003421B
table 10-2 p. 188 and DS00003422B table 10-2 p. 209.

The revised [flap test](../../tests/test_phy.cpp) failed on all three
parts with the old model. [ChipModel](../../tests/support/ChipModel.h)
now releases primary signals 9, 2 and 1 on link loss while preserving
register 29 flags. Enabled link up follows rising LINKSTAT and link
down follows falling register 1 bit 2. In the corrected case the
primary signals go from 0206h after the first read to 0010h at the
drop, 0210h at recovery and 0200h after the next read. Register 29
retains 0236h. New negotiation events exercise register 6 separately.
The [MII tests](../../tests/test_mii.cpp) distinguish live up and down
when seeding signals. Added masked edges, repeated drops, alternate
mode and external PHY isolation checks.

Both strict Debug UBSan builds passed all 32 suites after the fix.
Rebuilt and passed eight optimized PHY runs across the same three
extractions and feature settings as phase c. Rebuilt the additional
checks for 180 snapshot and clear deadlines, nine all-ones refusals,
440 identity deadlines and 660 delayed operations. Another 108 cases
tested each alternate source active and inactive on both PHYs.
All 1,776 combinations of latch subsets and single-port or bank
requests passed across the valid modes.

Production and build inputs are unchanged. Reverified 58 files per
extraction, reran both native clients and both CMake consumer modes
and checked the pinned SDK, application inputs, board selection,
27 component objects, ELF and binary per existing ESP32-S3 build.

### Phase d final acceptance

The wrapper passed both inventory checks on the correction and
verified main equal to origin/main at the revision above. Clean
acceptance on that revision passed whitespace, strict C++17 Release
configure and build, all 32 suites, the offline LAN9253 budget example
(592 B and 640 B used), eligibility, reports, repository integrity
and 13 repository tests.

Two fresh parallel read-only reviews found no remaining software
blocker. Rechecked the corrected link sequence against the three
interrupt tables above, the port straps and the register effects.
Masked edges leave the flags alone. A second drop while register 1
bit 2 is still low adds no falling edge. The passive snapshot can
reload the PDI watchdog without claiming MI. Losing the register 29
reply at exchange 92 leaves both MI obligations open after a single
consuming read. The driver withholds the result and never replays it.

Verified the 32 cached PDFs and inventory self-test. Reran the chip
model, MII and PHY suites in both strict Debug UBSan builds and all
eight optimized PHY binaries from the correction. Rebuilt and passed
the additional deadline, delay, all-ones, alternate source and bank
cases listed above. Reverified 58 files per extraction and reran both
native clients and both CMake consumer modes. Checked the pinned SDK,
application inputs, board selection, 27 component objects, ELF and
binary for each existing ESP32-S3 build.

Closure changes only the ledger, index and this report.
[Bench 72](../prompts/94_case-72-services-capture.md) must
confirm actual routing, MI BUSY and ownership, competing scans,
clear scope, identifier retention and alternate acknowledgement.
[Bench 85](../prompts/94_case-85-board-options.md)
covers fitted media and reset wiring. Hosted CI deferred. No local
Clang or ASan run, hardware access, interoperability or conformance evidence.
