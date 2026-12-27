# Prompt 51 — Validate and read direct-mapped registers

Status: PARTIAL
Revision: be52b77011027afdd87fa8090a176648c9c04fab
Output: direct-reads
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [51](../prompts/51_direct-reads.md) with 50 complete.
Reviewed [11](prompt_11.md) against CompatibilityStartup and the ordered
recipe, [12](prompt_12.md) against the field rules and passive vectors,
and [50](prompt_50.md) against DirectPlan, the model and system framing.
The following local results cover the working changes on this base.

- Extended [ChipModel](../../tests/support/ChipModel.h) to inject a bad
  first direct fetch independently of wire completion. Added
  [DirectRead.cpp](../../src/DirectRead.cpp), its source list and both
  exports. The default-off `LAN925X_ENABLE_DIRECT_SPI` option admits
  LAN9253/54 four-wire SPI `0x82`, external EEPROM, reset framing,
  no pending write and 10 to 12 MHz actual SCK. LAN9252 stays on `0x80`.
- [Controller](../../include/LAN925x/Controller.h) uses the existing
  stepped and blocking APIs. StartupRecipe selects the map, validates
  the PDI and budgets remaining frames through the next idle EEPROM
  sample. DirectPlan and SpiProfile share the wait declaration. Check
  `validation.directStatus` for timing and wait refusals. The free host
  probe remains independent of core timing.
- [CoreAccess](../../src/CoreAccess.cpp) and FieldAccess enforce ordered
  validation or a passive grant, then publish under the same controller
  generation. SystemAccess shares admission, retirement, progress and
  late or failed release reporting. Controller keeps compatibility-only
  host operations closed on direct bindings. A first enabled build found
  a 520-byte session. Grouping private flags recovered padding and kept
  the existing 512-byte work space.
- Updated the API, SPI, support, verification and register guides,
  README and change log. No inventory row has owner 51. Extended the
  [shared PDI row](../reference/chip-inventory.json) with `direct_reads`
  and `field_access`. The console assumes compatibility transfers.
  Enabling it for a direct fixture before buffer and operation checks
  in [52](../prompts/52_direct-writes.md) and [53](../prompts/53_direct-parity.md)
  could address the wrong registers. Keep its case and command closed.

### Source and wire audit

Verified all 32 cached PDFs against the [reference index](../reference/README.md).
Synthetic revisions only. No new pin or electrical assumptions.

| DS00003421B | DS00003422B | Read contract |
| --- | --- | --- |
| 13, 24, 42, 55, 145, 368, 376–377 | 13, 24, 42, 55, 166, 390, 398–399 | Pin 10 mux, tables 5-1 and 13-2. Use system READ at 3064, 3074, 3050. On this map 0064 lies in core space. |
| 142–147, 151–153, 166–175 | 163–168, 172–174, 187–196 | Tables 9-1 to 9-3, figure 9-7 and sections 9.2.7 and 9.3. Incrementing FASTREAD counts valid bytes only. One initial dummy precedes zero to three alignment pads. |
| 297–298, 307–308, 311–312, 314–315 | 318–319, 328–329, 332–333, 335–336 | Check PDI 82 before SPI configuration bits 2–0. DL Status bit 0 is observable without consuming the network event. Require resources 08 08 08. |
| 332–333, 363 | 354–355, 385 | Pair DL with EEPROM mask 98A0, then check Product ID revision and strap mask 00EB under note 44. |

The first core frame `0B 41 40 01 00 00` needs only the declared clock
and reset dummy count. Nine clocks after length allow 900 ns at 10 MHz
or 750 ns at 12 MHz against the preliminary 610 ns. Neither WAIT_ACK
nor early status influences framing or admission. Only after `0150`
matches with bit 2 set do later reads expose address-phase AL events
and a separate first-dummy INT_STS sample. The system READ has no dummy.
See [direct startup](../architecture.md#direct-startup) for limits.

Two independent parallel reviews checked source rights and wire vectors.
Both identified incorrect operation labels on rejected direct startup
calls. The source review also found early samples could survive a failed
publication. Corrected both paths and added regressions. The vector
review distinguished a missed first bit from a late callback. A timely
`02` reply with `82` still loaded ends at CS 4. Undetectable corruption
of a value that passes all comparisons remains a physical risk.

### Phase b checks

- GCC 15.1 strict C++17 Release, workflow warnings, no exceptions or
  RTTI. Public headers and 13 focused suites passed with defaults,
  direct only and all options. These covered both direct suites, register
  catalog, field access, compatibility startup, recipe, access state,
  model, system frames, host probe and compatibility client, CSR read
  and write. All 55 suites passed with all features, trapping UBSan
  and libstdc++ assertions. GNU nm found `readDirect` only in the two
  enabled archives. Inventory self-test passed 309 rows, 132 selectors
  and 21 rejection cases.
- [direct_reads](../../tests/test_direct_read.cpp) checked 16 literal
  frames, 113 bytes each way, both SPI modes, all eight loaded SPI
  settings, one and two EEPROM address bytes and a frozen-clock budget.
  A wake, extra READY poll and busy pair took 20 CS and 143 bytes.
  Tested mismatches, reset between reads, two controllers, reentry,
  publication and all six transport faults at every startup exchange
  and one subsequent field. [Passive vectors](../../tests/test_field_access.cpp)
  checked both direct maps. No scan, indirect fallback, consuming read or
  write on failure.
- All [recovery](../architecture.md#recovery) flags stay clear except
  `busNotReleased` on failed cleanup. Stop the entire bus until restored.
  A confirmed refusal before first CS can preserve readiness. Discard
  failed samples and perform fresh startup after uncertainty, restoring
  framing or resetting externally and advancing generation as needed.
- Both actual package extractions verified 83 files. Each passed both
  CMake consumer modes with direct enabled, Ninja dependency isolation
  and direct read tests linked against the extracted archive. Managed
  PlatformIO 6.2.0, native 1.2.1 and a build-local SCons 4.11.1 copy
  passed the 112-byte example.
- The ESP-IDF launcher could not activate esp-clangd. Used the installed
  6.1.1 side-by-side helper, SDK Python and process-local paths at
  `051e4c4e`. Built the extracted ESP32-S3 consumer with direct enabled.
  Checked the compile definition, component symbols, ELF, map and binary.
  This verifies compilation only.

Phase c still requires fresh independent review of the entire prompt.
Wrapper checkpoint and clean phase d acceptance are pending. Hosted CI
deferred. No Clang, ASan, Arduino, hardware, interoperability or
conformance result. Test actual timing and pin margins in
[78](../prompts/78_direct-capture.md). WAIT_ACK and faster rates stay
closed until [54](../prompts/54_direct-rates.md).
