# Prompt 57 — Define the parallel bus port and plan its cycles

Status: COMPLETE
Revision: 64b5a0dd9d0ca897adf4bfb45740c10460b61928
Output: bus-cycles
Checks: PASS

## Evidence

The worktree adds the optional [port contract](../../include/LAN925x/ParallelBus.h),
the [offline planner](../../src/ParallelBus.cpp) and the [host vectors](../../tests/test_parallel_bus.cpp).
The prerequisites are the completed [system framing](prompt_6.md),
[startup recipe](prompt_8.md) and [standalone acceptance](prompt_39.md).
The base includes the [reviewed lane-port change](prompt_56.md).

### Source and wire review

Verified the four original PDFs against the pinned [source manifest](../reference/sources.json)
and reviewed their edition histories. The following page and table numbers
are specific to each edition.

| Part | Mode, address shift and byte order | Timing review |
| --- | --- | --- |
| LAN9252, DS00001909A | §§9.3–9.4 pp. 63–67, §9.5 pp. 82–89 and PDI table p. 296. Figures 9-1/2 and 9-23/24 distinguish byte selection from the swap within a word. Compatible word addressing puts A1 on AD0. END and FIFO are AD9 and AD10 in a single phase, AD1 and AD2 in the high phase. | Tables 9-1/2 for multiplexed and 9-4/5 for indexed cycles. Read and write pulses are 32 ns, inactive recovery is 13 ns and the cycle is 45 ns. Write setup is 7 ns. |
| LAN9253, DS00003421B | §8.3 pp. 69–75, §8.4 pp. 75–79 and PDI table p. 368. Tables 8-1/2 place compatible END and FIFO above ten address bits, and direct END above fourteen, before the one-bit word shift. Indexed uses ADDR[4:1] in 16-bit mode. | Tables 8-4–8 for multiplexed and 8-9–13 for indexed cycles. Compatible pulses and recovery match the 52. Write setup is 10 ns. Direct read, posted and non-posted tables have separate WAIT_ACK timings. |
| LAN9254, DS00003422B | §8.3 pp. 69–76, §8.4 pp. 76–80 and PDI table pp. 390–391. Tables 8-1/2 confirm the same mux shift independently. Separate A[15:1] stays on its named pins in word cycles. END_SEL is separate and the FIFO select input is absent. | Tables 8-4–8 for multiplexed, 8-9–13 for demultiplexed and 8-14–18 for indexed cycles. Compatible pulses and recovery match the 52. Write setup is 10 ns. Direct read and write bounds were checked in all three families. |

AN3764 DS00003764A pp. 2 and 11–17 and the [strap review](../hardware.md#port-and-strap-review)
confirm that CHIP_MODE 10 and 11 cannot use the parallel interface.
The [source index](../reference/README.md#manufacturer-pdfs) links the original editions.
The tests use original pin expectations and a small independent strobe-counter
model. No third-party code, figures, tables or PDF extracts are included.

The plans use ALEHI before ALELO in dual-phase mode and apply 13 ns of
recovery before any next address or strobe. The direct fixed-delay plans
use a full access bound even at system and indexed local registers, whose
handshake follows the direct mode. The 16-bit core read bound is 320 ns,
or 580 ns with a pending write. An observed ACK is sampled only after
the 10 ns assertion window. Normal read ACK needs another 5 ns before
sampling data. Fixed timing retains that margin when adding the
20 ns delayed ACK allowance. These are datasheet-derived values.

The planner checks for a complete set of distinct DWORD units before it
emits a cycle. The test model completes after the documented count even
when fed a repeated unit. Single-unit polling uses the catalog entries for
BYTE_TEST, HW_CFG, PMT_CTRL and RESET_CTL, which are marked readable during
reset or startup in the three sheets. Indexed plans can poll a local
index before admitting any pointer writes. Separate and multiplexed
plans allow the first BYTE_TEST read directly.

### Local verification

- Strict GCC 15.1 C++17 Release built the default, parallel-only and
  all-option configurations. The Windows sandbox stalled the normal
  Ninja subprocesses. The replay used compiler detection from the
  previous build with the same compiler, configured CMake afresh and
  ran its generated compile and link commands. The resulting CTest
  files and logs are under `C:/esp/build/p57-checks`.
- Fresh CTest passed 59/60 default, 59/60 parallel-only and 60/61
  all-option suites in Release. The all-option trapping UBSan and
  libstdc++ assertions run also passed 60/61. The disabled test
  checks header omission.
  The enabled tests check the planned sequences and refusals.
  `fixture_runner` hit the same Windows asynchronous pipe denial
  recorded in [prompt 56](prompt_56.md). The outside-sandbox approval
  request failed. The runner, simulated cases, console and existing
  library implementations match the prior inputs. The console links
  no parallel planner in any configuration. Retained the unchanged
  process-runner evidence from `lan925x-loop/p56/all-ctest.log`.
  Replayed 16 separable runner tests against each current Release
  console. All passed. Fresh end-to-end pipe replay remains unverified.
- GNU nm confirmed that the default archive omits parallel bus code.
  The all-option archive has one new executable symbol,
  `planParallel`, and no new undefined or writable symbols compared
  with the prompt 56 all-option archive. The generic archive audit
  recognized the default and parallel-only archives and flagged an
  existing lane constructor helper in both generations of the all-option
  archive. The budget example still reported 592 B and 640 B.
- The PlatformIO and pinned ESP-IDF component packers each verified
  and extracted 89 files. Both external consumers passed in exported
  CMake target and direct source builds, with the feature enabled.
  Each extracted target also passed the full parallel vectors. The
  packaged PlatformIO native consumer built and printed the 112-byte
  measurement result. That build pulled in the missing SCons helper.
  The process-local Python 3.11 console avoided the Windows temporary
  directory failure. The ESP-IDF pack subprocess used the pinned
  v6.1.1 interpreter.
- Repository metadata, 17 repository tests, prompt metadata, 32 cached
  PDF hashes and the inventory self-test passed. The inventory validates
  309 rows and 132 public selectors, including 21 rejection cases.

### Scope and recovery

The planner invokes zero callbacks and never creates an access grant.
The port contract carries `OperationResult` unchanged. The callback
faults and flags for retirement, release, possible commit, CSR, FIFO,
opened buffers, EEPROM and MII remain execution obligations. This stage
has no port execution through which to inject them. For uncertain or
interrupted effects, use the [recovery contract](../architecture.md#recovery).
Reconcile the HBI unit counter and external reset in [prompt 58](../prompts/58_parallel-legacy.md).
Direct access and actual adapter retirement are covered by
[59](../prompts/59_parallel-direct.md) and [60](../prompts/60_parallel-port.md).

No console command or fixture case can execute the offline planner on a
qualified parallel bus. Hardware, timing captures, interoperability and
conformance remain unverified. Physical evidence belongs to
[prompt 81](../prompts/81_parallel-capture.md). Hosted CI is deferred.
Hosted GCC and Clang, sanitizer, package, Arduino and ESP-IDF jobs remain
unverified.
