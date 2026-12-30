# Prompt 29 — Serialize management access to the PHYs

Status: COMPLETE
Revision: 29e39b718d4d9eb28ec35198a95a18908e100206
Output: mii-management
Checks: PASS

## Evidence

### Phase b delivery

Phase b started on clean main at `63895b7f5be00489828d167d7829129fefe1c5dc`,
matching origin/main.
Eligibility selected [29](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/29_mii-management.md) with 28
complete. Checked the [prompt 13 producer](prompt_13.md), startup
recipe, field ownership, grouped CSR transfers, model, tests and
package inputs. Checks below cover working changes on this base for
all three parts with synthetic revisions, four-wire Microchip SPI
0x80 and an external configuration EEPROM.

- Extended [ChipModel](../../tests/support/ChipModel.h) first. It
  latches target and data on acceptance, can finish after a lost reply,
  and models independent external presence, delayed completion, errors
  and ignored writes. [Port tests](../../tests/test_chip_model.cpp)
  exercise width, reserved bits, ownership and busy exclusions.
- [Controller::Mii](../../src/Mii.cpp) holds one grouped CSR session
  across ordinary reads, explicit consuming reads and masked updates.
  [MiiResult](../../include/LAN925x/Controller.h) retains separate
  CSR and management progress. Adding an external address to the
  startup recipe exceeded existing session storage in the first
  compile. The declaration now belongs to the MII workspace. The
  existing startup declaration and session storage limits are unchanged.
- Added the source to CMake and both package manifests. Updated the
  [inventory](../reference/chip-inventory.json), [API](../architecture.md#mii-management),
  [recovery table](../architecture.md#recovery), [register notes](../reference/register-catalog.md#which-index-to-use),
  hardware, device support, verification, README and change log.
  LAN9252 fiber selection requires board straps and signal wiring.
  Verify the fitted inputs and disabled MI link detection on bench 72.

### Primary evidence

Verified all 32 cached PDFs offline and checked these
[Microchip editions](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI and management pins, PDI | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| Product ID and chip mode | 292 note 40, 296 table 14-1 | 363 note 44, 368 table 13-1 | 385 note 44, 390 table 13-1 |
| PHY addresses, routing, MI link detection | 120, 202–205 | 179, 270–272 | 200, 291–293 |
| Basic status, advertisement and expansion | 147, 150–151, 154 | 209, 212–213, 216 | 230, 233–234, 237 |
| Special modes, interrupt sources and masks | 162, 170–173 | 224, 230–233 | 245, 251–254 |
| CSR flows, alignment note 4 | 209–210 figs. 12-10/11, 218 | 277–278 figs. 11-12/13, 288 | 298–299 figs. 11-12/13, 309 |
| MI control, selectors, data and claims | 264–267 §§12.14.52–57 | 335–338 §§11.16.53–58 | 357–360 §§11.16.53–58 |

Startup matches 0E04 bits 1–0 to the immutable mode. PHY B uses 1.
In 00 and 10, A uses 0. Mode 01 has the same routing on 53/54 and
is reserved on 52. Mode 11 moves A to 2. Require an explicit external
100BASE-TX declaration at 2 in 10 or 0 in 11. Never scan. Leave
register 18 untouched on writes, including PHYADD bits 4–0.

Check idle 0510, ECAT 0516 and PDI 0517. Write only bit 0 of 0517
with ECAT and force clear (notes 33/37). Confirm ownership and
write enable before saving 0512–0515, selecting and checking both
five-bit addresses. Write 0100 to 0510 and require matching busy
then clean idle (notes 26/30). Check ownership before taking DATA.
For updates, merge allowed bits, verify DATA and selectors and launch
0200 once. Restore and verify saved staging only under confirmed
ownership and idle. Release 0517 and check readback before publishing.
The master must keep assignment stable between samples.

The 53/54 address table omits bit 7. Write all upper bits zero.
Require write enable while claimed despite the clearing notes 28/32.
Immediate idle can hide a missed launch. Refuse success and retain
possible effects even if cleanup succeeds. Confirm actual BUSY visibility,
write enable and connector routing on [bench 72](../prompts/94_case-72-services-capture.md).
No external part or revision has been qualified. Its register 4 layout
and writable pause bits need separate confirmation by the caller.

### Phase b independent reviews

Two fresh parallel read-only reviews covered source rights and
independent vectors. Rechecked findings against the pages and code.

- Corrected the model's basic status read to clear transient jabber
  and remote fault while tracking current link independently of the
  latch. Added repeated reads for persistent down and recovered link.
  Reject external advertisement bit 9 as well as bits 14 and 12 and
  an invalid selector. Require explicit layout support and inactive
  MI link detection. Integrated writes select only register 30 bits 9–1.
- Added a consuming register 29 transcript and full failure sweep.
  With M management polls and C CSR polls, a read takes at most
  `(39 + M)(3 + C)` exchanges and an update `(50 + 2M)(3 + C)`.
  For C = 1 and M = 2 the claim, READ and WRITE launch at exchanges
  15, 83 and 151. After exchange 152, twelve reads and four writes
  remain. At 40 MHz, 99 µs on 52 or 108 µs on 53/54 stops before
  another CS. One more tick permits completion with a frozen clock.
- A lost WRITE launch can leave `writePossiblyCommitted`,
  `csrCommandOutstanding`, `miiCommandOutstanding` and
  `miiClaimUnresolved` together. Restore bus ownership first on
  `busNotReleased`. Resolve CSR then MI with the master, inspect
  possible writes and lost events and never replay. Reset externally
  and revalidate startup if unresolved. No retained transfer, FIFO or
  buffer obligations arise.

### Phase b checks

- [mii_management](../../tests/test_mii.cpp) checks exact MOSI, CS,
  RX and effects at 20, 40 and 80 MHz, all routes, declaration refusals,
  command conflicts, delayed and stuck operations, lost ownership,
  errors, restoration, release, reset, abandonment and two controllers.
  Seven fault types at every exchange cover 11,424 cases. The initial
  swapped-strap test encountered generation invalidation before startup
  could read Product ID. Added the owner's external reset notification.
  The same descriptor now yields a strap mismatch and silent MII refusal.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 31 CTest suites
  with features OFF and ON. Verified the feature settings. Inventory
  self-test passed 309 rows, 132 selectors and 11 rejection cases.
- Verified 55 files per PlatformIO 6.2.0 and 6.1.19 extraction and
  ESP-IDF component. Both native 1.2.1 clients and both extracted
  CMake consumer modes passed.
- Six optimized NDEBUG UBSan runs across those extractions and both
  feature settings each passed the registered MII suite and additional
  model tests. Six cases reached 65,535 WRITE polls with completion
  or exhaustion. Across all parts at 20, 30, 30.000001, 40 and 80 MHz,
  960 unknown-progress prefixes covered claim, READ, WRITE and release
  with and without CS failure. Only seven bytes launched. Another 840
  refusals throughout cleanup retained the WRITE error and possible effect.
- ESP-IDF 6.1.1 at `051e4c4e` matched the workflow pin. Activation
  could not locate esp-clangd. Used the side-by-side environment helper,
  process-local paths, SDK Python and Xtensa GCC 15.2. Packaged consumer,
  offline bring-up and compile-only declared ESP32-S3 builds passed.
  Verified all 24 component objects, ELF and binary in each build.

### Phase c independent review and corrections

Phase c started on main at `726e74329f514d8363bd0c9f962fcdb4a22e7b93`,
matching origin/main.
Its phase b working-tree receipt passed both inventory checks, whitespace,
strict C++17 Release configure and build, all 31 suites, eligibility,
reports, repository integrity and 13 repository tests. That receipt
predates these corrections.

Two fresh parallel read-only reviews covered source rights and independent
vectors. Reviewed the full change from the phase b base against prompt 29
and the [checked CSR contract](prompt_13.md). Verified all 32 cached PDFs
offline. Rechecked the pin mux, mode tables and Product ID notes, CSR
alignment and MII tables above. The startup masks at 0E04 are 07 on 52
and EB on 53/54. Both include the two route bits. The claim sequence
leaves 0516 untouched and checks 0517 before staging, command launch,
restoration and release. Independent counts agreed with the exchange
limits, launch indices and post-WRITE timing above.

- The rights review found that the external declaration excluded
  LAN9252 fiber. DS00001909A p. 203 fig. 12-5 and p. 205 §12.9.6 describe
  external MII wiring and 100BASE-FX. Appended `ExternalPhy::medium`
  with copper as the default. [Mii.cpp](../../src/Mii.cpp) now permits
  reads of compatible external fiber registers 0–3 on 52 only. Register 1
  still requires explicit consumption. Reject negotiation and write
  requests and require MI link detection off before claiming. Confirm
  the actual part, reset logic and medium on [bench 85](../prompts/94_case-85-board-options.md).
  Pause advertisement remains specific to declared copper layouts.
  EtherCAT does not use pause flow control (53 p. 213, 54 p. 234, note 7).
- The vector review found that the model retained programmed interrupt
  masks across chip and individual PHY reset. Reproduced the failure
  before correcting the model. The new tests exercise five reset scopes
  in modes 10 and 11 on all parts. A chip reset clears both integrated
  masks. A selected PHY reset clears only its mask. Core and digital
  reset preserve both. The model leaves external reset to the fixture.
  See table 6-1, RESET_CTL and PHY reset sections on 52 pp. 38, 42,
  135, 53 pp. 46, 50, 194 and 54 pp. 46, 50, 215.
- Both reviews identified interrupt effects needing clarification.
  The model separates asserted primary interrupt signals from register
  29 flags. Reads of 1 and 6 can deassert different signals. The
  [catalog](../reference/register-catalog.md#side-effects-to-account-for)
  records the ALTINT conflict. The model preserves the flags on an
  alternate-mode read. No alternate acknowledgement write is issued.
  See 52 pp. 129–130, 161, 170, 53 pp. 188–189, 223, 230 and 54
  pp. 209–210, 244, 251. Physical acknowledgement remains unverified.

### Phase c checks

- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no exceptions or RTTI passed isolated headers and all 31 suites with
  features OFF and ON. Verified the compiled settings. The inventory
  checker rejected three extra page entries against its fixed citation
  count. Kept the supplemental references in the affected reasons and
  hardware notes. All 309 rows, 132 selectors and 11 rejection cases passed.
- Repacked with PlatformIO 6.2.0 and 6.1.19 and ESP-IDF after updating
  the change log. Verified all 55 inputs per extraction, comparing the
  component manifest as YAML. Both native 1.2.1 consumers and both
  CMake modes passed.
  Each of six optimized NDEBUG UBSan runs across those extractions and
  both feature settings passed the MII suite, six maximum-poll cases,
  960 uncertain launch prefixes and 840 cleanup failures from phase b.
  Each also checked 1,440 individual mask bits and 1,640 lost replies
  across both fiber routes and five clock rates. A lost reply at or
  after launch 83 could consume status. No failed read published data
  or replayed a command.
- ESP-IDF activation could not locate esp-clangd. Used the side-by-side
  helper with process-local paths, SDK Python and Xtensa GCC 15.2.
  Git rejected SDK ownership under the sandbox account. Verified the
  detached SDK HEAD directly against the workflow pin for 6.1.1.
  Packaged consumer, offline bring-up and declared compile-only ESP32-S3
  builds passed. Checked app inputs, target and board selection, 24
  component objects, ELF and binary for each.

### Phase d review and test correction

The wrapper passed both inventory checks on the phase c changes and
verified clean main equal to origin/main at
`c99ab0397c0ad76b32e6d038f2cdf6b05c1faaf3`. The
acceptance receipt for that revision passed whitespace, strict C++17
Release configure and build, all 31 suites, the LAN9253 budget example
(592 B and 640 B used), eligibility, reports, repository integrity and
13 repository tests. This receipt predates the following test correction.

Two fresh parallel read-only reviews checked rights and independent
vectors. Verified all 32 cached PDFs offline and compared the sampled
routes, claim and command order with the management tables above.
Neither review found a production defect. At one CSR poll and two MI
polls, release launches at exchange 159 of 164 for reads and 211 of
216 for masked writes. The inventory self-test passed all 309 rows,
132 selectors and 11 rejection cases.

The vector review found that resetting a PHY in the model retained
latched status in registers 1 and 6. The new [MII regression](../../tests/test_mii.cpp)
reproduced stale link and fault indications, partner information and
symbol counts. [ChipModel](../../tests/support/ChipModel.h) now initializes
the status words at construction and resets the affected integrated
PHYs on chip or selected PHY reset. It clears negotiation completion
without inferring a speed. Core and digital resets preserve PHY state.
The external PHY remains independent.

| Reset evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Basic status, partner pages and expansion | 146–147, 152–154, 156 | 208–209, 214–216, 218 | 229–230, 235–237, 239 |
| Symbol errors and negotiation completion | 166, 174 | 227, 234 | 248, 255 |

Across all three parts, both three-port routes and five reset scopes,
the regression consumes status twice per PHY after restoring access.
With a live link, the reset PHY returns `7809` then `780D`. Its expansion
word stays at `0064`. Other PHYs retain their seeded evidence through
the reset and release their latches on consumption.

- Rebuilt both strict Debug UBSan configurations after the correction.
  All 31 suites passed with features OFF and ON.
- Rechecked 55 inputs per phase c extraction, comparing the component
  manifest as YAML. Both PlatformIO native clients and both CMake modes
  passed again. Verified the pinned SDK, app inputs, target and board
  selection, 24 component objects, ELF and binary per ESP32-S3 build.
  Production and package inputs are unchanged.
- Rebuilt the six optimized UBSan runs against those extractions. Each
  passed the corrected MII suite and phase c vectors. At 65,535 MI polls,
  the last admitted CSR limits were 7,274 for reads and 3,636 for updates.
  In 120 boundary cases, each limit succeeded and the next value failed
  before any observation or CS. Another 240 external WRITE faults per run paired
  six and seven clocked launch bytes with loss at launch or the following
  poll, with and without CS release failure. Exactly 120 writes committed.
  Both outcomes retained the possible effect and neither triggered replay.

### Phase d follow-up on PHY addresses and link transitions

The wrapper passed both inventory checks on the reset correction and
verified clean main equal to origin/main at
`61716c1ad6aab30abc628ee549b53f94c65988c2`. Clean
acceptance passed whitespace, strict C++17 Release configure and build,
all 31 suites, the LAN9253 budget example (592 B and 640 B used),
eligibility, reports, repository integrity and 13 repository tests.
That receipt predates the following simulator corrections.

Two fresh parallel read-only reviews confirmed the production routing
and command sequence. Verified all 32 cached PDFs offline and checked
the Product ID, PHY addressing and 0510–0517 tables above for all parts.
The [new tests](../../tests/test_mii.cpp) reproduced both findings
before the [model](../../tests/support/ChipModel.h) changed.

- Register 18 returned zero even on PHY B and on PHY A at address 2.
  The model now supplies the sampled address and copper mode for each
  integrated PHY and leaves the external register independent. See
  52 p. 162 notes 9–12, 53 p. 224 and 54 p. 245 notes 12–14.
  On 53/54, 100FD_A shares CHIP_MODE0 in two-port mode and moves to
  MII_TXD0 in three-port mode. Checked the resulting Product ID, HW_CFG
  disable bits and register 18 together. See both parts pp. 28, 32,
  Product ID note 44 and HW_CFG notes 2–3 on 53 pp. 377–378 and
  54 pp. 399–400. The tests use synthetic PHY inputs and copper on
  both integrated ports. They do not qualify a strap circuit.
- Register 1 could report the previous link level after a drop and
  miss a drop followed by recovery between reads. The model now
  latches bit 2 low when the link falls. Recovery alone cannot erase
  that evidence. See the LL definition on p. 7 of each edition and
  the status tables on 52 p. 147, 53 p. 209 and 54 p. 230.

All 31 strict Debug UBSan suites passed with features OFF and ON after
the fixes. The inventory self-test passed 309 rows, 132 selectors and
11 rejection cases. Production and package inputs are unchanged.
Reverified all 55 inputs per extraction, the SDK pin, application
inputs, board selection and 24 component objects, ELF and binary per
ESP32-S3 build. Both PlatformIO clients and both CMake modes passed.

Each of six rebuilt optimized UBSan runs passed the updated MII suite
and the earlier vectors. An additional 220 cases per run covered both
integrated PHYs, every valid mode, both link levels and five SPI rates
after an external reset. Ten reads per case checked status, partner
pages, address, errors, interrupts and negotiation completion. After
a brief link drop, losing the reply at exchange 92 consumed the latch
in the model. The driver reported a possible effect, withheld data,
retained claim and command obligations and issued no replay.

### Phase d acceptance

The wrapper passed both inventory checks on the simulator corrections
and verified clean main equal to origin/main at the revision above.
Clean acceptance on that revision passed whitespace, strict C++17
Release configure and build, all 31 suites, the offline LAN9253 budget
example (592 B and 640 B used), eligibility, reports, repository
integrity and 13 repository tests.

Two fresh parallel read-only reviews found no remaining software
blocker. The source and rights review confirmed sampled routing,
register 18 protection, the 0516 and 0517 claim rules and command
ordering against all three sets of MII tables. The independent vector
review confirmed the corrected address and link results, 164 exchanges
per read and 216 per update at minimum limits, and 11,424 injected
faults. Rechecked the diff, cached PDFs and inventory self-test.

Reran the MII suite in both strict Debug UBSan builds. Reverified
55 inputs per extraction and reran both native clients and both
CMake consumer modes. All six rebuilt optimized UBSan runs passed
the registered suite and extended vectors above, including the 220
reset and link cases per run. Rechecked the SDK pin, target, board
selection, 24 component objects, ELF and binary for each existing
ESP32-S3 build. Production and package inputs are unchanged.

Closure changes only the ledger, index and this report.
[Prompt 30](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/30_phy-status.md) consumes `mii-management`.
[Bench 72](../prompts/94_case-72-services-capture.md) must confirm write enable,
BUSY visibility and physical routing. [Bench 85](../prompts/94_case-85-board-options.md)
covers media and reset wiring. Hosted CI deferred. No local Clang or
ASan run, hardware access, physical timing, interoperability or
conformance evidence.
