# Prompt 57 — Define the parallel bus port and plan its cycles

Status: COMPLETE
Revision: c9f3a2072e714dbffa00d20acb5c8a9302efd90d
Output: bus-cycles
Checks: PASS

## Evidence

The independent review started at the revision above. The original task base
was `64b5a0dd9d0ca897adf4bfb45740c10460b61928`. The implementation at
`fbd74de` and the review checkpoint had identical trees. Reviewed all 14
changed paths and tested the corrections on top of that checkpoint.
The feature adds the optional [port contract](../../include/LAN925x/ParallelBus.h),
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
For PDI `0x94`, AN3764 Table 4 repeats the description of `0x93`.
The LAN9253 and LAN9254 selection tables on pp. 368 and 390 both specify
direct indexed 8-bit. The vectors and planner use that assignment.
The [source index](../reference/README.md#manufacturer-pdfs) links the original editions.
The tests use original pin expectations and a small independent strobe-counter
model. No third-party code, figures, tables or PDF extracts are included.

The plans use ALEHI before ALELO in dual-phase mode. The timing review
compared the mux and indexed tables on 52 pp. 79, 81 and 99–101, 53
pp. 118–140 and 54 pp. 129–139 and 152–161. The separate bus uses 54
pp. 141–150. A normal direct 16-bit read allows 315 ns to ACK and another
5 ns for data, or 580 ns total with a pending word write. The equivalent
8-bit bounds are 240 and 440 ns. Fixed timing retains that data margin
when adding the 20 ns delayed ACK allowance.

The planner checks for a complete set of distinct DWORD units before it
emits a cycle. The test model completes after the documented count even
when fed a repeated unit. Single-unit polling uses the catalog entries for
BYTE_TEST, HW_CFG, PMT_CTRL and RESET_CTL, which are marked readable during
reset or startup in the three sheets (52 pp. 42, 47, 303–304, 53 pp. 50,
56, 376–377 and 54 pp. 50, 56, 398–399). Indexed plans can poll a local
index before admitting any pointer writes. Separate and multiplexed
plans allow the first BYTE_TEST read directly.

### Independent audit and corrections

- The new regression vectors failed against the checkpoint archive.
  Active-low push-pull was admitted as a handshake despite `0x0150[1:0]`
  being zero. The timing illustrations use that polarity, but the HBI
  pin descriptions on 53 and 54 p. 22 explicitly disable the signal for
  zero. Following §8.2.4 and the configuration fields on pp. 316 and 337,
  accept active-low open drain and active-high push-pull for a driven pin.
  Sample ACK only after the 10 ns assertion window. Include the 9 ns
  WAIT_ACK release bound after deselection.
- In a direct indexed byte poll the checkpoint gave the four pointer
  writes 32 ns each and the read 240 ns. The posted cycles on 53
  pp. 112–115 and 54 pp. 123–126 can assert WAIT on the trailing write
  edge. Reserve 32, 200, 200, 200 and 440 ns respectively from idle.
  The same rule covers successive system writes. The plan carries the
  final pending indication for the next operation. Non-posted writes
  wait for their own completion.
- The data sheets list 13 ns of strobe recovery. AN3764 Table 7 note 1
  on p. 16 gives 160 ns between writes for core registers in its LAN9253
  multiplexed example. Conservatively allow that interval after a
  multiplexed direct core register write on both 53 and 54 before any
  next cycle. Carry the last recovery limit in the caller's history.
  The 159/160 ns boundary and normal RAM recovery are tested. Resolve
  the actual margin on the selected board in prompt 81.
- Refuse core values wider than the requested byte or word before
  packing. Added checks for actual direction reversals, address masks,
  intermediate bytes, invalid units and the first read after low power.
  The [inventory](../reference/chip-inventory.json) associates all 16 PDI
  rows with `bus-cycles`. Direct execution still belongs to prompt 59.

### Local verification

- Fresh strict GCC 15.1 C++17 builds used CMake with MinGW Makefiles
  after Ninja stalled during compiler detection. Release passed 60/60
  CTest cases with defaults, 60/60 with parallel only and 61/61 with
  all options and console maintenance. Debug with all options, trapping
  UBSan and libstdc++ assertions passed 61/61. Each configuration compiled
  the public headers separately. The disabled test checks omission of the
  parallel declarations. The enabled tests check the cycles and refusals.
  Logs, JUnit files and reconciled inventory CSVs are under
  `C:/esp/build/p57-audit2`.
- Reproduced the previous `fixture_runner` failure. The sandbox denied
  the Windows asyncio named pipe open. The fresh runs used console
  Python 3.11 and a temporary event-loop policy in the build directory
  that attaches anonymous subprocess pipes to asyncio. All 19 runner
  tests ran against the real simulated console, including all case and
  script subprocesses. No runner, test assertion or system Python setting
  changed. The default Windows named-pipe backend remains unverified here.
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
  All four builds passed the full parallel vectors. Compiler dependencies
  matched the extracted sources and headers with no checkout paths. The
  packaged PlatformIO native consumer built and printed the 112-byte
  measurement result. The SDK packer used its v6.1.1 Python interpreter.
  A process-local temporary directory helper allowed both packers to
  inherit permissions inside the build scratch directory after the
  sandbox denied access to Python 3.12 private temporary folders.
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
Reconcile the HBI unit counter and external reset in [prompt 58](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/58_parallel-legacy.md).
Direct access and actual adapter retirement are covered by
[59](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/59_parallel-direct.md) and [60](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/60_parallel-port.md).

No console command or fixture case can execute the offline planner on a
qualified parallel bus. Hardware, timing captures, interoperability and
conformance remain unverified. Physical evidence belongs to
[prompt 81](../prompts/94_case-81-parallel-capture.md). Hosted CI is deferred.
Hosted GCC and Clang, sanitizer, package, Arduino and ESP-IDF jobs remain
unverified.
