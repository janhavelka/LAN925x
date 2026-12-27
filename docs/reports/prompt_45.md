# Prompt 45 — Access reviewed extended PHY registers

Status: PARTIAL
Revision: 60f3b3e1b4d2f704bd4c3a3c30f498abe8086043
Output: phy-mmd
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at this clean base after
44 closed. Eligibility selected [45](../prompts/45_phy-mmd.md). Checked
[30](prompt_30.md) and [39](prompt_39.md) against the MII claim, recovery,
model, inventory and package consumers. Results below cover the working
changes on that base for four-wire Microchip SPI 0x80 with an external
configuration EEPROM and synthetic revisions.

Extended [ChipModel](../../tests/support/ChipModel.h) first. Added
[typed selectors and progress](../../include/LAN925x/Controller.h),
[operation identifiers](../../include/LAN925x/OperationResult.h),
[selection and EDPD](../../src/PhyMmd.cpp) and
[separately enabled EEE changes](../../src/PhyEee.cpp) on the shared
[MII path](../../src/Mii.cpp). Updated CMake, both exports, README,
[register guidance](../reference/register-catalog.md), [API and limits](../architecture.md#extended-phy-registers)
and all 21 owned [inventory rows](../reference/chip-inventory.json).
The existing fixture and console PHY case authorizes a managed identifier
read. It cannot authorize replacing the prior PHY selection, account for
partial selection or lost wake evidence, or establish a safe link change
and restoration plan. No extended case or console command added.

### Selector and source review

Verified the 32 cached PDFs. Compared the [Microchip editions](../reference/README.md)
and access columns below. Device and index numbers are decimal.

| Selector and owner | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| MMD inventory and sequence, 45 | table 11-14 pp. 175–176 | table 10-15 pp. 235–236 | table 10-15 pp. 256–257 |
| PHY 13, 14 R/W and 16 field updates, 45 | 157–160 | 219–222 | 240–243 |
| 3.5–6 and 7.5–6 presence RO, 45 | 177–178, 187–188 | 238–239, 248–249 | 259–260, 269–270 |
| 30.5–6 presence and 30.8 status RO, 45 | 191–193 | 253–254 | 274–275 |
| 30.2–3, 30.14–15 reserved RO, 45 refuses | 189–190, 194–195 | 252, 255 | 273, 276 |
| 3.0–1 reserved RO, 45 refuses | absent | 237 | 258 |
| 3.20 capability RO and 3.22 errors RO/RC, 45 | absent | 240–241 | 261–262 |
| 7.60 local bit 1 R/W and 7.61 partner RO, 45 | absent | 250–251 | 271–272 |
| 30.16–29 signal quality, 47 | absent | 199–202, 255–260 | 220–223, 276–281 |
| 3.32784–32786, 32801–32808 and 32865–32867 wake, 49 | 179–186 | 242–247 | 263–268 |
| Pin mux and chip mode, existing startup | 13–16, 292, 296 | 13–14, 363, 368 | 13–15, 385, 390 |
| MI control, selectors, DATA and claims | 264–267 | 335–338 | 357–360 |

The device lists and register tables include 30 even though the access
examples mention only 3 and 7. Use 30 for its defined observations.
Functions 2 and 3 are reserved on every part. Corrected the inventory
description of PHY 14. The driver writes and checks address mode, index
and data mode without increment under one claim before touching data.
A stale readback ends access with the claim unresolved. The caller must
exclude interference between checks. Only ESC staging is restored.
Every operation selects anew.

LAN9252 p. 159 mentions EEE but p. 160 reserves bit 2 and table 11-14
has no EEE selectors. Refuse them before traffic. On 53/54 use PHY 16
bit 2 before setting 7.60 bit 1 per notes 25–26. Withdrawal remains
possible if disabled. Both writes require the MMD and EEE write options.
The common NLP and crossover mask excludes EEE. Require independent
mode with TX NLP. No automatic negotiation restart. Only the explicit
consuming operation clears 3.22. Saturation at 65535 is a valid sample.

### Review findings and local checks

Two fresh parallel read-only reviews checked rights and derived independent
vectors. Confirmed and fixed both findings. All three editions pp. 5 and 7
leave reserved reads unspecified. Compare PHY 13 under 0xC01F and PHY 14
under 0xFFFF in address mode. Test nonzero reserved replies and exact
zero writes to reserved bits. Clear the last poll status with its count
when launching another command in the same direction. A lost final read
at exchange 455 or advertisement write at 527 now retains no previous
poll as evidence for that command.

- [Public tests](../../tests/test_mmd.cpp) checked both PHYs, all banks,
  unsupported and oversized selectors, mode and index mismatches, two
  controllers, interruption, reset, fresh selection and enabled and
  disabled APIs. Compared exact MOSI, CS, RX, counts and effects at
  20, 40 and 80 MHz for reads. With two MI polls and one CSR poll,
  reads use 536 exchanges and advertisements 592. At 40 MHz a read
  takes 4,131 bytes on 52 and 4,510 on 53/54. Corrected the deadline
  test to add the model's initial clock to the wire duration. With
  three MI polls and two CSR polls the delayed read used 705 exchanges.
  [Raw tests](../../tests/test_chip_model.cpp) check simulated rights.
  [Passive diagnostics](../../tests/test_diagnostics.cpp) leave even a
  preselected wake counter alone.
- 12,712 injected cases across the enabled paths cover refusal before CS,
  short and late transfers, lost replies, reset, release failure and
  combined native and cleanup errors at selected boundaries. On failure
  restore CS for `busNotReleased`, resolve `csrCommandOutstanding`,
  then reconcile `miiCommandOutstanding` and `miiClaimUnresolved` with
  the master. Check `writePossiblyCommitted` and individual MI effects.
  Staging alone cannot change a PHY field. Account for possible counter
  loss even without a returned word. No retained transfer, FIFO, buffer
  or EEPROM obligations. Never resume or replay. Follow
  [recovery](../architecture.md#recovery) and reset externally if uncertain.
- Strict GCC 15.1 C++17 Release with all options and console maintenance
  passed 49/49. Each single-option Release build and both trapping UBSan
  Debug builds with libstdc++ assertions and options off/on passed
  isolated headers and 8/8 focused suites. Ran phy_mmd, mii_management,
  phy_observations, chip_model, diagnostic_view, csr_write, stack_access
  and reset_recovery. Inventory self-test passed 309 rows, 132 selectors
  and 21 rejection cases. Reconciled all 867 variants with Release results.
- Sorted both export lists after the first package check caught the order.
  PlatformIO and ESP-IDF extractions verified 72 files each, isolated
  headers, standalone clients and CMake target and source consumers.
  Both passed the enabled MMD suite at O3 with trapping UBSan. Native
  PlatformIO ran the 112-byte example. GNU nm confirmed six operations
  with both options, four with MMD alone and none with EEE alone or by
  default. Five Release archives imported only abort with no writable objects.
- ESP-IDF 6.1.1 at workflow pin `051e4c4e` failed launcher activation
  because esp-clangd was unavailable. The installed side-by-side helper,
  SDK Python and process-local paths to Xtensa GCC 15.2 built the
  extracted ESP32-S3 consumer. Verified both definitions, the six
  component archive symbols, ELF, map and binary. Compile evidence only.

Phase c independent review and phase d acceptance remain open. The
wrapper owns default native checks, repository checks and Git. Device 30,
address readback, EEE and post-wake defaults need
[bench 77](../prompts/77_wake-capture.md). Hosted CI deferred. No local
Clang, ASan, Arduino rebuild, hardware, programming, interoperability or
conformance evidence.
