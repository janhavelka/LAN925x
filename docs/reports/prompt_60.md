# Prompt 60 — Drive the parallel bus from ESP32-S3

Status: COMPLETE
Revision: 2d1d7c01faf9b5fe0ab2f80c8c0b90267a32535a
Output: parallel-port
Checks: PASS

## Evidence

The independent audit started at the revision above. The implementation
base was `e5e6e1c11caa1bc35e5244d03131e95facc28bfe`. It includes the
reviewed changes after `4a5a1e7`.
Those repairs cover HBI admission for grouped byte accesses, conservative
reset and wake timing, and the expanded [direct-HBI evidence](prompt_59.md).
The implementation reuses the [port contract](prompt_57.md), the existing
controller and the [pinned SDK binding](prompt_7.md). No portable bus
implementation or package source list changed in this stage.

### Source and turnaround review

- In ESP-IDF v6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`,
  the i80 configuration and implementation expose a write strobe and
  DMA transmit operations. The camera input samples an externally clocked
  stream. Neither supplies the complete bidirectional ALE and WAIT_ACK
  cycle. Checked the S3 pin masks in `soc_caps.h`, `gpio_config` and the
  matrix and W1TS/W1TC output controls in `gpio_ll.h`. The [SDK review](../reference/esp-idf.md#dual-ale-parallel-hbi)
  links the pinned sources. Checked the guard intervals against the
  multiplexed timing tables in DS00001909A §9, DS00003421B §8.7.1 and
  DS00003422B §8.7.1 and the reviewed [cycle plans](prompt_57.md).
  Checked dual-phase address hold and turn-around in 52 Tables 9-1/9-2
  and 53/54 Tables 8-5, 8-7 and 8-8. Confirmed the selected PDI codes on
  52 p. 296, 53 p. 368 and 54 p. 390. The SDK's `gpio_config` input
  mode selects GPIO-controlled, non-inverted output enable before the
  adapter connects the GPIO output registers.
- The [example](../../examples/esp_idf_bringup/README.md#optional-parallel-probe)
  admits two-phase 8- and 16-bit compatible and direct modes with all
  pin assignments explicit. The baseline uses 13 pins. The wider bus
  adds eight AD pins and, when wired, two byte enables. A driven WAIT_ACK
  adds an input. The first line `probe` selects a one-shot read-only host
  check with a 6 ms deadline. There is no HBI fixture exerciser in this
  stage. An external bias or isolation plan is required to maintain
  idle levels before the app configures GPIO.
- The host enables AD output only with data strobes inactive for ALE
  or write setup. After address hold it relinquishes AD before a read.
  After the data strobe the port deasserts CS, leaves AD as inputs and
  observes device release and recovery. The host trace found no
  overlapping drive, including the fault paths. Case 81 owns
  electrical overlap, boot behavior and the effect of load.
- Each cycle has at most two ALE phases, one data strobe and three
  callbacks. The port allows up to 32 WAIT samples after the validity
  delay, with an 8 µs polling budget inside the absolute deadline.
  The declared whole-cycle admission budget is 200 µs. GPIO sections
  save and restore the local interrupt mask. The caller serializes bus
  access and accounts for preemption between callbacks. A build does
  not establish a hardware bus rate or a measured wall-time bound.

### Independent audit and repairs

- The new vectors reproduced an extra ALELO edge after expiry or reset
  during ALEHI, and GPIO activity after a backward clock sample. Each
  address phase now checks the clock and generation before asserting
  ALE and after the address hold. A failure parks the pins and invalidates
  the cached high address. Release confirms cleanup without another strobe.
- A generation change during WAIT previously allowed the poll to continue
  and sample AD before reporting the change. The loop now checks time
  and generation on each poll and at ACK acceptance. A slow ACK outside
  the 8 µs polling window fails before data is sampled. The fake also
  checks retirement after expiry, generation change and late ACK.

### Local verification

- `parallel-port` compares ALE, CS, direction, strobe, AD and turnaround
  against the planner. It tests both widths and both mapped classes,
  including active-high controls, fixed delays, qualified ALE, and
  WAIT_ACK. It checks pin and mode refusals before GPIO and refuses a
  write as the first cycle. The GPIO fake returns the exact controller
  probe words through three mapped DWORDs. It checks the raw RX width,
  twelve 8-bit or six 16-bit strobes, and one address, data and release
  callback per unit.
- Both stuck WAIT levels, expiry before RD, a late sample and a reset
  during the read retire the pins and keep the sample unpublished. A
  short read reports no RX bytes. GPIO setup errors preserve the native
  result. Cleanup is synchronous, with no transfer left queued. The
  portable HBI suites cover lost data and failed release, preserve
  possible effects and cleanup errors, and prohibit replay until the
  [external-reset rule](../architecture.md#recovery) has been satisfied.
- Strict GCC C++17 Release passed 63/63 default, 63/63 parallel-only
  and 64/64 all-feature CTest suites. All-feature Debug with trapping
  UBSan and libstdc++ assertions passed 64/64. Rebuilt the affected
  targets and reran all four suites. Console Python used the retained
  anonymous-pipe adapter for fixture simulation. The Windows named-pipe backend
  remains unverified. The regression log, build logs and JUnit results
  are under `C:/esp/build/p60/audit60`.
- Both real packers verified and extracted 91 files. Exported-target
  and source-list consumers and the port vectors passed against both
  extractions. Compiler dependencies resolved to the corresponding
  extraction. The unchanged native inputs were checked and the retained
  program printed its 112-byte result.
- Reviewed the retained SDK configuration attempts. Standard activation
  lacks esp-clangd, as recorded in [prompt 59](prompt_59.md). Direct
  invocation failed on Windows named pipes. An anonymous-pipe retry
  reached CMake compiler detection, where Git shell shared memory was
  denied and configuration stalled. Using the retained ESP32-S3 SDK
  configuration, archives and linker scripts, Xtensa GCC 15.2.0 compiled
  all 54 extracted component units and the current bring-up app with
  the parallel feature off and on. Both ELF and binary image checks
  passed. The declared SPI image links SPI polling and the parallel
  image links the HBI executor and omits SPI polling. The audit rebuilt
  both images after the repairs. Artifacts are in
  `C:/esp/build/p60/audit60/xtensa`, with `xtensa-check.log` beside it.
  Fresh SDK configuration remains unverified.
- Repository metadata, 21 repository tests, inventory and prompt
  validation, whitespace and 32 cached reference hashes passed. The
  [ledger](../prompts/PROGRESS.md) advances next to prompt 61.

No physical access was used. Case [81](../prompts/94_case-81-parallel-capture.md)
owns timing, direction release, and recovery measurements on a qualified
fixture. Hosted CI is deferred. Hosted GCC, Clang, sanitizer, package,
Arduino and ESP-IDF checks remain unverified. AgentCore owns Git writes.
