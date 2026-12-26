# Prompt 22 — Configure host IRQ and acknowledge selected causes

Status: PARTIAL
Revision: ed76043110f4d471e9420bb55c22a76d25d00c8c
Output: host-irq
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [22](../prompts/22_host-irq.md) with 21 complete.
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

### Outstanding

Await the wrapper's Release and repository receipt, fresh phase c review
and clean phase d acceptance. Hosted CI deferred. No Clang or ASan run,
physical measurements, interoperability or conformance evidence.
[Prompt 70](../prompts/70_interrupt-capture.md) covers physical IRQ timing,
routing and isolated clock output. AL event service remains separate.
