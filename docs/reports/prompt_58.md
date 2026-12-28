# Prompt 58 — Run the driver over the LAN9252-compatible parallel bus

Status: COMPLETE
Revision: 7f319f6edd4bf7bd5a2bd1de78f3f8ccdad4cc8b
Output: parallel-legacy
Checks: PASS

## Evidence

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
- DS00001909A pp. 82–86, DS00003421B pp. 71–77 and DS00003422B
  pp. 71–77 describe index 0's 1234h startup signature, three index/data
  pairs, FIFO bypass at 18h–1Bh and HBI_CFG at 1Ch–1Fh. The controller
  reads pair 0's signature and uses pair 1 for subsequent index writes,
  keeping the signature repeatable. It verifies the configured order of
  both pairs and bypass before using them. The 8-bit signature uses two
  native reads and the 16-bit signature uses one. HBI_CFG needs one
  native read because it shadows the order bits in every byte.
- BYTE_TEST 0064h, HW_CFG 0074h and ID_REV 0050h match the existing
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
  supplies CSR DATA/CMD at 0300h/0304h, PRAM controls at 0308h–0314h and
  FIFO aliases from 0000h and 0020h. The write and read counters count
  strobes, with an effect on the last unit. During low power the counter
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

### Local verification

- Strict GCC 15.1 C++17 Release passed 61/61 CTest suites with the
  feature off and 61/61 with parallel only. Release with all options
  and maintenance passed 62/62. Debug with all options, trapping UBSan
  and libstdc++ assertions also passed 62/62. These builds used MinGW
  Makefiles and compiled each public header separately. They reused
  prompt 57's console Python and process-local anonymous-pipe policy
  for the simulated fixture runner. The native Windows asyncio named
  pipe backend remains unverified. Local logs and JUnit results are
  under `C:/esp/build/p58`.
- GNU nm confirmed that the default archive contains no bus planner,
  parallel controller or parallel transport code. The external
  standalone client reported a 128 B default controller and a 1680 B
  largest default workspace. An initial implementation grew the
  fixture workspace past its existing limit. Moving the port and recovery
  state to the caller-owned binding kept that check intact. The budget
  example reported 592 B and 640 B for LAN9253.
- Actual PlatformIO and pinned ESP-IDF component archives verified
  and extracted 90 files each. Both extracted CMake consumers passed
  in exported-target and direct-source builds. All four passed the
  parallel legacy vectors. Source and compiler header dependencies
  were checked against the extraction paths. The optional PlatformIO
  native replay did not finish. PlatformIO attempted to install its
  SCons helper, whose resulting package was missing
  `SCons.Taskmaster.Job`. The two archive and CMake checks completed.
- Repository metadata, 17 repository tests, inventory and prompt
  validation, whitespace and 32 cached PDF hashes passed. The
  inventory includes 309 rows and 132 public selectors. The tests
  exercised all 21 required inventory rejection cases. The four
  host configurations reconcile 867 part variants.

Wake and power retain the actual receive and transmit progress
separately across their existing sessions. This preserves the original
SPI path and accounts for native HBI cycles, which transfer one direction
at a time.

No console case can exercise this transport without the adapter from
[prompt 60](../prompts/60_parallel-port.md). Host simulation supplies
the only new transport evidence. Physical timing, interoperability and
conformance remain open for the appropriate bench work. Hosted CI is
deferred. GCC, Clang, sanitizer, package, Arduino and ESP-IDF jobs on
the hosted runner remain unverified.
