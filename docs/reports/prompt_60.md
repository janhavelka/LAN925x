# Prompt 60 — Drive the parallel bus from ESP32-S3

Status: COMPLETE
Revision: e5e6e1c11caa1bc35e5244d03131e95facc28bfe
Output: parallel-port
Checks: PASS

## Evidence

The starting tree included the reviewed changes after `4a5a1e7`.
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
  observes device release and recovery. The review found no overlapping
  drive in the planned waveform. Electrical overlap, including boot
  behavior and the effect of load, remains to be measured.
- Each cycle has at most two ALE phases, one data strobe and three
  callbacks. The port allows up to 32 WAIT samples after the validity
  delay, with an 8 µs polling budget inside the absolute deadline.
  The declared whole-cycle admission budget is 200 µs. GPIO sections
  save and restore the local interrupt mask. The caller serializes bus
  access and accounts for preemption between callbacks. A build does
  not establish a hardware bus rate or a measured wall-time bound.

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
  UBSan and libstdc++ assertions passed 64/64. Rebuilt and reran the
  focused port suite against the final WAIT sampling rule in every
  configuration. Console Python used the retained anonymous-pipe
  adapter for fixture simulation. The Windows named-pipe backend
  remains unverified. Logs and JUnit results are under `C:/esp/build/p60`.
- Both real packers verified and extracted 91 files. Exported-target
  and source-list consumers and the port vectors passed against both
  extractions. Compiler dependencies resolved to the corresponding
  extraction. The only difference from the prompt 59 PlatformIO
  extraction was the package CMake file. The unchanged native inputs
  were checked and the retained program printed its 112-byte result.
- The standard SDK activation has the missing esp-clangd limitation
  recorded in [prompt 59](prompt_59.md). A direct invocation reproduced
  the Windows named-pipe failure. A process-local anonymous-pipe retry
  reached CMake compiler detection, where Git shell shared memory was
  denied and configuration stalled. Using the retained ESP32-S3 SDK
  configuration, archives and linker scripts, Xtensa GCC 15.2.0 compiled
  all 54 extracted component units and the current bring-up app with
  the parallel feature off and on. Both ELF and binary image checks
  passed. The declared SPI image links SPI polling and the parallel
  image links the HBI executor and omits SPI polling. Artifacts are in
  `C:/esp/build/p60/xtensa`, with `xtensa-check.log` beside it. Fresh SDK
  configuration remains unverified.
- Repository metadata, 21 repository tests, inventory and prompt
  validation, whitespace and 32 cached reference hashes passed. The
  [ledger](../prompts/PROGRESS.md) advances next to prompt 61.

No physical access was used. Case [81](../prompts/81_parallel-capture.md)
owns timing, direction release, and recovery measurements on a qualified
fixture. Hosted CI is deferred. Hosted GCC, Clang, sanitizer, package,
Arduino and ESP-IDF checks remain unverified. AgentCore owns Git writes.
