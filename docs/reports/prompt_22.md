# Prompt 22 — Configure host IRQ and acknowledge selected causes

Status: COMPLETE
Revision: e800354bb588cf01b9c2c7db531bde5198906514
Output: host-irq
Checks: PASS

## Evidence

### Phase b delivery

Phase b started on main at `ed76043110f4d471e9420bb55c22a76d25d00c8c`,
equal to origin/main.
Eligibility selected [22](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/22_host-irq.md) with 21 complete.
Reviewed the [checked writes](prompt_13.md), [system framing](prompt_6.md),
[recovery](prompt_14.md), controller sessions, model, tests and package
inputs. The focused results below cover the working changes on this base.

- [HostIrq.cpp](../../src/HostIrq.cpp) implements the
  [Controller API](../architecture.md#host-interrupts) after external EEPROM
  startup on four-wire Microchip SPI `0x80`. A three-read snapshot keeps raw
  configuration, enables and status. Configured 53/54 early samples belong
  only to the last frame. Every update ends in at most one write.
  INT_EN updates preserve the other group's settings. A PME clear checks
  both PMT_CTRL source pairs and withholds the entire write while blocked.
- [IrqClockTest.cpp](../../src/IrqClockTest.cpp) requires the default-off
  `LAN925X_ENABLE_IRQ_CLOCK_TEST` option and explicit isolated wiring.
  The caller keeps the prior settings in a workspace bound to the same
  controller and reset generation. Entry and requested restore leave
  INT_EN alone. The shared session reserves remaining clocks, checks
  publication and preserves uncertainty on a late final write.
- Registered the sources in CMake and both package manifests. Updated
  all five owned [inventory rows](../reference/chip-inventory.json),
  the changelog, support and verification guides, event reference,
  README and [recovery table](../architecture.md#recovery).

### Sources and rights

Verified 32 cached PDFs offline. Checked the [pinned editions](../reference/README.md)
and [interrupt hierarchy](../reference/events-and-clocks.md#follow-the-interrupt-to-its-source).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| IRQ pad and PDI | 13, 16, 242 | 14, 311 | 14, 332 |
| Hierarchy figure 8-1 or 7-1, software edge, clock test and three register tables | 53-61 | 60-67 | 60-67 |
| PMT_CTRL status B/A and enable B/A | 48 | 57 | 57 |
| Read delay and minimum CS inactive time | 35, 119 | 43, 178 | 43, 199 |
| SPI figures 10-4/5/11 or 9-6/7/13 and write completion | 107-108, 113 | 152-153, 160-161 | 173-174, 181-182 |
| Optional event and status output, EEPROM note 15 | unavailable | 166, 315 | 187, 336 |

The package tables give IRQ pins 44, 44 and 57 respectively. LAN9254
checklist DS00003663C p. 16 names 44, conflicting with p. 39 and the
data sheet. Require [board verification](../hardware.md#documentation-conflicts-and-errata).
No pin number is assigned in code. The existing 50 ns CS high plus
24 clocks at 80 MHz gives 350 ns before read data, covering the 180 ns
INT_STS write to IRQ_CFG read requirement.

Both fresh parallel read-only reviews classified the same fields on all
three chips. INT_STS is at 0x58, INT_EN at 0x5C.

| Bits | INT_STS effect | INT_EN effect |
| --- | --- | --- |
| 31 | Software latch, W1C | Read/write, a rising edge generates the event |
| 30 | Device ready, W1C | Read/write ready enable |
| 27, 26 | Read-only PHY B, A levels, clear at PHY | Read/write B, A enables |
| 19 | General purpose timer, W1C | Read/write timer enable |
| 17 | PME, W1C after clearing enabled PMT_CTRL sources | Read/write PME enable, bypasses interval |
| 0 | Read-only EtherCAT reflection, resolve AL sources | Read/write EtherCAT enable |
| 29-28, 25-20, 18, 16-1 | Reserved, read-only | Reserved, read-only |

The ordinary enable mask is `4C0A0001`. The W1C mask is `C00A0000`.
IRQ_CFG bits 31-24 count 10 microsecond units. Bit 14 restarts the
counter. Bits 13 and 12 separately report interval and internal IRQ.
Bit 8 gates the pin. Clock select at bit 1 requires push-pull in the test.
Note 1 on pp. 58/65/65 marks polarity and type (4 and 0) as NASR.
Both reviewers found the [IRQ model](../../tests/support/IrqModel.h)
cleared them on digital reset. Reproduced on all three parts. The shared
[model reset hook](../../tests/support/ChipModel.h) now distinguishes chip
and digital reset. Updated its other test users. From `FF000113`, the
digital reset leaves `11`, chip reset leaves zero and core-only reset
preserves the configuration. The public reset and startup regression passed.

### Focused checks

- [host_irq](../../tests/test_host_irq.cpp) uses synthetic revisions on
  all three parts at 20, 30, 30.000001, 40 and 80 MHz. Checked MOSI,
  RX lengths, CS and call counts, silence on invalid inputs, aggregate
  deadline admission, frozen time, reentry and two controllers. Simultaneous
  masked causes survived READY clear `02 00 58 00 00 00 40`. Verified
  reserved-bit handling, explicit software edges, PME arrival during
  clear, interval restart while active and PME bypass. The address sample
  `53 59` and dummy `81` can precede status `40000000`. Disabled samples
  are absent and READ has no dummy status.
- Each operation has refusal, short, lost, late, reset, release and
  combined faults at every frame, plus all-high reads and late publication.
  A six-byte READY clear left the flag set. Losing the reply after seven
  bytes cleared it. Both retained `writePossiblyCommitted` and closed access.
  No replay. A failed release also sets `busNotReleased`. Native and
  cleanup errors remain separate. No unretired transfer, outstanding CSR,
  active FIFO or open buffer obligation arises. Restored a saved clock
  configuration after uncertain entry and revalidation. A new generation
  rejects stale restoration.
- Strict GCC 15.1 C++17 Debug with trapping UBSan, libstdc++ assertions,
  no RTTI or exceptions passed isolated headers and all 24 registered
  suites with all options OFF and ON. Inventory checks passed 309 rows,
  132 selectors and all 11 rejection cases.
- Checked all 48 files in each PlatformIO and ESP-IDF extraction. Fixed
  manifest sort order before packaging. Native clients passed with
  managed Core 6.2.0 and isolated 6.1.19 using cached SCons 4.40801.0
  for the latter. Both CMake consumer modes passed. Six optimized NDEBUG
  UBSan runs outside the SDK environment passed the registered IRQ suite
  and a temporary exhaustive harness on the three extractions with clock
  testing off and on. Each covered 384 enable combinations and 45 clears.
  Each enabled run restored all 6,144 settings across the three chips.
- SDK 6.1.1 at the workflow pin lacked esp-clangd during wrapper
  activation. Used its side-by-side environment helper, process-local
  paths, SDK Python and Xtensa GCC 15.2. Verified 17 component objects,
  ELF and binary for the ESP32-S3 consumer, offline bring-up and
  declared compile-only builds.

### Phase c review and corrections

Reviewed the complete phase b change through
`2e9dea77afb1de0a5393f2482175836bc26b33b2`. The wrapper verified
main equal to origin/main. Its native receipt for the phase b working
changes passed inventory, whitespace, Release configure and build,
24 suites, eligibility, reports and both repository checks. Two fresh
parallel read-only reviews checked source rights and independent test
vectors. Both confirmed the bit classification above, including the
reserved ranges. Verified the 32 cached PDFs offline and checked the
interrupt chapters, pin tables, SPI timing, effects and reset domains.

- **Lost readiness during PME clear.** PMT_CTRL bit 0 mirrors HW_CFG
  READY. A low value forbids every write (52 p. 49, 53/54 p. 59).
  Reproduced on all three parts with a combined PME and ready clear.
  A guard reply of zero allowed a second CS and cleared the ready
  event. A reply of `00014000` returned `Busy` and left access open.
  [clearIrq](../../src/HostIrq.cpp) now stops after the guard, returns
  `NotReady` and closes access until startup. Both examples retained
  `40000000` with no open flags. Updated the
  [caller instructions](../architecture.md#host-interrupts).
- **Reflected sources and timing.** The model started with an empty AL
  Event Mask and missed deassertion outside the host IRQ registers.
  [ChipModel](../../tests/support/ChipModel.h) loads `00FFFF0F` on
  initialization and reload (pp. 250/321/343). An AL Control request
  now gives `40000001` with the default mask. Consuming the last event
  through the controller or releasing the last PHY level starts the
  interval. The [IRQ model](../../tests/support/IrqModel.h) follows the
  pin deassertion rule on pp. 54/60/60. PME assertion bypasses the
  timer. A subsequent pin deassertion starts a fresh interval even
  during an earlier one. This interpretation needs physical confirmation.
- **Reset scope.** Table 6-1 and RESET_CTL (pp. 38,42/46,50/46,50)
  exclude both PHYs from digital reset. Tested retention of live PHY
  levels across digital and core resets, release of only the selected
  PHY on individual reset and release of both on chip reset. Clearing
  READY before reset exposed the missing event on core reload. The
  model now latches it again as readiness returns (pp. 49/59/59).

### Phase c checks

- The expanded [host_irq suite](../../tests/test_host_irq.cpp) failed
  against the phase b library on lost readiness. With the corrections,
  strict C++17 Debug GCC builds with trapping UBSan and libstdc++
  assertions passed all 24 suites with all options off and on. Checked
  generation and deadline changes between each guard and write, clock
  workspace retention across failed restores, and zero versus absent
  early samples.
- A temporary optimized UBSan test varied both PMT status and enable
  pairs, live READY and the 53/54 PME pin enable across all five SPI
  rates. Of 800 combined clears, 225 wrote exactly `02 00 58 00 00 02 40`,
  175 returned `Busy` and 400 returned `NotReady`. All results matched
  the expected CS counts, flags, access state and remaining causes.
- Verified 48 files in each fresh extraction. Both PlatformIO native
  clients (6.2.0 and 6.1.19) and both CMake consumer modes passed.
  The six optimized NDEBUG UBSan runs on the extracted libraries passed
  the expanded suite and the phase b combination counts in both clock
  settings. The SDK wrapper could not activate esp-clangd. Used the
  side-by-side 6.1.1 helper and process-local paths with the SDK version
  set for Component Manager. Verified the workflow pin, all 17 component
  objects, ELF and binary for each of the three ESP32-S3 builds.

### Phase d correction

The wrapper passed the phase c working changes, then verified clean
acceptance at `f4fbaf98f8e1916ecda44554c986684ddc1f4cae`. Main and origin/main
matched with zero ahead or behind. The clean receipt covered whitespace,
strict C++17 Release configure and build, all 24 suites, the budget
example (592 and 640 bytes used), eligibility, reports, repository
integrity and 13 repository tests. These results precede the test changes
below.

Verified all 32 cached PDFs offline and rechecked the three interrupt
tables and reset rules. Two fresh parallel reviews independently confirmed
the bit classification above. The source review found that a core-only
reset could remove the last AL event without starting the modeled IRQ
interval. The test review also recommended reading back IRQ state before
restoring an uncertain clock selection.

- Reproduced the missing interval on all three parts. With 2,550 µs
  configured, the second AL request had already asserted the pin by
  180 µs on 52 and 192 µs on 53/54 after starting the simulated reset. The
  [new regression](../../tests/test_host_irq.cpp) failed on all three.
  [ChipModel](../../tests/support/ChipModel.h) now remembers whether an
  AL interrupt was active before the core reload and reports its release
  to the surviving IRQ controller. RESET_CTL bit 6 (pp. 42/50/50) and
  the deassertion rule (pp. 54/60/60) apply. The corrected snapshot
  changed from `FF001100` to `FF003100` with the second request pending
  and the pin inactive. A PHY holding the pin asserted prevents a false
  interval. The clock recovery test now uses `readIrq()` after startup
  to confirm configuration, enables and causes before restoration.
- Both strict Debug UBSan builds passed all 24 suites after the fix.
  A temporary optimized UBSan sweep passed 3,840 core resets across
  three parts, 256 interval values and five cases. Only the 765 cases
  with a pin deassertion and nonzero interval delayed the next event.
  Checked immediately before and at expiry, including a held PHY,
  disabled pin, masked host source and masked AL source. All 800 PMT
  guard cases passed again.
- Package inputs stayed unchanged. Matched 48 files in each extraction,
  reran both PlatformIO clients and both CMake consumer modes, and
  verified the SDK pin, 17 component objects, ELF and binary for each
  existing ESP32-S3 build. Six optimized NDEBUG UBSan runs on the
  extractions passed the revised suite, 384 enable cases and 45 clears
  each. Each clock-enabled run also passed 6,144 restoration cases.

### Phase d acceptance

The wrapper passed the correction on the previous base and then accepted
the clean revision above. Main and origin/main matched with zero ahead
or behind. Whitespace, strict C++17 Release configure and build, all 24
suites, eligibility, reports, repository integrity and all 13 repository
tests passed. The LAN9253 budget example used 592 and 640 bytes with
four SyncManagers in each case.

Two fresh parallel reviews found no remaining blocker. Both independently
confirmed the status and enable classifications above, including the
reserved bits. Verified all 32 cached PDFs offline and rechecked the IRQ
tables, reset rules, early SPI samples and the corrected tests on all
three parts.

- Both strict Debug UBSan builds passed all 24 suites. The 3,840 reset
  cases and 800 PME cases reproduced the correction results. The clock
  recovery test verified readback after startup and before restoration.
- Matched 48 files per extraction and reran both PlatformIO clients and
  both CMake consumer modes. All six optimized UBSan package runs passed
  the IRQ suite, 384 enable cases and 45 clears each. Each enabled run
  passed 6,144 clock round trips. Rechecked the SDK pin, 17 component
  objects, ELF and binary for each unchanged ESP32-S3 build.

Closure updates only the ledger, index and this report. Eligibility selects
[prompt 23](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/23_al-events.md) with 22 complete.
Hosted CI remains deferred. No Clang, ASan, physical measurements,
interoperability or conformance results are claimed.
[Prompt 70](../prompts/94_case-70-interrupt-capture.md) covers physical IRQ timing,
routing and isolated clock output. AL event service remains separate.
