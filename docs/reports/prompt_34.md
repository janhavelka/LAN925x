# Prompt 34 — Prove that a slave stack can sit on the public API

Status: COMPLETE
Revision: 709fd577630f26b8ecd24bb847f13cbb958f6687
Output: stack-access
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`bb0669fcca3a610d58527369cb9b22e944a7a599`.
Eligibility selected [34](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/34_stack-access.md) with 33 complete.
Checked the producer reports for [AL/DL](prompt_15.md),
[buffer handoff](prompt_21.md), [events](prompt_23.md),
[watchdogs](prompt_24.md), [SYNC](prompt_26.md),
[LATCH](prompt_27.md) and [pins](prompt_32.md) against the current
controller, model, tests and package inputs. Phase d records clean
acceptance of the reviewed source.

- Extended the [model](../../tests/support/ChipModel.h) to record the
  individual manager change cleared before the aggregate AL event falls.
  [Direct model commands](../../tests/test_chip_model.cpp) check that
  reading an already cleared manager does not clear another change.
- Added [address access](../../src/SpanAccess.cpp) to the
  [public controller](../../include/LAN925x/Controller.h) and appended
  operation identifiers. The stepped and blocking forms share field
  ownership, startup checks, the grouped CSR session and FIFO windows.
  Shared the existing AL status validator and chip ID lookup. No new
  register table or generic command writer. Exported the translation
  unit through the source list and both package manifests.
- Registered [stack_access](../../tests/test_stack_access.cpp) in CTest.
  Prompt 34 owns no separate silicon rows in the
  [inventory](../reference/chip-inventory.json). The [guide](../architecture.md#stack-access)
  documents masks, live guards, limits, recovery and void calls.

### Sources and rights

Verified the 32 cached originals offline. Checked the
[Microchip editions](../reference/README.md) for four-wire SPI 0x80
with an external configuration EEPROM.

| Printed pages | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Package mux, loaded PDI and GPIO | 12–16, 242, 201 | 13–14, 311, 267 | 13–15, 332, 288 |
| FASTREAD and WRITE figures 10-5/11 or 9-7/13 | 108, 113 | 153, 161 | 174, 182 |
| CSR flows, FIFO and CMD note 4 | 209–213, 218 | 277–281, 288 | 298–302, 309 |
| AL notes 8–9, events, process watchdog | 239–240, 250–253, 259 | 308–309, 321–324, 330 | 329–330, 343–346, 352 |
| Managers, PDI control and System Time | 272–276, 278 | 343–347, 349 | 365–369, 371 |
| SYNC, LATCH, identity, GPO and User RAM | 282–293 | 353–364 | 375–386 |

AL Control is a consuming word. AL Status requires Device Emulation
off. Its separately writable code has no such condition. Watchdog
status is a documented 16-bit read with only bit 0 meaningful.
The low-byte form remains available. Never select its upper byte
alone. Read the System Time low DWORD first to take the snapshot.
The reserved Vendor ID upper DWORD and unused manager banks are gaps.
The GPO word requires the full verified route. User RAM stops at 0FFF.

The test list records address, length, direction and effects. Derived
the calls from SOES at `28459b2`, including
[HAL widths and offsets](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/esc.h#L30-L64),
[status, masks and manager control](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/esc.c#L22-L175),
[watchdog, SYNC and manager blocks](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/esc.c#L210-L310),
[mailbox spans](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/esc.c#L435-L489),
[alias and AL requests](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/esc.c#L1025-L1106),
[cyclic images](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/ecat_slv.c#L146-L178)
and [time and link reads](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/ecat_slv.c#L303-L366).
Checked byte, word, DWORD, buffer and mailbox call forms against
[Beckhoff AN ET9300 v1.10 §§5.2.2–5.2.3, printed pp. 27–32](https://download.beckhoff.com/download/Document/io/ethercat-development-products/an_et9300_v1i10.pdf#page=29)
and the HAL boundary against Microchip AN2655 DS00002655A §5.1 p. 9.
No generated or external stack code was imported.

### Adapter review

The listed legal transfers need no private header, copied register
table or separate bus calls. A stack can keep a constant effect mask
and one successful successor per active mailbox. The first call can
take a token directly. The stack still declares the actual mappings,
checks status and grants each transfer. Keep the following exceptions
visible when selecting or configuring a stack.

- The SOES helper for a DWORD write to 0220 cannot run on these parts.
  AL Event Request is read-only. Service the individual causes.
  The [optional ID response](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/esc.c#L1320-L1325)
  can set reserved AL Status bit 5. Neither access can be made legal
  by an adapter mask. Tests reject both before CS.
- The [SOES activation handler](https://github.com/OpenEtherCATsociety/SOES/blob/28459b2cb65853fcb67985c83d3e3540a18cdf4a/soes/esc.c#L939-L1022)
  can acknowledge managers 0 through 7 individually in INIT, BOOT or
  with mailboxes stopped. Limit the loop to
  `capabilities(device)->syncManagers`. On LAN9252 the first four
  reads can consume changes before the first unavailable manager
  at 0826 fails. LAN9253 and LAN9254 support all eight.
- Skip a zero-length payload read and retain any separate last-byte
  touch. Budget any [extra event refresh](../reference/implementations.md#stack-boundaries)
  as its own call. ISR hooks must signal the bus owner. Keep stack
  polling loops bounded by the caller.
- Match the SSC access widths to the classified fields. For example,
  widening a two-byte AL Control read to four bytes would cross into
  reserved space. The driver refuses that span before consuming the event.
- A void hook needs more than address translation on error. Save
  the first failure per controller and stop the pass. Gate even
  unconditional unpacking on success. Never reuse stale bytes as
  fresh commands. Command policies and recovery decisions stay outside
  the driver.

### Model results and checks

Synthetic revisions, 40 MHz FASTREAD, 64-byte port, one poll per wait.
Counts include all commands, data, padding, credits and completion for
the listed spans. They exclude startup, separate manager checks and
extra event refreshes. Bytes count clocks in one direction.

| Exchange | CS | LAN9252 bytes | LAN9253 bytes | LAN9254 bytes |
| --- | ---: | ---: | ---: | ---: |
| Read 16 bytes at 1100, write 112 at 1130 | 14 | 222 | 230 | 230 |
| Read 6, 13 and final byte, write 19 and final byte, acknowledge at first byte | 36 | 305 | 326 | 326 |

Compared exact MOSI, RX lengths, data, pending events, manager changes,
buffer state and peer bytes. Restarted a new message after the one-byte
acknowledgement. Rejected missing effect bits, reserved tails, wrong
widths, stale tokens and writes outside the permitted high core fields.
Checked upper RAM opt-in, two controllers, reentry, abandonment, frozen
time and poll exhaustion. The six-command manager read refused before
CS with 38 microseconds left on 52 or 41 on 53/54 and passed with one
more microsecond.

Injected refusal, short transfer, lost reply, late return, generation
change and failed release across manager reads, User RAM writes and
mailbox closes. Also combined native and cleanup errors on reads.
Checked [recovery](../architecture.md#recovery) with no replay.
Restore CS for `busNotReleased`, resolve `csrCommandOutstanding` before
reusing DATA, and finish or abort an owned `fifoEngineActive`.
Reconcile `bufferPossiblyOpened`, any consumed notifications and
`writePossiblyCommitted` with the peer before further transfers.
Staging alone cannot confirm a target write. No transfer retirement,
EEPROM or MII flags arose.

Two fresh parallel read-only reviews checked rights and independent
vectors. Verified both reported progress defects. A refused continuation
now retains the previous mailbox opening even on bad storage or zero
polls. After launching the high edge DWORD a refused poll or DATA read
preserves eight possible bytes. Added regressions, explicit ID and
event write refusals, a real length field and zero acknowledgement bytes.

- Both strict C++17 Debug configurations passed all 36 suites with
  trapping UBSan and libstdc++ assertions. The first PowerShell invocation
  passed literal variable names to CMake. Corrected the arguments and
  verified OFF and ON in caches and compiler definitions. Inventory
  self-test passed 309 rows, 132 selectors and 11 rejection cases.
- Verified 62 files in each PlatformIO 6.1.19, managed 6.2.0 and
  ESP-IDF extraction. Both native clients and both CMake integration
  modes passed. GCC 15.1 diagnosed vector growth in the optimized test
  frame builder. Allocated final frame sizes directly. All six optimized
  NDEBUG span runs passed with features off and on, using strict Release
  for 6.1.19 and trapping UBSan for the other two packages.
- A temporary optimized UBSan sweep against the extracted component
  tried lengths 1, 2, 4, 8, 16, 64 and 128 from every core offset on
  each two-port model. LAN9252 completed 919 reads and silently refused
  27,753. Each newer part completed 1,110 and silently refused 27,562.
  This checks model agreement, not exhaustive access rights.
- ESP-IDF 6.1.1 matched the workflow pin `051e4c4e`. The wrapper could
  not locate esp-clangd. Used the installed side-by-side helper with
  process-local paths, SDK version, Python and Xtensa GCC 15.2.
  The consumer, offline and declared compile-only ESP32-S3 builds each
  produced 31 component objects including SpanAccess, an ELF and a binary.

### Phase c independent review

The wrapper verified main equal to origin/main at
`4274447d4820abc120e81d203bb52216c26a4ec8`.
The native receipt for the phase b changes on `bb0669f` passed both
inventory checks, whitespace, configure, build, all 36 suites,
eligibility, reports and both repository checks. It covers the working
tree before that checkpoint.

Reviewed the 23-file change with two fresh parallel read-only reviews
of rights and independent test vectors. Verified 32 cached originals
and rechecked the printed pages above, the pinned SOES calls and the
public SSC hardware interface. The adapter exceptions above include
the manager count found during review. All listed legal calls still
use public headers and the caller's single serialized port.

- Reproduced a failure after a clean SYNC ownership refusal. With
  `0x0980` set to `0x30`, the guard read succeeded but the binding became
  uncertain. The [span path](../../src/SpanAccess.cpp) now uses the
  same guard release as [SyncPulses](../../src/SyncPulses.cpp).
  See Cyclic Unit Control bit 0 and the activation and cycle write
  notes on pp. 282–286, 353–357 and 375–379 respectively.
- [Stack tests](../../tests/test_stack_access.cpp) now check the four
  guard exchanges, zero target progress and a subsequent successful
  read for activation, either cycle or both cycles. An all-ones sample
  or a change in Device Emulation still closes access.
  The manager sweep checks each byte, pending bitmap, final AL clear
  and silent rejection of the four absent managers on LAN9252.
  The missing Repeat Ack mask test now supplies a valid value of 2.
  Each whole image test omits the start and end bits separately.
  Updated the [adapter guide](../architecture.md#stack-access).

### Phase c checks

- Both strict C++17 Debug builds with trapping UBSan and libstdc++
  assertions passed 36 suites each. Checked the feature settings in
  both builds. The inventory self-test passed 309 rows, 132 selectors
  and 11 rejection cases.
- Verified 62 files each in fresh PlatformIO 6.1.19, managed 6.2.0
  and ESP-IDF extractions. Both native clients, both CMake modes and
  six optimized NDEBUG replays with features off and on passed.
  Repeated the phase b read sweep against the component in both
  settings with identical counts.
- A temporary optimized UBSan test tried every 0980 byte for the four
  write shapes on all three parts. Per feature setting, 1,536 clean
  refusals preserved readiness, 1,524 writes completed and 12 all-ones
  samples stopped access. All 336 guard faults passed. Corrected the
  test expectation for a one-byte reset interruption. The short frame
  reports `LengthMismatch` with generation change recorded, while a
  reset at full length reports `Invalidated`. Both close the binding.
- Rechecked ESP-IDF 6.1.1 at `051e4c4e`. Activation again failed to
  locate esp-clangd. Used the installed side-by-side tools with
  process-local paths to rebuild the packaged consumer, offline and
  compile-only declared configurations. Each ESP32-S3 build produced
  31 component objects including SpanAccess, an ELF and a binary.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. Both inventory checks passed on the phase c changes. The clean
acceptance receipt passed whitespace, strict C++17 Release configure
and build, all 36 suites including `stack_access`, eligibility, reports,
repository integrity and 13 repository tests. The LAN9253 budget example
used 592 and 640 bytes with four SyncManagers.

Two fresh parallel read-only reviews found no blocker. Rechecked the
phase c diff, the consumer contract, pinned SOES accesses and public
SSC hooks. Verified 32 cached originals and rechecked the CSR alignment,
watchdog, manager and SYNC rules on all three parts. The listed legal
accesses require no private headers, copied register table or separate
bus traffic. The adapter exceptions above still apply.

- Both Debug UBSan configurations passed all 36 suites again. The
  inventory self-test passed 309 rows, 132 selectors and 11 rejection
  cases. Both read and guard sweeps reproduced the phase c counts.
- Matched all 62 package inputs in each phase c extraction to the
  accepted tree, comparing the component manifest as YAML. Reran both
  native clients, both CMake modes and six optimized span replays.
  All passed. Verified the SDK pin, target, example inputs, 31 component
  objects including SpanAccess, ELF and binary for each unchanged
  ESP32-S3 build.
- A temporary void-hook adapter used the extracted component with
  optimized UBSan and features off and on. On each model, losing the
  reply at any of eight exchanges in a 112-byte buffered read retained
  the first error and exact prefix, left the destination unchanged
  and suppressed later reads and writes. A second controller continued
  independently. A clean SYNC refusal also stopped the adapter until
  the caller explicitly cleared the error for a new pass.

Closure changes only this report, the index and the ledger. Eligibility
selects [35](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/35_portable-consumer.md) with 34 complete.
Hosted CI deferred.
Clang and ASan unrun. No hardware, real stack, master interoperability
or conformance evidence. Physical handoff, event and timing checks
remain with [69](../prompts/94_case-69-manager-capture.md),
[70](../prompts/94_case-70-interrupt-capture.md) and [71](../prompts/94_case-71-clock-capture.md).
