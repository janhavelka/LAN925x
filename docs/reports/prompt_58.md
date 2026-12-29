# Prompt 58 — Run the driver over the LAN9252-compatible parallel bus

Status: COMPLETE
Revision: 524260a3b1d1f42e4b6410432b2f3fee8af05451
Output: parallel-legacy
Checks: PASS

## Evidence

The independent review resumed at the revision above. It covers the
implementation since `7f319f6edd4bf7bd5a2bd1de78f3f8ccdad4cc8b`,
the incomplete review at `3f195881d95533c3f596511314724122641436eb`
and the local repairs below. The later HIL changes at `524260a` remain
in place. Rechecked the updated inventory and sequence validators,
repository tests and offline fixture runner with that campaign layout.

The prerequisite producer reports are [portable consumer](prompt_35.md)
and [parallel cycles](prompt_57.md). The base contains prompt 57's
independently reviewed WAIT_ACK conditions, timing and address vectors.
The [compatible parallel controller](../architecture.md#compatible-parallel-controller)
uses those plans and feeds the same DWORDs through existing register,
CSR, PRAM, window, event, clock and reset code. The optional
`ParallelBinding` holds the port declaration and quarantine state in
caller-owned storage. Existing controller workspace limits still apply.

### Source review

- DS00001909A p. 296, DS00003421B p. 368 and DS00003422B p. 390
  list 0x88–0x8D on all three parts and 0x8E/0x8F on LAN9254.
  The upper values select the separate address/data pins. The three-port
  straps still exclude parallel. These are the reviewed editions listed
  in the [Microchip source index](../reference/README.md#manufacturer-pdfs).
  Checked revision history in 52 Table 20-1 p. 325 and 53/54 Table A-1
  pp. 398 and 419 respectively.
- DS00001909A pp. 82–86, DS00003421B pp. 71–77 and DS00003422B
  pp. 71–77 describe index 0's 1234h startup signature, three index/data
  pairs, FIFO bypass at 18h–1Bh and HBI_CFG at 1Ch–1Fh. The controller
  reads pair 0's signature and uses pair 1 for ordinary mapped accesses,
  keeping the signature repeatable. It verifies the configured order of
  both pairs and bypass before using them. The 8-bit signature uses two
  native reads and the 16-bit signature uses one. HBI_CFG needs one
  native read because it shadows the order bits in every byte.
- BYTE_TEST 0064h, HW_CFG 0074h and ID_REV 0050h on 52 p. 301,
  53 p. 375 and 54 p. 397 match the existing
  [system catalog](../reference/register-catalog.md). Discovery reuses
  the order, READY and exact part and revision comparison from the SPI
  probe. Indexed discovery writes only the local address pointer.
  The mapped system registers are read-only during discovery.
- The configuration tables at 52 p. 246, 53 pp. 316 and 320, and
  54 pp. 337 and 342 govern 0150h and 0152h. Direction/enable inverts
  the meaning of the RD polarity bit relative to a separate read
  strobe. The 52 documents no extended HBI field on pp. 248–250.
  Its recipe samples the word with a zero mask. 53/54 compare the
  documented bits and omit byte-enable polarity for indexed modes.
- The [compatible address map](../reference/registers.md#address-spaces-and-readiness)
  on 52 p. 214, 53 p. 284 and 54 p. 305
  supplies CSR DATA/CMD at 0300h/0304h, PRAM controls at 0308h–0314h and
  FIFO aliases from 0000h and 0020h. The write and read counters count
  strobes, with an effect on the last unit (52 pp. 64 and 86–87,
  53 pp. 75–77 and 54 pp. 76–77). During low power the counter
  resets. An interrupted group requires a known external reset before
  software can trust another DWORD. This follows the recovery policy
  and does not rely on an unverified low-power transition.

### Host evidence and limits

`parallel-legacy` compares the register, buffered and mailbox transfers,
AL event consumption, clock reads and reset effects with SPI 0x80 on
every supported part and mode, in both byte orders. A pin model decodes
the addresses and counts native strobes independently of the planner.
It uses the shared chip model for effects after a completed DWORD and
keeps polling and local index transfers outside those counters.

The tests cover all FIFO lanes across three DWORDs, one ALEHI per
dual-phase FIFO burst, wrong order, wrong revision, EEPROM and strobe
mismatches, a refusal before address, and interrupted read and write
DWORDs at every unit. Simultaneous lost reply, late return, generation
change and failed release preserve their separate observations. A
partial FIFO reply retains confirmed host words and leaves the image
invalid. A second controller remains independent. No recovery traffic
can run with an unknown counter. The [recovery table](../architecture.md#recovery)
describes the external-reset obligation.

### Independent review and repairs

The shared system executor selects parallel cycles before SPI encoding.
The host comparison, CSR command engine, mapping and FIFO state machines,
events, clocks and resets still have one implementation each. The free
SPI probe and its public contract are unchanged. Reviewed the checkpoint's
handling of short latches, failed release, final-strobe timing, indexed
polls, WAIT_ACK conflicts and configuration changes through spans.

- New tests against the checkpoint reproduced a recovery error. A
  generation change during a lost strobe could clear quarantine on
  notification alone. `runParallel` now records the generation at the
  failed cycle's last observation. Both a pin reset notification and
  a different generation are required. The tests also check an unretired
  transfer, release failure and an adapter-requested reset.
- The previous host model woke HBI on a read. Chapter 6 of the three
  sheets (52 p. 46, 53/54 p. 55) specifies a write. After correcting
  the model, manual wake failed on all 20 part/mode combinations.
  The shared power operation now requests one ignored BYTE_TEST write.
  Indexed sleep entry first selects that register in pair 2 with the
  byte order from HBI_CFG. The first cycle after wake is a read. The
  tests use a reversed pair 2 order and check both directional counts.
- HBI requires a read after initialization (52 pp. 63 and 85, 53 p. 75,
  54 pp. 75–76). The rising SCS# rule is specific to SPI/SQI (52 p. 104,
  53 p. 145, 54 p. 166). The pin model now exercises immediate HBI
  availability and an ignored initial index read separately. Both PHY
  resets, core, digital and chip reset run in the parity matrix.
- The LAN9252 HBI configuration byte was absent from the SPI catalog
  used by spans. A shared HBI descriptor now covers 0150h in startup and
  span reads. SPI GPIO routing incorrectly accepted HBI and interpreted
  0152h as GPIO directions. Refuse that request before any cycle
  (52 pp. 200–201, 53 pp. 266–267 and 54 pp. 287–288).
- A long indexed poll plan could fit the SPI byte limit but overflow
  the callback count. EEPROM, MI, wake and power now use the binding's
  limit. A 5000 by 65535 poll request is rejected without selection.
- A failed FIFO write previously counted unattempted words as possible
  effects. Tests stop after one word or lose the second word's final
  reply. The corrected bounds are four and eight bytes respectively
  in a twelve-byte mailbox. Both retain one confirmed word.

### Local verification

- Strict GCC 15.1 C++17 Release passed 61/61 CTest suites with the
  feature off and 61/61 with parallel only. Release with all options
  and maintenance passed 62/62. Debug with all options, trapping UBSan
  and libstdc++ assertions also passed 62/62. These builds used MinGW
  Makefiles and compiled each public header separately. They reused
  prompt 57's console Python and process-local anonymous-pipe policy
  for the simulated fixture runner. The native Windows asyncio named
  pipe backend remains unverified. Local logs and JUnit results are
  under `C:/esp/build/p58audit/resume`. The `final` subdirectory holds
  the rebuilt packages, external consumer logs and Xtensa link map.
- An unoptimized build exposed a disabled-mode helper that disappeared
  under optimization. The span resolver now checks the binding only
  inside the feature guard. GNU nm confirmed that both the unoptimized
  and Release default archives contain no bus planner, parallel
  controller or parallel transport code. The external
  standalone client reported a 128 B default controller and a 1680 B
  largest default workspace. An initial implementation grew the
  fixture workspace past its existing limit. Moving the port and recovery
  state to the caller-owned binding kept that check intact. The budget
  example reported 592 B and 640 B for LAN9253.
- Actual PlatformIO and pinned ESP-IDF component archives verified
  and extracted 90 files each. Both extracted CMake consumers passed
  in exported-target and direct-source builds. All four passed the
  parallel legacy vectors. Source and compiler header dependencies
  were checked against the extraction paths. The optional native
  PlatformIO replay passed with the complete cached SCons 4.11.1
  helper in the review scratch directory. The extracted consumer
  reported a 112-byte measurement. No toolchain was installed.
- ESP-IDF v6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`
  lacked esp-clangd for the standard launcher. Windows denied asyncio
  pipes and the Ninja compiler check stalled. Used the retained
  prompt 56 ESP32-S3 consumer configuration, SDK objects and linker
  scripts. Xtensa GCC 15.2.0 compiled all 53 extracted sources and the
  consumer with parallel and power enabled. Verified both HBI symbols
  in the new archive and linked a fresh ELF using the new component
  and main archives. A fresh SDK configuration and target execution
  remain unverified.
- Repository metadata, 21 repository tests, inventory and prompt
  validation, whitespace and 32 cached PDF hashes passed. The
  inventory includes 309 rows and 132 public selectors. The tests
  exercised all 21 required inventory rejection cases. The four
  host configurations reconcile 867 part variants.

Wake and power retain the actual receive and transmit progress
separately across their existing sessions. This preserves the original
SPI path and accounts for native HBI cycles, which transfer one direction
at a time.

No console case can exercise this transport without the adapter from
[prompt 60](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/60_parallel-port.md). Host simulation supplies
the only new transport evidence. Physical timing, interoperability and
conformance remain open for the appropriate bench work. Hosted CI is
deferred. GCC, Clang, sanitizer, package, Arduino and ESP-IDF jobs on
the hosted runner remain unverified.
